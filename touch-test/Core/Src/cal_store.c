/**
 ******************************************************************************
 * @file    cal_store.c
 * @brief   用 STM32 内部 Flash 的最后一页当"小 EEPROM", 存触摸屏校准参数
 *
 * 三个必须知道的前提(F1 的 Flash 编程规则):
 *   1. 擦除的最小单位是"页", 不能只擦一个字节 —— 所以必须先打算擦的整页读进
 *      RAM(下面叫 cal_cache), 擦掉, 再把改过的内容整页写回去。
 *   2. 写入(编程)的最小单位是"半字"(16 位), 不能只写 1 个字节。
 *   3. 只能 1 -> 0, 想 0 -> 1 只能靠擦除。
 *      所以我们改数据时全部改在 RAM 缓存里, 只有 commit() 时才真正擦+写一次。
 *
 * 为什么要"缓存 + 提交"而不是每次写都擦一页:
 *   擦除一页要几十毫秒, 而且 Flash 有擦写寿命(约 1 万次)。校准参数只在
 *   重新校准时写一次, 所以这套设计够用, 也不会把 Flash 写坏。
 ******************************************************************************
 */

#include <string.h>
#include "cal_store.h"

/* ---- 存储布局 ------------------------------------------------------------ */
#define CAL_FLASH_ADDR   0x0807F800u    /* 512KB Flash 的最后一页(页大小 2KB) */
#define CAL_PAGE_SIZE    0x800u         /* STM32F103ZE 是高容量产品, 页 = 2KB */
#define CAL_MAGIC0       0x5A5Au        /* 头部魔数1: 表示这页存的是合法数据 */
#define CAL_MAGIC1       0x1234u        /* 头部魔数2: 再核一次, 防止误判 */
#define CAL_CACHE_SIZE   64u            /* 缓存 64 字节 = 32 个半字 */
#define CAL_HDR_BYTES    8u             /* 头部占前 8 字节, 用户数据从第 8 字节开始 */

/* 用 uint16_t 数组装缓存, 保证它天然半字对齐, 后面强转成字节访问 */
static uint16_t cal_cache_hw[CAL_CACHE_SIZE / 2u];

#define CAL_CACHE   ((uint8_t *)cal_cache_hw)

/**
 * @brief  上电调用一次: 把 Flash 里存的整页读进 RAM 缓存
 */
void cal_store_init(void)
{
    const uint16_t *pflash = (const uint16_t *)CAL_FLASH_ADDR;
    uint16_t i;

    memset(cal_cache_hw, 0, sizeof(cal_cache_hw));

    /* 头部魔数对得上, 才认为这页里存的是我们写过的数据 */
    if ((pflash[0] == CAL_MAGIC0) && (pflash[1] == CAL_MAGIC1))
    {
        for (i = 0; i < (CAL_CACHE_SIZE / 2u); i++)
        {
            cal_cache_hw[i] = pflash[i];
        }
    }
}

/**
 * @brief  从缓存里读一段数据(不碰 Flash, 纯 RAM 操作)
 * @param  off: 用户数据偏移(0 ~ CAL_STORE_SIZE-1)
 */
void cal_store_read(uint16_t off, uint8_t *buf, uint16_t len)
{
    uint16_t i;

    for (i = 0; i < len; i++)
    {
        if ((off + i) < CAL_STORE_SIZE)
        {
            buf[i] = CAL_CACHE[CAL_HDR_BYTES + off + i];
        }
        else
        {
            buf[i] = 0xFF;      /* 越界就当作空 Flash */
        }
    }
}

/**
 * @brief  写一段数据到缓存(此时还没落到 Flash, 要调 cal_store_commit())
 */
void cal_store_write(uint16_t off, const uint8_t *buf, uint16_t len)
{
    uint16_t i;

    for (i = 0; i < len; i++)
    {
        if ((off + i) < CAL_STORE_SIZE)
        {
            CAL_CACHE[CAL_HDR_BYTES + off + i] = buf[i];
        }
    }
}

uint8_t cal_store_read_byte(uint16_t off)
{
    uint8_t v = 0xFF;

    if (off < CAL_STORE_SIZE)
    {
        v = CAL_CACHE[CAL_HDR_BYTES + off];
    }

    return v;
}

void cal_store_write_byte(uint16_t off, uint8_t val)
{
    if (off < CAL_STORE_SIZE)
    {
        CAL_CACHE[CAL_HDR_BYTES + off] = val;
    }
}

/**
 * @brief  把缓存真正写进 Flash: 擦一页 -> 写 32 个半字 -> 回读校验
 * @retval 0 成功, 1 擦除失败, 2 编程失败, 3 校验失败
 */
uint8_t cal_store_commit(void)
{
    FLASH_EraseInitTypeDef erase;
    uint32_t page_error = 0;
    uint16_t i;

    /* 先把头部魔数填好, 这样下次上电能认出来 */
    cal_cache_hw[0] = CAL_MAGIC0;
    cal_cache_hw[1] = CAL_MAGIC1;

    HAL_FLASH_Unlock();

    erase.TypeErase    = FLASH_TYPEERASE_PAGES;
    erase.PageAddress  = CAL_FLASH_ADDR;
    erase.NbPages      = 1;
    erase.Banks        = FLASH_BANK_1;      /* F1 只有 1 个 Bank, 这行仅是结构体占位 */

    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK)
    {
        HAL_FLASH_Lock();
        return 1;
    }

    for (i = 0; i < (CAL_CACHE_SIZE / 2u); i++)
    {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,
                              CAL_FLASH_ADDR + (i * 2u),
                              cal_cache_hw[i]) != HAL_OK)
        {
            HAL_FLASH_Lock();
            return 2;
        }
    }

    HAL_FLASH_Lock();

    /* 回读校验: 确认真的写进去了(Flash 操作最容易出问题的就是这个) */
    if ((((const uint16_t *)CAL_FLASH_ADDR)[0] != CAL_MAGIC0) ||
        (((const uint16_t *)CAL_FLASH_ADDR)[1] != CAL_MAGIC1))
    {
        return 3;
    }

    return 0;
}

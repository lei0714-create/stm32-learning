/**
  ******************************************************************************
  * @file    flash_diskio.c
  * @brief   FatFs 磁盘驱动：板载 SPI NOR FLASH（W25Q256，32 MB）
  *
  *   FatFs 调用顺序（= 学习这块代码的主线）：
  *     f_mount()  -> disk_initialize()  挂载时先初始化磁盘
  *     f_open/f_read  -> disk_read()    按扇区读
  *     f_write        -> disk_write()   按扇区写（NOR 必须先擦后写，norflash_write 内部已做）
  *     f_mkfs         -> disk_ioctl(GET_SECTOR_COUNT / GET_SECTOR_SIZE / GET_BLOCK_SIZE...)
  *
  *   五个函数必须齐（Diskio_drvTypeDef 的函数指针表），签名不能改。
  ******************************************************************************
  */
#include "flash_diskio.h"
#include "norflash.h"
#include "spi.h"
#include <string.h>

#define FLASH_TIMEOUT   1000U

static volatile DSTATUS s_stat = STA_NOINIT;   /* 磁盘状态：未初始化 / 就绪 */
static uint8_t s_flash_id_ok = 0;

/* ------------------------------------------------------------------------- */
/* 初始化：SPI2 + CS 引脚 + 读 ID + （W25Q256 时）切 4 字节地址模式           */
/* ------------------------------------------------------------------------- */
DSTATUS FLASH_initialize(BYTE lun)
{
    uint8_t id_hi, id_lo;
    uint8_t retry;

    (void)lun;

    /* 上电后 W25Q256 需要一点时间(约 5ms tRES1)才响应指令，
       第一次读 ID 常常读到 0xFFFF，所以这里重试几次再下结论 */
    for (retry = 0U; retry < 5U; retry++)
    {
        norflash_init();             /* 里面会做 spi2_init() + 读 ID + 4 字节地址模式 */

        id_hi = (uint8_t)(g_norflash_type >> 8);
        id_lo = (uint8_t)(g_norflash_type & 0xFF);

        /* 只要 ID 不是 0x00 / 0xFF，就认为 SPI 通了（不同批次板子可能焊 W25Q128 等） */
        if (!((id_hi == 0x00 && id_lo == 0x00) || (id_hi == 0xFF && id_lo == 0xFF)))
        {
            break;
        }

        HAL_Delay(10);
    }

    if ((id_hi == 0x00 && id_lo == 0x00) || (id_hi == 0xFF && id_lo == 0xFF))
    {
        s_flash_id_ok = 0;
        s_stat = STA_NOINIT;
        return s_stat;
    }

    s_flash_id_ok = 1;
    s_stat = 0;                      /* 清除 STA_NOINIT，表示磁盘就绪 */
    return s_stat;
}

DSTATUS FLASH_status(BYTE lun)
{
    (void)lun;
    return s_stat;
}

/* ------------------------------------------------------------------------- */
/* 读扇区：count 个 512 字节块                                                   */
/* ------------------------------------------------------------------------- */
DRESULT FLASH_read(BYTE lun, BYTE *buff, DWORD sector, UINT count)
{
    UINT i;

    (void)lun;

    if (s_stat & STA_NOINIT)  return RES_NOTRDY;
    if (count == 0U)          return RES_PARERR;

    for (i = 0U; i < count; i++)
    {
        norflash_read((uint8_t *)buff + (i * FLASH_SECTOR_SIZE),
                      FLASH_FATFS_BASE + ((sector + i) * FLASH_SECTOR_SIZE),
                      (uint16_t)FLASH_SECTOR_SIZE);
    }

    return RES_OK;
}

/* ------------------------------------------------------------------------- */
/* 写扇区：norflash_write 内部做"读 4KB 扇区 -> 改 -> 擦除 -> 写回"           */
/* ------------------------------------------------------------------------- */
DRESULT FLASH_write(BYTE lun, const BYTE *buff, DWORD sector, UINT count)
{
    UINT i;

    (void)lun;

    if (s_stat & STA_NOINIT)  return RES_NOTRDY;
    if (count == 0U)          return RES_PARERR;

    for (i = 0U; i < count; i++)
    {
        norflash_write((uint8_t *)buff + (i * FLASH_SECTOR_SIZE),
                       FLASH_FATFS_BASE + ((sector + i) * FLASH_SECTOR_SIZE),
                       (uint16_t)FLASH_SECTOR_SIZE);
    }

    return RES_OK;
}

/* ------------------------------------------------------------------------- */
/* ioctl：把磁盘几何信息报给 FatFS（f_mkfs / f_mount 会问）                    */
/* ------------------------------------------------------------------------- */
DRESULT FLASH_ioctl(BYTE lun, BYTE cmd, void *buff)
{
    DRESULT res = RES_ERROR;

    (void)lun;

    if (s_stat & STA_NOINIT)  return RES_NOTRDY;

    switch (cmd)
    {
    case CTRL_SYNC:                        /* 写缓存同步：NOR 每次写完就落地，无需处理 */
        res = RES_OK;
        break;

    case GET_SECTOR_COUNT:                 /* 卷有多少个扇区（决定 FAT 大小） */
        *(DWORD *)buff = FLASH_SECTOR_COUNT;
        res = RES_OK;
        break;

    case GET_SECTOR_SIZE:                  /* 每个扇区多少字节 */
        *(WORD *)buff = FLASH_SECTOR_SIZE;
        res = RES_OK;
        break;

    case GET_BLOCK_SIZE:                   /* 擦除块大小（单位：扇区） */
        *(DWORD *)buff = FLASH_BLOCK_SIZE;
        res = RES_OK;
        break;

    default:
        res = RES_PARERR;
        break;
    }

    return res;
}

uint8_t FLASH_GetType(void)
{
    return s_flash_id_ok;
}

/* 把五个函数挂成一张表，FATFS_LinkDriver 会用这张表 */
Diskio_drvTypeDef FLASH_Driver =
{
    FLASH_initialize,
    FLASH_status,
    FLASH_read,
    FLASH_write,
    FLASH_ioctl
};

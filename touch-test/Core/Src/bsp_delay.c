/**
 ******************************************************************************
 * @file    bsp_delay.c
 * @brief   用 Cortex-M3 的 DWT 周期计数器做微秒延时
 *
 * 原理:
 *   DWT(Data Watchpoint and Trace)里有一个 32 位自由运行的 CYCCNT 计数器,
 *   每来 1 个 CPU 时钟就 +1。主频 72MHz 时, 1us = 72 个计数。
 *   想延时 N us, 就等 CYCCNT 走过 N*72 个计数即可。
 *
 *   优点: 不占用任何定时器, 精度和 CPU 主频一样准。
 *   注意: 72MHz 时 CYCCNT 约 59.6 秒回绕一圈; 用 "差值" 比较(无符号减法)
 *         可以自然跨过回绕, 所以只要单次延时 < 59 秒就完全没问题。
 ******************************************************************************
 */

#include "bsp_delay.h"

static uint32_t g_ticks_per_us = 72;    /* 1us 需要多少个 CPU 周期 */

/**
 * @brief  初始化微秒延时
 * @param  sysclk: CPU 主频(MHz)
 */
void delay_init(uint16_t sysclk)
{
    g_ticks_per_us = sysclk;

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* 打开 DWT 的总开关 */
    DWT->CYCCNT = 0;                                  /* 计数器清零 */
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;             /* 启动周期计数器 */
}

/**
 * @brief  微秒级延时
 * @param  nus: 要延时的微秒数
 */
void delay_us(uint32_t nus)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = nus * g_ticks_per_us;

    while ((DWT->CYCCNT - start) < ticks)
    {
        /* 空转等待; 无符号差值比较天然处理了计数器回绕 */
    }
}

/**
 * @brief  毫秒级延时(直接交给 HAL, 它基于 SysTick 中断)
 * @param  nms: 要延时的毫秒数
 */
void delay_ms(uint16_t nms)
{
    HAL_Delay(nms);
}

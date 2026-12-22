/**
 ******************************************************************************
 * @file    bsp_delay.h
 * @brief   微秒/毫秒级延时(替代正点原子 SYSTEM/delay, 只保留本项目用到的部分)
 *
 * 为什么要自己做 delay_us:
 *   触摸屏驱动(XPT2046 软件 SPI、电容屏软件 I2C)的时序都是微秒级,
 *   HAL_Delay() 最小分辨率只有 1ms, 根本不够用。
 ******************************************************************************
 */

#ifndef __BSP_DELAY_H
#define __BSP_DELAY_H

#include "main.h"

void delay_init(uint16_t sysclk);   /* 传入 CPU 主频(MHz), 72MHz 就传 72 */
void delay_ms(uint16_t nms);
void delay_us(uint32_t nus);

#endif

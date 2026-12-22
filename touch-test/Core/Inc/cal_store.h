/**
 ******************************************************************************
 * @file    cal_store.h
 * @brief   把触摸屏校准参数存进 STM32 内部 Flash(代替正点原子的 24C02 EEPROM)
 *
 * 为什么要存:
 *   电阻屏的 4 个校准系数(xfac/yfac/xc/yc)每次上电都重算一次太烦,
 *   正点原子官方做法是写进外部 24C02(软件 I2C)。我们没有那套驱动的话,
 *   直接借用芯片内部 Flash 的最后一页最省事, 也顺便学一下 HAL 的 Flash 编程。
 ******************************************************************************
 */

#ifndef __CAL_STORE_H
#define __CAL_STORE_H

#include "main.h"

#define CAL_STORE_SIZE   56             /* 用户可用字节数(前面 8 字节是头部) */

void    cal_store_init(void);                         /* 上电时读一次 */
void    cal_store_read(uint16_t off, uint8_t *buf, uint16_t len);
void    cal_store_write(uint16_t off, const uint8_t *buf, uint16_t len);
uint8_t cal_store_read_byte(uint16_t off);
void    cal_store_write_byte(uint16_t off, uint8_t val);
uint8_t cal_store_commit(void);                       /* 0=成功 */

#endif

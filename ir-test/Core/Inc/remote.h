/* [改动-红外遥控实验] 红外NEC解码驱动头文件(适配CubeMX, 句柄htim4由tim.c提供) */
#ifndef __REMOTE_H
#define __REMOTE_H

#include "main.h"

/* 红外接收头: PB9 -> TIM4_CH4(不重映射) */
#define REMOTE_GPIO_PORT        GPIOB
#define REMOTE_GPIO_PIN         GPIO_PIN_9
#define REMOTE_GPIO_CLK_EN()    do{ __HAL_RCC_GPIOB_CLK_ENABLE(); }while(0)

#define REMOTE_TIMX             TIM4
#define REMOTE_TIMX_CH          TIM_CHANNEL_4
#define REMOTE_TIMX_IRQn        TIM4_IRQn

/* 读接收头输出电平 */
#define RDATA                   HAL_GPIO_ReadPin(REMOTE_GPIO_PORT, REMOTE_GPIO_PIN)

/* 遥控器地址ID, 正点遥控器为0 */
#define REMOTE_ID               0

extern uint8_t g_remote_cnt;      /* 按键/重复码次数 */

void remote_init(void);          /* 启动输入捕获 */
uint8_t remote_scan(void);       /* 轮询解码, 返回键值 */

#endif
/**
  ******************************************************************************
  * @file    tim.c
  * @brief   TIM2 初始化：产生 200ms 周期的更新中断，作为"采集触发源"
  *
  *   为什么要单独用 TIM2？
  *     - TIM4 已经被 HAL 库拿去当系统时基（uwTick）了，不能占用；
  *     - 软件定时器精度受调度影响，做不了严格周期；硬件定时器可以。
  *
  *   时钟计算：
  *     APB1 分频 = 2，所以 TIM2 计数时钟 = APB1 x 2 = 36MHz x 2 = 72MHz
  *     预分频 7200-1  -> 计数频率 10kHz（每 100us 计一个数）
  *     自动重装 2000-1 -> 2000 x 100us = 200ms 产生一次更新中断
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "tim.h"

/* TIM2 句柄 */
TIM_HandleTypeDef htim2;

/**
  * @brief  TIM2 初始化（只配置，不启动；启动放在 StartTask 里，
  *         因为中断里要调用 FreeRTOS 的 FromISR API，必须等调度器跑起来）
  */
void MX_TIM2_Init(void)
{
  TIM_ClockConfigTypeDef  sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig      = {0};

  htim2.Instance               = TIM2;
  htim2.Init.Prescaler         = 7200 - 1;   /* 72MHz / 7200 = 10kHz */
  htim2.Init.CounterMode       = TIM_COUNTERMODE_UP;
  htim2.Init.Period            = 2000 - 1;   /* 2000 个数 = 200ms */
  htim2.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }

  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }

  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode     = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief  TIM2 底层初始化：开时钟 + 配 NVIC
  * @note   中断优先级必须 >= configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY(5)，
  *         否则中断里调用 xSemaphoreGiveFromISR 会触发 FreeRTOS 断言。
  *         数字越大优先级越低，这里给 5 就刚好在"允许调用 FreeRTOS API"的范围内。
  */
void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *tim_baseHandle)
{
  if (tim_baseHandle->Instance == TIM2)
  {
    __HAL_RCC_TIM2_CLK_ENABLE();

    HAL_NVIC_SetPriority(TIM2_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
  }
}

void HAL_TIM_Base_MspDeInit(TIM_HandleTypeDef *tim_baseHandle)
{
  if (tim_baseHandle->Instance == TIM2)
  {
    __HAL_RCC_TIM2_CLK_DISABLE();
    HAL_NVIC_DisableIRQ(TIM2_IRQn);
  }
}

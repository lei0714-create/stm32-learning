/**
  ******************************************************************************
  * @file    usart.c
  * @brief   This file provides code for the configuration
  *          of the USART instances.
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.</center></h2>
  *
  * This software component is licensed by ST under BSD 3-Clause license,
  * the "License"; You may not use this file except in compliance with the
  * License. You may obtain a copy of the License at:
  *                        opensource.org/licenses/BSD-3-Clause
  *
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "usart.h"

/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

UART_HandleTypeDef huart1;

/* USART1 init function */

void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

void HAL_UART_MspInit(UART_HandleTypeDef* uartHandle)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if(uartHandle->Instance==USART1)
  {
  /* USER CODE BEGIN USART1_MspInit 0 */

  /* USER CODE END USART1_MspInit 0 */
    /* USART1 clock enable */
    __HAL_RCC_USART1_CLK_ENABLE();

    __HAL_RCC_GPIOA_CLK_ENABLE();
    /**USART1 GPIO Configuration
    PA9     ------> USART1_TX
    PA10     ------> USART1_RX
    */
    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* USER CODE BEGIN USART1_MspInit 1 */

  /* USER CODE END USART1_MspInit 1 */
  }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef* uartHandle)
{

  if(uartHandle->Instance==USART1)
  {
  /* USER CODE BEGIN USART1_MspDeInit 0 */

  /* USER CODE END USART1_MspDeInit 0 */
    /* Peripheral clock disable */
    __HAL_RCC_USART1_CLK_DISABLE();

    /**USART1 GPIO Configuration
    PA9     ------> USART1_TX
    PA10     ------> USART1_RX
    */
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9|GPIO_PIN_10);

  /* USER CODE BEGIN USART1_MspDeInit 1 */

  /* USER CODE END USART1_MspDeInit 1 */
  }
}

/* USER CODE BEGIN 1 */
/* [改动-第30章单通道ADC实验] printf重定向到USART1(轮询发送)
 * 不勾选Keil的Use MicroLIB也能用: 下面禁用半主机模式并补齐标准库依赖的桩函数;
 * 若以后勾选了MicroLIB, __MICROLIB宏会自动定义, 条件编译自动跳过这部分。
 */
#include <stdio.h>

#if !defined(__MICROLIB)
/* [改动-第25章TFTLCD] printf重定向适配AC6(armclang), 同时保留AC5兼容:
 * AC5用#pragma import禁用半主机; AC6不支持该pragma, 改用文件级内联汇编声明全局符号;
 * AC6的stdio已定义__FILE/__stdout, 不能重复定义, 用__clang__(AC6定义,AC5不定义)区分。
 */
#if defined(__clang__)
__asm(".global __use_no_semihosting");          /* AC6: 告知链接器不使用半主机 */
#else
#pragma import(__use_no_semihosting)            /* AC5: 告知链接器不使用半主机 */
struct __FILE
{
    int handle;
};
FILE __stdout;
#endif
/* 标准库退出函数空实现, 避免链接半主机 */
void _sys_exit(int x)
{
    (void)x;
}
/* 控制台输出字符空实现 */
int _ttywrch(int ch)
{
    (void)ch;
    return 0;
}
/* [改动-第25章TFTLCD] AC6非半主机要求补齐_sys_*文件系统retarget接口, 否则L6915E;
 * 输出经_sys_write走USART1, 其余为最小桩实现(本工程不用文件/输入) */
int _sys_open(const char *name, int openmode)
{
    (void)name; (void)openmode;
    return 1;
}
int _sys_close(int fh)
{
    (void)fh;
    return 0;
}
int _sys_write(int fh, const unsigned char *buf, unsigned int len, int mode)
{
    (void)fh; (void)mode;
    HAL_UART_Transmit(&huart1, (uint8_t *)buf, len, HAL_MAX_DELAY);
    return 0;
}
int _sys_read(int fh, unsigned char *buf, unsigned int len, int mode)
{
    (void)fh; (void)buf; (void)mode;
    return (int)len;
}
int _sys_istty(int fh)
{
    (void)fh;
    return 1;
}
int _sys_seek(int fh, long pos)
{
    (void)fh; (void)pos;
    return -1;
}
long _sys_flen(int fh)
{
    (void)fh;
    return 0;
}
#endif

/**
  * @brief  重定向C库printf的字符输出到USART1
  * @param  ch: 待发送字符
  * @param  f : 文件指针(未使用)
  * @retval 已发送字符
  */
int fputc(int ch, FILE *f)
{
    (void)f;
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, HAL_MAX_DELAY);
    return ch;
}
/* USER CODE END 1 */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/

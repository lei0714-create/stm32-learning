/**
  ******************************************************************************
  * @file    gpio.c
  * @brief   This file provides code for the configuration
  *          of all used GPIO pins.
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
#include "gpio.h"

/* USER CODE BEGIN 0 */
/* [鏀瑰姩-缁煎悎浣滀笟浜宂 寮曠敤 main.c 鐨勪袱涓寜閿姹傛爣蹇?*/
extern volatile uint8_t key1_req;
extern volatile uint8_t key2_req;

/* [淇濈暀-绗?5绔燷 杞鎵弿鍑芥暟(鏈綔涓氱敤涓柇, 璇ュ嚱鏁颁繚鐣欏鐢? 涓嶈璋冪敤) */
uint8_t key_scan(uint8_t mode)
{
  static uint8_t key_up = 1;
  uint8_t keyval = 0;

  if (mode) key_up = 1;

  if (key_up && (KEY0 == 0 || KEY1 == 0 || KEY2 == 0 || WK_UP == 1))
  {
    HAL_Delay(10);
    key_up = 0;
    if (KEY0 == 0)  keyval = KEY0_PRES;
    if (KEY1 == 0)  keyval = KEY1_PRES;
    if (KEY2 == 0)  keyval = KEY2_PRES;
    if (WK_UP == 1) keyval = WKUP_PRES;
  }
  else if (KEY0 == 1 && KEY1 == 1 && KEY2 == 1 && WK_UP == 0)
  {
    key_up = 1;
  }

  return keyval;
}
/* USER CODE END 0 */

/*----------------------------------------------------------------------------*/
/* Configure GPIO                                                             */
/*----------------------------------------------------------------------------*/
/* USER CODE BEGIN 1 */

/* USER CODE END 1 */

/** Configure pins as
        * Analog
        * Input
        * Output
        * EVENT_OUT
        * EXTI
     PA1   ------> ADCx_IN1
*/
void MX_GPIO_Init(void)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_5, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_RESET);

  /*Configure GPIO pins : PE2 PE3 PE4 */
  GPIO_InitStruct.Pin = GPIO_PIN_2|GPIO_PIN_3|GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pin : PE5 */
  GPIO_InitStruct.Pin = GPIO_PIN_5;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pin : PC0 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PA0 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : PA1 */
  GPIO_InitStruct.Pin = GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : PB5 PB8 */
  GPIO_InitStruct.Pin = GPIO_PIN_5|GPIO_PIN_8;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI2_IRQn, 2, 0);
  HAL_NVIC_EnableIRQ(EXTI2_IRQn);

  HAL_NVIC_SetPriority(EXTI3_IRQn, 1, 0);
  HAL_NVIC_EnableIRQ(EXTI3_IRQn);

  HAL_NVIC_SetPriority(EXTI4_IRQn, 2, 0);
  HAL_NVIC_EnableIRQ(EXTI4_IRQn);

}

/* USER CODE BEGIN 2 */
/* [鏀瑰姩-缁煎悎浣滀笟浜宂 GPIO澶栭儴涓柇缁熶竴鍥炶皟, 20ms闈為樆濉炴秷鎶?+ 閫€鍑哄墠浜屾鐢靛钩纭;
   鍙疆璇锋眰鏍囧織, SD璇诲啓鏀句富寰幆(涓柇閲屼笉鍋氳€楁椂鎿嶄綔銆佷笉HAL_Delay) */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  static uint32_t last_tick = 0;
  uint32_t now = HAL_GetTick();

  if ((now - last_tick) < 20U)
  {
    return;
  }
  last_tick = now;

  switch (GPIO_Pin)
  {
    case GPIO_PIN_3:              /* KEY1(PE3): 璇锋眰鍐欐柊鍧?鏂版暟鎹?*/
      if (KEY1 == 0) key1_req = 1;
      break;

    case GPIO_PIN_2:              /* KEY2(PE2): 璇锋眰璇绘渶杩戝潡骞跺姣?*/
      if (KEY2 == 0) key2_req = 1;
      break;

    case GPIO_PIN_4:              /* KEY0(PE4): 鏈綔涓氭湭浣跨敤 */
      break;

    case GPIO_PIN_0:              /* WK_UP(PA0): 鏈綔涓氭湭浣跨敤 */
      break;

    default:
      break;
  }
}
/* USER CODE END 2 */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/

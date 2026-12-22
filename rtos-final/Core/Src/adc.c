/**
  ******************************************************************************
  * @file    adc.c
  * @brief   ADC1 采集：内部温度传感器(通道16) + 内部参考电压 VREFINT(通道17)
  *
  *   为什么选这两个通道？
  *     - 板子上没有任何外扩模块也能采到"真实数据"，不依赖外部接线；
  *     - 采 VREFINT 能反推出 VDDA（供电电压）的真实值，比"假设 3.3V"更准；
  *     - 温度 + 电压两个量，正好够做"采集 -> 处理 -> 显示"整条链路。
  *
  *   关键点：
  *     ADC1 的通道 16/17 是芯片内部通道，必须把 ADC_CR2 的 TSVREFE 位置 1
  *     才能打开温度传感器和 VREFINT 的测量通路（HAL 在配置这两个通道时会自动置位，
  *     并在第一次配置温度传感器后插入约 17us 的稳定延时）。
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "adc.h"

ADC_HandleTypeDef hadc1;

/**
  * @brief  ADC1 初始化（默认通道配成温度传感器，并完成 TSVREFE 使能 + 稳定延时）
  */
void MX_ADC1_Init(void)
{
  ADC_ChannelConfTypeDef sConfig = {0};

  hadc1.Instance                   = ADC1;
  hadc1.Init.ScanConvMode          = ADC_SCAN_DISABLE;
  hadc1.Init.ContinuousConvMode    = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv      = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion       = 1;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /* 先把通道配成内部温度传感器：HAL 会在这里置 TSVREFE 并做稳定延时 */
  sConfig.Channel      = ADC_CHANNEL_TEMPSENSOR;
  sConfig.Rank         = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;   /* 内部通道内阻大，采样时间要长 */
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief  ADC1 底层初始化：只开时钟
  * @note   内部通道不需要配 GPIO；HAL_ADC_MspInit 是在 ADC 使能之前被调用的，
  *         所以不能在这里做校准（校准必须在 ADC 使能之后做）。
  */
void HAL_ADC_MspInit(ADC_HandleTypeDef *adcHandle)
{
  if (adcHandle->Instance == ADC1)
  {
    __HAL_RCC_ADC1_CLK_ENABLE();
  }
}

/**
  * @brief  读一次指定通道的转换结果
  * @param  ch : ADC_CHANNEL_TEMPSENSOR / ADC_CHANNEL_VREFINT 等
  * @retval 12 位转换结果 0~4095
  * @note   流程：重配通道 -> 软件启动 -> 轮询等 EOC -> 读 DR
  */
uint32_t adc_get_result(uint32_t ch)
{
  ADC_ChannelConfTypeDef sConfig = {0};

  sConfig.Channel      = ch;
  sConfig.Rank         = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
  HAL_ADC_ConfigChannel(&hadc1, &sConfig);

  HAL_ADC_Start(&hadc1);
  HAL_ADC_PollForConversion(&hadc1, 10);
  return (uint16_t)HAL_ADC_GetValue(&hadc1);
}

/**
  * @brief  连续读 times 次取平均（抑制噪声）
  * @note   本函数里不能调用 HAL_Delay：RTOS 任务里该用 osDelay/vTaskDelay，
  *         这里干脆不延时，靠多次采样平均，速度更快。
  */
uint32_t adc_get_average(uint32_t ch, uint8_t times)
{
  uint32_t sum = 0;
  uint8_t  t;

  if (times == 0) times = 1;
  for (t = 0; t < times; t++)
  {
    sum += adc_get_result(ch);
  }
  return sum / times;
}

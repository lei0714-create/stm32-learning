/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "dma.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
/* [改动-第30章单通道ADC实验] 使用printf需要包含标准输入输出头文件 */
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* [改动-综合作业一] 串口只发原始值(0~4095), 删除原浮点电压宏, 避免拉入浮点库 */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* [改动-综合作业一] DMA 目标数组(512点,16位) + 采集状态机 + 按键请求标志 */
uint16_t adc_dma_buf[512];        /* DMA 自动写入, 占 SRAM 512*2=1024 字节 */
volatile uint8_t g_key_req = 0;   /* KEY0 按下请求: EXTI 置位, 主循环清零 */
volatile uint8_t g_state   = 0;   /* 0=空闲 1=采集中 2=完成待发送 */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */
  /* [改动-第16章外部中断实验] 轮询方式的key变量已移除，按键改由EXTI中断处理 */
  /* [改动-第30章单通道ADC实验] 本实验变量在while块内声明 */
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  /* [改动-综合作业一] 关键顺序修正: 必须先 MX_DMA_Init() 使能 DMA1 时钟/中断,
     否则 MX_ADC1_Init 的 MspInit 里 HAL_DMA_Init 写 DMA 通道寄存器时时钟未开, 配置会丢失 */
  MX_DMA_Init();
  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_TIM3_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  /* [改动-综合作业一] STM32F1 的 ADC 上电必须执行一次自校准, CubeMX 不自动生成,
     在 MX_ADC1_Init() 之后手动加 */
  HAL_ADCEx_Calibration_Start(&hadc1);

  /* [改动-综合作业一] 开机提示, 串口 115200-8-N-1; 按 KEY0(PE4) 启动一次采集 */
  printf("\r\n===== TIM3 trigger ADC + DMA, 512 points =====\r\n");
  printf("Press KEY0 to start ...\r\n");
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* [改动-综合作业一] 主循环状态机:
       空闲收到 KEY0 请求 -> 先 Start_DMA 让 ADC/DMA 待命, 再启动 TIM3 产生 0.5ms 触发;
       DMA 搬满 512 点(回调置 g_state=2) -> 串口逐点发送原始值, 发完回到空闲。 */
    uint16_t i;

    if (g_key_req)
    {
      g_key_req = 0;
      g_state = 1;
      HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma_buf, 512);  /* 先让 ADC+DMA 待命 */
      HAL_TIM_Base_Start(&htim3);                               /* 再开 TIM3 开始触发 */
      printf("Sampling 512 points (0.5ms/point) ...\r\n");
    }

    if (g_state == 2)
    {
      g_state = 0;
      printf("===== begin 512 samples (0-4095) =====\r\n");
      for (i = 0; i < 512; i++)
      {
        printf("%d\r\n", adc_dma_buf[i]);
      }
      printf("===== end =====\r\n");
    }
  } /* [改动-综合作业一] 补回 while(1) 闭合括号(上一步替换时遗漏) */
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/

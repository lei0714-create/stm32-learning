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
#include "cmsis_os.h"
/* [综合实验] 不再使用串口：本工程所有输出都在 LCD 上，
 * 去掉 usart.h 和 MX_USART1_UART_Init()，可省下 HAL_UART 模块约 1KB Flash */
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
/* [综合实验] 去掉 printf：本工程全部信息都显示在 LCD 上，
 * 而 printf 会把标准库的浮点格式化代码整个拖进来（约 1.5KB），32KB 空间不够用 */
/* [综合实验] 屏幕初始化放在调度器启动之前，后面所有任务都只管刷新内容 */
#include "lcd.h"
/* [综合实验] 温度采集用的 ADC 与 200ms 采样定时器 TIM2 */
#include "adc.h"
#include "tim.h"
/* [综合实验] 中断里给二值信号量需要 FreeRTOS 的头文件 */
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* [软件定时器实验] 本工程不再使用ADC，ADC相关宏已删除 */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void MX_FREERTOS_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* [综合实验] 这两个符号定义在 freertos.c 里，中断服务函数要用：
 *   xSemSampleTrig —— 二值信号量句柄（TIM2 中断里 Give）
 *   g_isr_beats    —— 中断次数计数（显示任务读）
 *   g_isr_overflow —— 信号量已经有人持有时，再来中断的次数 */
extern SemaphoreHandle_t xSemSampleTrig;
extern volatile uint32_t g_isr_beats;
extern volatile uint32_t g_isr_overflow;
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
  MX_GPIO_Init();
  /* USER CODE BEGIN 2 */
  /* [综合实验] ADC1：内部温度传感器 + VREFINT，用于温度采集与供电电压反推 */
  MX_ADC1_Init();

  /* [综合实验] TIM2：200ms 溢出一次（72MHz / 7200 / 2000 = 5Hz），
   * 只负责产生中断，中断里给二值信号量启动采集 */
  MX_TIM2_Init();

  /* [综合实验] LCD 在调度器启动前初始化：
   * 此时没有任务上下文，不存在“别的任务先抢屏幕”的窗口 */
  lcd_init();

  /* [综合实验] 不再使用串口打印：所有运行状态都由显示任务刷到 LCD 上 */
  /* USER CODE END 2 */

  /* Call init function for freertos objects (in freertos.c) */
  MX_FREERTOS_Init();
  /* Start scheduler */
  osKernelStart();

  /* We should never get here as control is now taken by the scheduler */
  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* [改动-FreeRTOS移植] ADC采集+打印已移至freertos.c的StartDefaultTask任务;
     * osKernelStart()启动调度器后不再返回, 此while(1)实际不可达, 故留空 */
  }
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
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM4 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM4) {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */
  /* [综合实验] TIM2 采样定时中断：只做最少的动作 —— 给二值信号量，
   * 真正的 ADC 采集/换算都留给"采集任务"和"处理任务"去做 */
  if (htim->Instance == TIM2)
  {
    BaseType_t woken = pdFALSE;

    g_isr_beats++;

    /* 二值信号量"已经有人持有"时 Give 会失败 —— 说明上一次的触发还没被
     * 采集任务取走。这正是二值信号量"只记一次"的特性，计个数留着显示。 */
    if (xSemaphoreGiveFromISR(xSemSampleTrig, &woken) != pdTRUE)
    {
      g_isr_overflow++;
    }

    /* 如果刚才的 Give 唤醒了更高优先级的任务，请求一次上下文切换 */
    portYIELD_FROM_ISR(woken);
  }
  /* USER CODE END Callback 1 */
}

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

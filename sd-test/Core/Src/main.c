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
#include "sdio.h"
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
/* [鏀瑰姩-缁煎悎浣滀笟浜宂 SD鍗lock瑁歌鍐? 缂撳啿/鍧楀湴鍧€/鎵规/鎸夐敭璇锋眰鏍囧織 */
#define SD_BUF_SIZE        512U          /* 涓€涓€昏緫鍧楀ぇ灏?瀛楄妭) */
#define TEST_START_BLOCK   16384U        /* 璧峰LBA=8MB鍋忕Щ, 閬垮紑Block0(MBR/鍒嗗尯琛? */
#define TEST_MAX_BLOCKS    64U           /* 鏈€澶氬啓64涓潡, 闃叉璇Е鏃犻檺鍐?*/
uint8_t  tx_buf[SD_BUF_SIZE];        /* 鍐欑紦鍐? 濮嬬粓淇濆瓨鏈€杩戝啓鍏ュ潡鐨勬暟鎹? 渚汯EY2瀵规瘮 */
uint8_t  rx_buf[SD_BUF_SIZE];        /* 璇荤紦鍐?*/
uint32_t next_block = TEST_START_BLOCK;  /* 涓嬫KEY1鍐欏叆鐨勫潡鍙?*/
uint32_t last_block = 0;             /* 鏈€杩戝凡鍐欏叆鍧楀彿(KEY2璇诲畠); 0=灏氭湭鍐欒繃 */
uint32_t batch = 0;                  /* 鎵规鍙? 姣忔KEY1鑷, 鍗虫崲涓€鎵规暟鎹?*/
volatile uint8_t key1_req = 0;       /* KEY1(PE3): 鍐欐柊鍧?鏂版暟鎹?*/
volatile uint8_t key2_req = 0;       /* KEY2(PE2): 璇绘渶杩戝潡骞朵笌tx_buf瀵规瘮 */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* [鏀瑰姩-缁煎悎浣滀笟浜宂 杞鍐?涓潡: 鍏充腑鏂槻姝DIO FIFO琚腑鏂墦鏂? 鍐欏畬绛夊崱鍥炲埌TRANSFER鎬?*/
static int sd_write_one(uint32_t blk, uint8_t *buf)
{
    HAL_StatusTypeDef st;
    uint32_t to = 2000000U;
    __disable_irq();
    st = HAL_SD_WriteBlocks(&hsd, buf, blk, 1U, 0xFFFFFFFFU);
    while (HAL_SD_GetCardState(&hsd) != HAL_SD_CARD_TRANSFER)
    {
        if (--to == 0U) { st = HAL_TIMEOUT; break; }
    }
    __enable_irq();
    return (st == HAL_OK) ? 0 : -1;
}

/* [鏀瑰姩-缁煎悎浣滀笟浜宂 杞璇?涓潡: 鍚屾牱鍏充腑鏂苟绛夊緟鍗″洖鍒癟RANSFER鎬?*/
static int sd_read_one(uint32_t blk, uint8_t *buf)
{
    HAL_StatusTypeDef st;
    uint32_t to = 2000000U;
    __disable_irq();
    st = HAL_SD_ReadBlocks(&hsd, buf, blk, 1U, 0xFFFFFFFFU);
    while (HAL_SD_GetCardState(&hsd) != HAL_SD_CARD_TRANSFER)
    {
        if (--to == 0U) { st = HAL_TIMEOUT; break; }
    }
    __enable_irq();
    return (st == HAL_OK) ? 0 : -1;
}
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
  MX_USART1_UART_Init();
  MX_SDIO_SD_Init();
  /* USER CODE BEGIN 2 */
  /* [改动-综合作业二] 按SD就绪标志分支: 无卡提示且不死机, 有卡才读取并打印卡信息 */
  if (!g_sd_ready)
  {
      printf("\r\n===== SDIO Block R/W Test =====\r\n");
      printf("No SD card detected! Please insert a card and reset.\r\n");
  }
  else
  {
      HAL_SD_CardInfoTypeDef ci;
      HAL_SD_CardCIDTypeDef  cid;
      uint32_t cap_mb;

      HAL_SD_GetCardInfo(&hsd, &ci);
      HAL_SD_GetCardCID(&hsd, &cid);
      cap_mb = (uint32_t)(((uint64_t)ci.LogBlockNbr * ci.LogBlockSize) >> 20);

      printf("\r\n===== SDIO Block R/W Test =====\r\n");
      if (ci.CardType == CARD_SDHC_SDXC)
          printf("Card Type: SDHC/SDXC\r\n");
      else
          printf("Card Type: SDSC\r\n");
      printf("Manufacturer ID: %d\r\n", cid.ManufacturerID);
      printf("Block Size: %lu  Total Blocks: %lu  Capacity: %lu MB\r\n",
             (unsigned long)ci.LogBlockSize, (unsigned long)ci.LogBlockNbr,
             (unsigned long)cap_mb);

      if (TEST_START_BLOCK >= ci.LogBlockNbr)
      {
          printf("ERROR: start block %lu out of card range!\r\n",
                 (unsigned long)TEST_START_BLOCK);
      }
      else
      {
          printf("KEY1(PE3): write new block   KEY2(PE2): read & verify\r\n");
      }
  }
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* [改动-综合作业二] 无卡前置: 清按键请求并提示, 下面读写逻辑因请求被清而自然跳过 */
    if (!g_sd_ready)
    {
        if (key1_req || key2_req)
        {
            key1_req = 0;
            key2_req = 0;
            printf("No SD card, operation ignored.\r\n");
        }
        HAL_Delay(10);
    }

    /* [改动-综合作业二] 处理按键请求: SD块读写耗时, 放主循环执行, 不放在中断里 */
    if (key1_req)
    {
        uint32_t i;
        key1_req = 0;

        if (next_block >= TEST_START_BLOCK + TEST_MAX_BLOCKS)
        {
            printf("Reach %u test-block limit, stop writing.\r\n",
                   (unsigned)TEST_MAX_BLOCKS);
        }
        else
        {
            batch++;
            /* 换一批数据: 头部写魔数/批次/块号, 其余按(3*i+batch)填充, 每批不同 */
            tx_buf[0] = 0xA5U;
            tx_buf[1] = (uint8_t)(batch & 0xFFU);
            tx_buf[2] = (uint8_t)((batch >> 8) & 0xFFU);
            tx_buf[3] = (uint8_t)(next_block & 0xFFU);
            tx_buf[4] = (uint8_t)((next_block >> 8) & 0xFFU);
            for (i = 5U; i < SD_BUF_SIZE; i++)
            {
                tx_buf[i] = (uint8_t)((i * 3U + batch) & 0xFFU);
            }

            if (sd_write_one(next_block, tx_buf) == 0)
            {
                last_block = next_block;
                printf("Batch %lu: WRITE block %lu OK\r\n",
                       (unsigned long)batch, (unsigned long)last_block);
                next_block++;
            }
            else
            {
                printf("Batch %lu: WRITE block %lu FAILED\r\n",
                       (unsigned long)batch, (unsigned long)next_block);
            }
        }
    }

    if (key2_req)
    {
        uint32_t i, err_cnt = 0U, first_err = 0xFFFFFFFFU;
        key2_req = 0;

        if (last_block == 0U)
        {
            printf("No block written yet, press KEY1 first.\r\n");
        }
        else if (sd_read_one(last_block, rx_buf) != 0)
        {
            printf("READ block %lu FAILED\r\n", (unsigned long)last_block);
        }
        else
        {
            /* 逐字节对比: 此时还未按下次KEY1, tx_buf是最近写入块的数据 */
            for (i = 0U; i < SD_BUF_SIZE; i++)
            {
                if (rx_buf[i] != tx_buf[i])
                {
                    if (err_cnt == 0U) first_err = i;
                    err_cnt++;
                }
            }
            if (err_cnt == 0U)
            {
                printf("READ block %lu: VERIFY OK, all %u bytes match\r\n",
                       (unsigned long)last_block, (unsigned)SD_BUF_SIZE);
            }
            else
            {
                printf("READ block %lu: MISMATCH, %lu error byte(s), first at %lu\r\n",
                       (unsigned long)last_block, (unsigned long)err_cnt,
                       (unsigned long)first_err);
            }
        }
    }
} /* [改动-综合作业二] while(1)闭合括号(BEGIN3区间含该括号) */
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

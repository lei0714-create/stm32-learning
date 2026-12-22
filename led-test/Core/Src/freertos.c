/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.</center></h2>
  *
  * This software component is licensed by ST under Ultimate Liberty license
  * SLA0044, the "License"; You may not use this file except in compliance with
  * the License. You may obtain a copy of the License at:
  *                             www.st.com/SLA0044
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
/* [�Ķ�-FreeRTOS��ֲ] �����е���ADC�ɼ�������printf, ������Ӧͷ�ļ� */
/* [MOD-queue] key_scan() and key macros are in gpio.h; ADC is not used in this experiment */
#include "gpio.h"
/* [MOD-lcd] ALIENTEK TFTLCD (FSMC) driver, output on screen instead of uart */
#include "lcd.h"
#include <stdio.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* [�Ķ�-FreeRTOS��ֲ] ADC��ѹ�����??, ��main.c����һ��(3.3V�ο�, 12λ������4096) */
/* [MOD-queue] big-data payload size */
#define BIG_DATA_PAYLOAD_SIZE   200

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
/* [MOD-queue] big data block: too large to copy through a queue,
 * only its address is sent to big_data_queue. */
typedef struct {
    uint32_t id;                              /* data id, increments on each WK_UP */
    uint32_t length;                          /* payload length */
    uint8_t  payload[BIG_DATA_PAYLOAD_SIZE];  /* large payload */
} big_data_t;

static big_data_t s_big_data;

/* USER CODE END Variables */
osThreadId start_TaskHandle;
osMessageQId key_queueHandle;
osMessageQId big_data_queueHandle;

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
/* [MOD-queue] tasks created dynamically by start_task */
void Task1(void const * argument);
void Task2(void const * argument);
void Task3(void const * argument);
/* USER CODE END FunctionPrototypes */

void StartTask(void const * argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* GetIdleTaskMemory prototype (linked to static allocation support) */
void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize );

/* USER CODE BEGIN GET_IDLE_TASK_MEMORY */
static StaticTask_t xIdleTaskTCBBuffer;
static StackType_t xIdleStack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize )
{
  *ppxIdleTaskTCBBuffer = &xIdleTaskTCBBuffer;
  *ppxIdleTaskStackBuffer = &xIdleStack[0];
  *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
  /* place for user code */
}
/* USER CODE END GET_IDLE_TASK_MEMORY */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* [MOD-queue] no semaphore used in this experiment */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* definition and creation of key_queue */
  osMessageQDef(key_queue, 1, 4);
  key_queueHandle = osMessageCreate(osMessageQ(key_queue), NULL);

  /* definition and creation of big_data_queue */
  osMessageQDef(big_data_queue, 1, 4);
  big_data_queueHandle = osMessageCreate(osMessageQ(big_data_queue), NULL);

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* definition and creation of start_Task */
  osThreadDef(start_Task, StartTask, osPriorityHigh, 0, 128);
  start_TaskHandle = osThreadCreate(osThread(start_Task), NULL);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

}

/* USER CODE BEGIN Header_StartTask */
/**
  * @brief  Function implementing the start_Task thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartTask */
void StartTask(void const * argument)
{
  /* USER CODE BEGIN StartTask */
  /* [MOD-lcd] init TFTLCD and draw static labels */
  lcd_init();
  lcd_show_string(10, 10, 220, 16, 16, "FreeRTOS Queue", RED);
  lcd_show_string(10, 32, 220, 16, 16, "start_task done", BLUE);
  lcd_show_string(10, 62, 220, 16, 16, "Key Queue:", BLACK);
  lcd_show_string(10, 88, 220, 16, 16, "wait key....", GRAY);
  lcd_show_string(10, 118, 220, 16, 16, "Big Data:", BLACK);
  lcd_show_string(10, 144, 220, 16, 16, "addr:0x", BLACK);
  lcd_show_string(10, 170, 220, 16, 16, "id:", BLACK);
  lcd_show_string(80, 170, 220, 16, 16, "len:", BLACK);
  lcd_show_string(10, 196, 220, 16, 16, "sum:", BLACK);

  /* [MOD-queue] start_task creates task1/task2/task3, then deletes itself */
  osThreadDef(task1, Task1, osPriorityNormal, 0, 128);
  osThreadDef(task2, Task2, osPriorityBelowNormal, 0, 128);
  osThreadDef(task3, Task3, osPriorityLow, 0, 128);

  osThreadCreate(osThread(task1), NULL);
  osThreadCreate(osThread(task2), NULL);
  osThreadCreate(osThread(task3), NULL);

  printf("=== FreeRTOS queue experiment ===\r\n");
  printf("start_task created task1/2/3, delete self\r\n");

  osThreadTerminate(NULL);   /* delete start_task itself */

  /* Infinite loop */
  for(;;)
  {
    osDelay(1);
  }
  /* USER CODE END StartTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
/* [MOD-queue] fill the big data block */
static void prepare_big_data(big_data_t *d)
{
    uint32_t i;
    d->id++;
    d->length = BIG_DATA_PAYLOAD_SIZE;
    for (i = 0; i < BIG_DATA_PAYLOAD_SIZE; i++)
    {
        d->payload[i] = (uint8_t)(d->id + i);
    }
}

/* task1: scan keys. KEY0/KEY1 -> key_queue; WK_UP -> big_data_queue(addr) */
void Task1(void const * argument)
{
    uint8_t key = 0;

    for (;;)
    {
        key = key_scan(0);
        if (key == KEY0_PRES || key == KEY1_PRES)
        {
            /* copy key value into key_queue, non-blocking */
            osMessagePut(key_queueHandle, (uint32_t)key, 0);
        }
        else if (key == WKUP_PRES)
        {
            prepare_big_data(&s_big_data);
            /* only the address is queued, not the whole block */
            osMessagePut(big_data_queueHandle, (uint32_t)&s_big_data, 0);
        }
        osDelay(10);
    }
}

/* [MOD-lcd] convert uint32 to a fixed 8-digit hex string (no sprintf, saves stack) */
static void u32_to_hex(uint32_t v, char *out)
{
    static const char hx[16] = {'0','1','2','3','4','5','6','7',
                                '8','9','A','B','C','D','E','F'};
    uint8_t i;
    for (i = 0; i < 8; i++)
    {
        out[i] = hx[(v >> (28 - i * 4)) & 0x0F];
    }
    out[8] = 0;
}

/* task2: read key value from key_queue and show it on LCD */
void Task2(void const * argument)
{
    osEvent evt;

    for (;;)
    {
        evt = osMessageGet(key_queueHandle, osWaitForever);
        if (evt.status == osEventMessage)
        {
            switch (evt.value.v)
            {
                case KEY0_PRES:
                    lcd_show_string(10, 88, 220, 16, 16, "KEY0 pressed!", RED);
                    break;

                case KEY1_PRES:
                    lcd_show_string(10, 88, 220, 16, 16, "KEY1 pressed!", RED);
                    break;

                default:
                    lcd_show_string(10, 88, 220, 16, 16, "unknown key  ", BLUE);
                    break;
            }
        }
    }
}

/* task3: read big-data address from big_data_queue, access data by address */
void Task3(void const * argument)
{
    osEvent evt;
    big_data_t *p;
    uint32_t i;
    uint32_t sum;
    char hexbuf[9];

    for (;;)
    {
        evt = osMessageGet(big_data_queueHandle, osWaitForever);
        if (evt.status == osEventMessage)
        {
            p = (big_data_t *)evt.value.v;

            /* access the big data through the received address */
            sum = 0;
            for (i = 0; i < p->length; i++)
            {
                sum += p->payload[i];
            }

            /* [MOD-lcd] show addr/id/len/sum on LCD at fixed positions */
            u32_to_hex((uint32_t)p, hexbuf);
            lcd_show_string(70, 144, 160, 16, 16, hexbuf, BLACK);
            lcd_show_num(32, 170, p->id, 3, 16, BLACK);
            lcd_show_num(116, 170, p->length, 3, 16, BLACK);
            lcd_show_num(46, 196, sum, 5, 16, BLACK);
        }
    }
}
/* USER CODE END Application */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/

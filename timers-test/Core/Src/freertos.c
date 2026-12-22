/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : FreeRTOS 软件定时器实验（对应正点原子 Freertos 例程 15）
  *
  *   学习目标：掌握软件定时器的 6 个核心 API 调用方式
  *     xTimerCreate()        创建（周期/单次、回调函数、ID）
  *     xTimerStart()         启动（第二参数 = 等待命令队列的阻塞时间）
  *     xTimerStop()          停止
  *     xTimerChangePeriod()  运行中改周期
  *     xTimerIsTimerActive() 查询是否在运行
  *     xTimerGetPeriod()     查询当前周期
  *
  *   三个按键：
  *     KEY0  -> 启动 Timer1 + Timer2
  *     KEY1  -> 停止 Timer1 + Timer2
  *     WK_UP -> 切换 Timer1 周期 1000ms / 500ms / 2000ms
  *
  *   设计要点（很重要）：
  *     1. 定时器回调运行在「定时器服务任务」上下文里，不是 task1 里；
  *        所以回调必须是短小的，这里只做计数。
  *     2. 屏幕只在 task1 里刷新，回调绝不碰 LCD —— 避免两个上下文抢屏。
  *     3. 软件定时器不是中断，精度受「定时器服务任务」的调度延迟影响，
  *        不适合做微秒级/严格周期的事情（那种要用硬件定时器）。
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "gpio.h"      /* key_scan() 与 KEY0_PRES/KEY1_PRES/WKUP_PRES */
#include "lcd.h"       /* lcd_show_string / lcd_show_xnum / lcd_clear */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define PERIOD_TAB_NUM      3
#define UI_REFRESH_TICKS    100      /* task1 每 100ms 刷新一次显示 */
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
static TimerHandle_t xTimer1 = NULL;     /* 周期定时器：1s 周期，一直重复 */
static TimerHandle_t xTimer2 = NULL;     /* 单次定时器：只响一次 */

static volatile uint32_t timer1_count = 0;   /* Timer1 回调次数（被中断式上下文改写，加 volatile） */
static volatile uint32_t timer2_count = 0;   /* Timer2 回调次数 */

static uint8_t period_idx = 0;                                       /* 当前周期档位 */
static const uint16_t period_tab[PERIOD_TAB_NUM] = {1000, 500, 2000}; /* 三档周期(ms) */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void MX_FREERTOS_Init(void);
/* USER CODE BEGIN PFP */
void StartTask(void const * argument);
void Task1(void const * argument);
static void ui_draw_layout(void);
static void ui_refresh(void);
static void ui_msg(char *s);
/* USER CODE END PFP */

/* USER CODE BEGIN 0 */
/**
  * @brief  Timer1 回调：周期定时器，每到一个周期被调用一次
  * @note   运行在定时器服务任务里，必须短小；这里只累加计数
  */
static void vTimer1Callback(TimerHandle_t xTimer)
{
  (void)xTimer;
  timer1_count++;
}

/**
  * @brief  Timer2 回调：单次定时器，超时后自动停止，不再被调用
  */
static void vTimer2Callback(TimerHandle_t xTimer)
{
  (void)xTimer;
  timer2_count++;
}

/**
  * @brief  画一次静态标签（之后只做原地覆盖刷新）
  */
static void ui_draw_layout(void)
{
  lcd_clear(WHITE);
  lcd_show_string(10, 10, 220, 16, 16, "FreeRTOS Soft Timer", RED);

  lcd_show_string(10, 42, 220, 16, 16, "T1 period:", BLACK);
  lcd_show_string(10, 68, 220, 16, 16, "T1 state :", BLACK);
  lcd_show_string(10, 94, 220, 16, 16, "T1 count :", BLACK);
  lcd_show_string(10, 120, 220, 16, 16, "T2 state :", BLACK);
  lcd_show_string(10, 146, 220, 16, 16, "T2 count :", BLACK);

  lcd_show_string(10, 186, 220, 16, 16, "KEY0 : start both", BLUE);
  lcd_show_string(10, 208, 220, 16, 16, "KEY1 : stop  both", BLUE);
  lcd_show_string(10, 230, 220, 16, 16, "WK_UP: T1 period ", BLUE);

  lcd_show_string(10, 262, 220, 16, 16, "msg:", BLACK);
}

/**
  * @brief  刷新动态数据（周期 / 运行状态 / 计数）
  * @note   lcd_show_xnum 的 mode 位：0x80=前面补 0，0=前面补空格；
  *         定宽输出才不会留下上一帧的残影
  */
static void ui_refresh(void)
{
  uint32_t period_ms;

  /* xTimerGetPeriod 返回的是 tick 数，要乘上每个 tick 的毫秒数 */
  period_ms = (uint32_t)xTimerGetPeriod(xTimer1) * portTICK_PERIOD_MS;
  lcd_show_xnum(110, 42, period_ms, 5, 16, 0, BLUE);

  /* xTimerIsTimerActive 返回 pdTRUE / pdFALSE */
  if (xTimerIsTimerActive(xTimer1) != pdFALSE)
    lcd_show_string(110, 68, 120, 16, 16, "ACTIVE ", GREEN);
  else
    lcd_show_string(110, 68, 120, 16, 16, "STOPPED", GRAY);

  lcd_show_xnum(110, 94, timer1_count, 5, 16, 0, RED);

  if (xTimerIsTimerActive(xTimer2) != pdFALSE)
    lcd_show_string(110, 120, 120, 16, 16, "ACTIVE ", GREEN);
  else
    lcd_show_string(110, 120, 120, 16, 16, "STOPPED", GRAY);

  lcd_show_xnum(110, 146, timer2_count, 5, 16, 0, RED);
}

/**
  * @brief  在屏幕底部显示一条提示信息
  */
static void ui_msg(char *s)
{
  lcd_show_string(50, 262, 180, 16, 16, s, RED);
}
/* USER CODE END 0 */

/* ------------------------------------------------------------------------- */
/**
  * @brief  FreeRTOS 初始化函数，main.c 里在 osKernelStart() 之前调用一次
  */
void MX_FREERTOS_Init(void)
{
  /* USER CODE BEGIN MX_FREERTOS_Init */

  /* 只创建一个启动任务 StartTask；定时器和 task1 都由它在调度器运行后创建
     （xTimerCreate 需要定时器服务任务已存在，所以不能在 main 里建） */
  osThreadDef(start_task, StartTask, osPriorityNormal, 0, 192);
  osThreadCreate(osThread(start_task), NULL);

  /* USER CODE END MX_FREERTOS_Init */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/**
  * @brief  启动任务：建定时器、画界面、建 task1，然后删掉自己
  * @note   定时器在这里创建，因此必须在调度器起来之后才能创建（
  *         xTimerCreate 内部要用到定时器服务任务），所以放在任务里而不是 main 里
  */
void StartTask(void const * argument)
{
  (void)argument;

  /* 1. 画静态界面 */
  ui_draw_layout();

  /* 2. 创建两个软件定时器
   *    xTimerCreate(名字, 周期tick, 是否自动重载, 定时器ID, 回调函数)
   *      pdTRUE  = 周期定时器，到点后自动重新计时
   *      pdFALSE = 单次定时器，到点后进入停止状态
   */
  xTimer1 = xTimerCreate("Timer1",
                         pdMS_TO_TICKS(period_tab[0]),
                         pdTRUE,
                         (void *)1,
                         vTimer1Callback);
  xTimer2 = xTimerCreate("Timer2",
                         pdMS_TO_TICKS(1000),
                         pdFALSE,
                         (void *)2,
                         vTimer2Callback);

  if ((xTimer1 == NULL) || (xTimer2 == NULL))
  {
    ui_msg("create failed!");
    for (;;)
    {
      osDelay(1000);
    }
  }

  /* 3. 建立 task1（按键 + 刷新显示都在它里面） */
  osThreadDef(task1, Task1, osPriorityNormal, 0, 128);
  osThreadCreate(osThread(task1), NULL);

  ui_msg("press KEY0 to start");

  /* 4. start_task 使命完成，删掉自己 */
  osThreadTerminate(NULL);
}

/**
  * @brief  task1：扫描按键 -> 调用定时器 API；并周期刷新 LCD
  */
void Task1(void const * argument)
{
  uint8_t key = 0;

  (void)argument;

  for (;;)
  {
    key = key_scan(0);

    if (key == KEY0_PRES)                       /* ---- xTimerStart ---- */
    {
      /* 第二个参数是「等待定时器命令队列」的最长阻塞时间，
         这里给 0 表示不阻塞；给 10 则表示最多等 10 个 tick */
      xTimerStart(xTimer1, 0);
      xTimerStart(xTimer2, 0);
      ui_msg("KEY0: timers started");
    }
    else if (key == KEY1_PRES)                  /* ---- xTimerStop ---- */
    {
      xTimerStop(xTimer1, 0);
      xTimerStop(xTimer2, 0);
      ui_msg("KEY1: timers stopped");
    }
    else if (key == WKUP_PRES)                  /* ---- xTimerChangePeriod ---- */
    {
      period_idx++;
      if (period_idx >= PERIOD_TAB_NUM)
      {
        period_idx = 0;
      }
      /* 改周期：定时器在运行中会被重新计时；不在运行则只是记下新周期 */
      xTimerChangePeriod(xTimer1,
                         pdMS_TO_TICKS(period_tab[period_idx]),
                         0);
      ui_msg("WK_UP: period changed");
    }
    else
    {
      /* 没有按键：定期刷新显示 */
    }

    ui_refresh();
    osDelay(UI_REFRESH_TICKS);
  }
}
/* USER CODE END Application */

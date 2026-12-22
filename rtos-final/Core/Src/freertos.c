/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : FreeRTOS 综合实验
  *
  *   考核点（每一项都在下面有对应代码）：
  *     1. 任务管理     —— 5 个任务，不同优先级/栈大小，任务还能自己删除自己
  *     2. 二值信号量   —— TIM2 硬件定时中断 -> 采集任务（FromISR 版本）
  *     3. 计数信号量   —— 按键"攒"采集请求，采集任务一次把存货全部取走
  *     4. 队列         —— 采集任务把原始数据打包送给处理任务（值传递，不是指针）
  *     5. 事件组       —— 按键置位 / 定时器置位，不同任务各取所需的事件位
  *     6. 软件定时器   —— 1s 周期统计采样率；3s 单次定时器自动关闭报警
  *     7. 中断管理     —— 中断里只给信号量，绝不做耗时操作；用 portYIELD_FROM_ISR
  *
  *   数据流：
  *     TIM2 中断(200ms) --二值信号量--> 采集任务 --队列--> 处理任务 --统计--> 显示任务
  *     按键任务 --计数信号量--> 采集任务
  *     按键任务 --事件组--> 采集/处理/显示任务
  *     软件定时器 --事件组--> 处理任务
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "event_groups.h"
#include "timers.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "gpio.h"   /* key_scan() / KEY0_PRES ... */
#include "lcd.h"    /* lcd_show_string / lcd_show_xnum */
#include "adc.h"    /* adc_get_average / adc_get_result */
#include "tim.h"    /* htim2 */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* 队列里传的一"包"数据：一次采集的两个原始值 + 序号 */
typedef struct
{
  uint16_t raw_temp;   /* 温度通道原始值 0~4095 */
  uint16_t raw_vref;   /* VREFINT 通道原始值 0~4095 */
  uint32_t seq;        /* 第几次采集 */
} SampleMsg_t;

/* 处理任务算出来的统计量（多个任务要读，用互斥量保护） */
typedef struct
{
  uint32_t n;          /* 已处理样本数 */
  int32_t  sum_x10;    /* 温度累加（单位 0.1℃） */
  int16_t  last_x10;   /* 最新温度 0.1℃ */
  int16_t  max_x10;    /* 最高温度 0.1℃ */
  int16_t  min_x10;    /* 最低温度 0.1℃ */
  uint32_t vdda_mv;    /* 反推出的供电电压 mV */
} Stats_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define Q_SAMPLE_LEN      8      /* 队列深度 */
#define SEM_MANUAL_MAX    5      /* 计数信号量最大计数：最多"攒"5次按键请求 */
#define TEMP_AVG_TIMES    4      /* 每次采集内部平均 4 次 */

/* 任务优先级（数字越大优先级越高，configMAX_PRIORITIES = 7，最大到 6） */
#define PRIO_START        4
#define PRIO_ACQUIRE      3
#define PRIO_PROCESS      2
#define PRIO_KEY          2
#define PRIO_DISPLAY      1

/* 任务栈（单位：字，1 字 = 4 字节） */
#define STK_START         128
#define STK_ACQUIRE       256
#define STK_PROCESS       192
#define STK_KEY           128
#define STK_DISPLAY       192

/* 事件组的位定义 */
#define BIT_PAUSE         (1u << 0)   /* 暂停采集（KEY1 切换） */
#define BIT_RESET         (1u << 1)   /* 清零统计（KEY2） */
#define BIT_RATE          (1u << 2)   /* 1s 到点，请处理任务算一次采样率 */
#define BIT_ALARM_EN      (1u << 3)   /* 报警功能使能（WK_UP 切换） */
#define BIT_ALARM         (1u << 4)   /* 温度超限（处理任务置位） */

#define ALARM_TEMP_X10    400         /* 报警阈值 40.0℃，单位 0.1℃ */

/* LCD 布局：14 行，行距 22，从 y=8 开始 */
#define UI_Y0             8
#define UI_DY             22
#define UI_VX             100         /* 数值列起始 x */
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
/* ---- 内核对象（句柄） ---- */
SemaphoreHandle_t   xSemSampleTrig = NULL;   /* 二值信号量：TIM2 中断 -> 采集任务 */
SemaphoreHandle_t   xSemManual     = NULL;   /* 计数信号量：按键 -> 采集任务 */
static QueueHandle_t     xQSample  = NULL;   /* 队列：采集 -> 处理 */
static EventGroupHandle_t xEvt     = NULL;   /* 事件组 */
static SemaphoreHandle_t xMutexStat = NULL;  /* 互斥量：保护 xStats */
static TimerHandle_t     xTimerRate = NULL;  /* 1s 周期定时器 */
static TimerHandle_t     xTimerAlarmOff = NULL; /* 3s 单次定时器 */

/* ---- 中断/任务之间共享的计数（volatile：可能在中断里被改） ---- */
volatile uint32_t g_isr_beats    = 0;   /* TIM2 中断次数 */
volatile uint32_t g_isr_overflow = 0;   /* 中断给信号量时"已有人持有"的次数 */
volatile uint32_t g_sample_cnt   = 0;   /* 采集任务实际采到的样本数 */
volatile uint32_t g_q_drop       = 0;   /* 队列满导致的丢弃次数 */
volatile uint32_t g_manual_req   = 0;   /* 按键手动请求累计次数 */
volatile uint32_t g_tmr_rate_cnt = 0;   /* 1s 定时器回调次数 */
volatile uint32_t g_tmr_alarm_cnt= 0;   /* 3s 单次定时器回调次数 */
volatile uint32_t g_rate         = 0;   /* 最近 1s 的采样率(样本/秒) */

static Stats_t      xStats;             /* 统计量 */
static const char  *volatile g_msg = "init";  /* 底部提示信息 */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void MX_FREERTOS_Init(void);
/* USER CODE BEGIN PFP */
static void TaskStart(void *argument);
static void TaskAcquire(void *argument);
static void TaskProcess(void *argument);
static void TaskKey(void *argument);
static void TaskDisplay(void *argument);

static void vTimerRateCallback(TimerHandle_t xTimer);
static void vTimerAlarmCallback(TimerHandle_t xTimer);

static void ui_layout(void);
static void ui_refresh(void);
static void ui_str(uint16_t x, uint16_t y, const char *s, uint16_t color);
static void ui_num(uint16_t x, uint16_t y, int32_t v, uint8_t len, uint16_t color);
/* USER CODE END PFP */

/* USER CODE BEGIN 0 */
/* ======================= 软件定时器回调 ======================= */
/**
  * @brief 1s 周期定时器回调：只置一个事件位，真正的统计交给处理任务做
  * @note  回调运行在"定时器服务任务"上下文，属于任务上下文，
  *        所以可以调用 xEventGroupSetBits（它不能在中断里调用！）。
  */
static void vTimerRateCallback(TimerHandle_t xTimer)
{
  (void)xTimer;
  g_tmr_rate_cnt++;
  xEventGroupSetBits(xEvt, BIT_RATE);
}

/**
  * @brief 3s 单次定时器回调：自动关闭报警使能
  */
static void vTimerAlarmCallback(TimerHandle_t xTimer)
{
  (void)xTimer;
  g_tmr_alarm_cnt++;
  xEventGroupClearBits(xEvt, BIT_ALARM_EN | BIT_ALARM);
  g_msg = "alarm auto off (3s)";
}

/* ======================= 屏幕辅助函数 ======================= */
static void ui_str(uint16_t x, uint16_t y, const char *s, uint16_t color)
{
  /* lcd_show_string 的参数类型是 char *（函数内部不改内容），这里显式去掉 const */
  lcd_show_string(x, y, 200, 16, 16, (char *)s, color);
}

static void ui_num(uint16_t x, uint16_t y, int32_t v, uint8_t len, uint16_t color)
{
  /* mode = 0：左侧补空格，定宽输出不会留下上一帧残影 */
  lcd_show_xnum(x, y, (uint32_t)v, len, 16, 0, color);
}

/* 画一次静态标签，之后只原地覆盖数值 */
static void ui_layout(void)
{
  lcd_clear(WHITE);
  ui_str(8, UI_Y0, "RTOS INTEGRATION DEMO", RED);

  ui_str(8, UI_Y0 + 1 * UI_DY, "State :", BLACK);
  ui_str(8, UI_Y0 + 2 * UI_DY, "ISR   :", BLACK);
  ui_str(8, UI_Y0 + 3 * UI_DY, "Samples:", BLACK);
  ui_str(8, UI_Y0 + 4 * UI_DY, "Queue :", BLACK);
  ui_str(8, UI_Y0 + 5 * UI_DY, "Temp  :", BLACK);
  ui_str(8, UI_Y0 + 6 * UI_DY, "Vdda  :", BLACK);
  ui_str(8, UI_Y0 + 7 * UI_DY, "AvgT  :", BLACK);
  ui_str(8, UI_Y0 + 8 * UI_DY, "MaxT  :", BLACK);
  ui_str(8, UI_Y0 + 9 * UI_DY, "Rate  :", BLACK);
  ui_str(8, UI_Y0 + 10 * UI_DY, "Tmr1s :", BLACK);
  ui_str(8, UI_Y0 + 11 * UI_DY, "Alarm :", BLACK);

  ui_str(8, UI_Y0 + 12 * UI_DY, "K0:samp K1:pause", BLUE);
  ui_str(8, UI_Y0 + 13 * UI_DY, "msg:", GRAY);
}

/* 刷新动态部分 */
static void ui_refresh(void)
{
  Stats_t  s;
  EventBits_t bits;
  uint16_t vx = UI_VX;
  int16_t  t;

  /* 1. 取一份统计快照（持锁时间尽量短） */
  xSemaphoreTake(xMutexStat, portMAX_DELAY);
  s = xStats;
  xSemaphoreGive(xMutexStat);

  bits = xEventGroupGetBits(xEvt);

  /* 2. 运行状态 */
  if (bits & BIT_PAUSE)
    ui_str(vx, UI_Y0 + 1 * UI_DY, "PAUSED ", RED);
  else
    ui_str(vx, UI_Y0 + 1 * UI_DY, "RUNNING", GREEN);

  /* 3. 中断次数 / 采样次数 / 队列深度 */
  ui_num(vx, UI_Y0 + 2 * UI_DY, (int32_t)g_isr_beats, 5, BLUE);
  ui_num(vx, UI_Y0 + 3 * UI_DY, (int32_t)g_sample_cnt, 5, BLUE);
  ui_num(vx, UI_Y0 + 4 * UI_DY, (int32_t)uxQueueMessagesWaiting(xQSample), 2, BLUE);
  ui_str(vx + 20, UI_Y0 + 4 * UI_DY, "/8", GRAY);

  /* 4. 温度：整数部分 3 位 + 小数点 + 1 位小数 + C */
  t = s.last_x10;
  if (t < 0) { t = 0; }
  ui_num(vx, UI_Y0 + 5 * UI_DY, t / 10, 3, (bits & BIT_ALARM) ? RED : BLUE);
  ui_str(vx + 24, UI_Y0 + 5 * UI_DY, ".", BLACK);
  ui_num(vx + 32, UI_Y0 + 5 * UI_DY, t % 10, 1, (bits & BIT_ALARM) ? RED : BLUE);
  ui_str(vx + 40, UI_Y0 + 5 * UI_DY, " C", BLACK);

  /* 5. Vdda（由 VREFINT 反推） */
  ui_num(vx, UI_Y0 + 6 * UI_DY, (int32_t)s.vdda_mv, 4, BLUE);
  ui_str(vx + 32, UI_Y0 + 6 * UI_DY, " mV", GRAY);

  /* 6. 平均温度 / 最高温度 */
  t = (s.n != 0) ? (int16_t)(s.sum_x10 / (int32_t)s.n) : 0;
  ui_num(vx, UI_Y0 + 7 * UI_DY, t / 10, 3, BLUE);
  ui_str(vx + 24, UI_Y0 + 7 * UI_DY, ".", BLACK);
  ui_num(vx + 32, UI_Y0 + 7 * UI_DY, t % 10, 1, BLUE);

  t = s.max_x10;
  ui_num(vx, UI_Y0 + 8 * UI_DY, t / 10, 3, BLUE);
  ui_str(vx + 24, UI_Y0 + 8 * UI_DY, ".", BLACK);
  ui_num(vx + 32, UI_Y0 + 8 * UI_DY, t % 10, 1, BLUE);

  /* 7. 采样率（1s 定时器触发的统计） */
  ui_num(vx, UI_Y0 + 9 * UI_DY, (int32_t)g_rate, 3, BLUE);
  ui_str(vx + 24, UI_Y0 + 9 * UI_DY, "/s", GRAY);

  /* 8. 软件定时器回调次数 */
  ui_num(vx, UI_Y0 + 10 * UI_DY, (int32_t)g_tmr_rate_cnt, 3, BLUE);

  /* 9. 报警状态 */
  if (bits & BIT_ALARM_EN)
  {
    if (bits & BIT_ALARM)
      ui_str(vx, UI_Y0 + 11 * UI_DY, "OVER TEMP!", RED);
    else
      ui_str(vx, UI_Y0 + 11 * UI_DY, "ON  (ok)  ", GREEN);
  }
  else
  {
    ui_str(vx, UI_Y0 + 11 * UI_DY, "OFF       ", GRAY);
  }

  /* 10. 底部提示 */
  ui_str(48, UI_Y0 + 13 * UI_DY, g_msg, RED);
}
/* USER CODE END 0 */

/* ------------------------------------------------------------------------- */
/**
  * @brief  创建所有内核对象和任务
  * @note   在 osKernelStart() 之前调用：此时可以创建对象（堆已就绪），
  *         但任务要等调度器启动后才真正开始运行。
  */
void MX_FREERTOS_Init(void)
{
  /* USER CODE BEGIN MX_FREERTOS_Init */
  /* ---- 1. 同步与通信对象 ---- */
  xSemSampleTrig = xSemaphoreCreateBinary();                     /* 二值信号量 */
  xSemManual     = xSemaphoreCreateCounting(SEM_MANUAL_MAX, 0);  /* 计数信号量 */
  xQSample       = xQueueCreate(Q_SAMPLE_LEN, sizeof(SampleMsg_t));
  xEvt           = xEventGroupCreate();
  xMutexStat     = xSemaphoreCreateMutex();

  /* ---- 2. 软件定时器 ---- */
  xTimerRate = xTimerCreate("Rate1s",
                            pdMS_TO_TICKS(1000),
                            pdTRUE,              /* 周期定时器 */
                            (void *)0,
                            vTimerRateCallback);
  xTimerAlarmOff = xTimerCreate("AlarmOff",
                                pdMS_TO_TICKS(3000),
                                pdFALSE,          /* 单次定时器 */
                                (void *)1,
                                vTimerAlarmCallback);

  /* ---- 3. 任务 ---- */
  xTaskCreate(TaskStart,   "start",   STK_START,   NULL, PRIO_START,   NULL);
  xTaskCreate(TaskAcquire, "acquire", STK_ACQUIRE, NULL, PRIO_ACQUIRE, NULL);
  xTaskCreate(TaskProcess, "process", STK_PROCESS, NULL, PRIO_PROCESS, NULL);
  xTaskCreate(TaskKey,     "key",     STK_KEY,     NULL, PRIO_KEY,     NULL);
  xTaskCreate(TaskDisplay, "display", STK_DISPLAY, NULL, PRIO_DISPLAY, NULL);
  /* USER CODE END MX_FREERTOS_Init */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/**
  * @brief 启动任务：画界面 -> 启动硬件定时器 -> 启动软件定时器 -> 删除自己
  * @note  TIM2 必须等调度器起来了才能开中断（中断里要调用 FromISR API）
  */
static void TaskStart(void *argument)
{
  (void)argument;

  ui_layout();
  g_msg = "system starting";

  /* 软件定时器在调度器运行后启动更稳妥 */
  xTimerStart(xTimerRate, 0);

  /* 启动 TIM2：从这一刻起每 200ms 进一次中断 */
  HAL_TIM_Base_Start_IT(&htim2);

  g_msg = "system running";

  /* 任务管理演示：任务可以自己删除自己 */
  vTaskDelete(NULL);
}

/**
  * @brief 采集任务：等中断给的二值信号量 -> 采 ADC -> 打包进队列
  * @note  优先级 3，比处理/显示都高：数据来了立刻取走，避免被覆盖
  */
static void TaskAcquire(void *argument)
{
  SampleMsg_t msg;

  (void)argument;

  for (;;)
  {
    /* ==== 二值信号量：永久阻塞等 TIM2 中断 ==== */
    if (xSemaphoreTake(xSemSampleTrig, portMAX_DELAY) != pdTRUE)
    {
      continue;
    }

    /* 暂停时把这次触发丢掉（事件组查询，非阻塞） */
    if (xEventGroupGetBits(xEvt) & BIT_PAUSE)
    {
      continue;
    }

    /* ==== 计数信号量：把按键攒下的请求一次补齐 ==== */
    do
    {
      msg.raw_temp = (uint16_t)adc_get_average(ADC_CHANNEL_TEMPSENSOR, TEMP_AVG_TIMES);
      msg.raw_vref = (uint16_t)adc_get_average(ADC_CHANNEL_VREFINT,    TEMP_AVG_TIMES);
      msg.seq      = ++g_sample_cnt;

      /* ==== 队列：值拷贝送给处理任务；队列满则最多等 10ms ==== */
      if (xQueueSend(xQSample, &msg, pdMS_TO_TICKS(10)) != pdPASS)
      {
        g_q_drop++;
      }
    } while (xSemaphoreTake(xSemManual, 0) == pdTRUE);   /* 还能拿到就再采一次 */
  }
}

/**
  * @brief 处理任务：收队列 -> 换算温度 -> 更新统计 -> 报警判断
  * @note  优先级 2；同时用事件组等待 1s 定时器的统计请求
  */
static void TaskProcess(void *argument)
{
  SampleMsg_t msg;
  EventBits_t bits;
  int32_t     vdda_mv;
  int32_t     vsense_mv;
  int32_t     t_x10;
  uint32_t    last_n = 0;
  EventBits_t now;

  (void)argument;

  for (;;)
  {
    /* ==== 事件组：等"清零"或"1s 到点"，任一位命中即返回，命中后自动清除 ==== */
    bits = xEventGroupWaitBits(xEvt,
                               BIT_RESET | BIT_RATE,
                               pdTRUE,          /* 退出时清除命中的位 */
                               pdFALSE,         /* 逻辑或：任意一位即可 */
                               pdMS_TO_TICKS(50));

    if (bits & BIT_RESET)
    {
      xSemaphoreTake(xMutexStat, portMAX_DELAY);
      xStats.n       = 0;
      xStats.sum_x10 = 0;
      xStats.max_x10 = 0;
      xStats.min_x10 = 0;
      xSemaphoreGive(xMutexStat);

      last_n = 0;
      g_rate = 0;
      g_msg  = "stats cleared";
    }

    if (bits & BIT_RATE)
    {
      xSemaphoreTake(xMutexStat, portMAX_DELAY);
      g_rate = xStats.n - last_n;
      last_n = xStats.n;
      xSemaphoreGive(xMutexStat);
    }

    /* ==== 队列：非阻塞地把积压的数据全部处理掉 ==== */
    while (xQueueReceive(xQSample, &msg, 0) == pdTRUE)
    {
      if (msg.raw_vref == 0)
      {
        continue;
      }

      /* 数据处理第 1 步：由 VREFINT 反推实际供电电压 VDDA
       *   VREFINT 出厂约 1.200V，12 位满量程 4095
       *   VDDA(mV) = 1200 * 4095 / raw_vref                       */
      vdda_mv = (1200 * 4095) / (int32_t)msg.raw_vref;

      /* 数据处理第 2 步：温度传感器电压 = raw_temp * VDDA / 4095 */
      vsense_mv = ((int32_t)msg.raw_temp * vdda_mv) / 4095;

      /* 数据处理第 3 步：换算成温度，单位 0.1℃
       *   T = 25 + (V25 - Vsense) / 4.3mV
       *   V25 = 1430mV
       *   T*10 = 250 + (1430 - Vsense) * 10 / 43                */
      t_x10 = 250 + ((1430 - vsense_mv) * 10) / 43;

      /* 更新统计量（互斥量保护） */
      xSemaphoreTake(xMutexStat, portMAX_DELAY);
      if (xStats.n == 0)
      {
        xStats.max_x10 = (int16_t)t_x10;
        xStats.min_x10 = (int16_t)t_x10;
      }
      xStats.n++;
      xStats.sum_x10 += t_x10;
      xStats.last_x10 = (int16_t)t_x10;
      if (t_x10 > xStats.max_x10) { xStats.max_x10 = (int16_t)t_x10; }
      if (t_x10 < xStats.min_x10) { xStats.min_x10 = (int16_t)t_x10; }
      xStats.vdda_mv  = (uint32_t)vdda_mv;
      xSemaphoreGive(xMutexStat);

      /* 报警判断：只有使能了报警才判 */
      now = xEventGroupGetBits(xEvt);
      if (now & BIT_ALARM_EN)
      {
        if (t_x10 >= ALARM_TEMP_X10)
        {
          xEventGroupSetBits(xEvt, BIT_ALARM);
        }
        else
        {
          xEventGroupClearBits(xEvt, BIT_ALARM);
        }
      }
    }
  }
}

/**
  * @brief 按键任务：扫描按键 -> 发信号量 / 置事件位
  * @note  KEY0 -> 计数信号量（攒采集请求）
  *        KEY1 -> 切换暂停位
  *        KEY2 -> 置清零位
  *        WK_UP-> 切换报警使能，并使能时启动 3s 单次定时器
  */
static void TaskKey(void *argument)
{
  uint8_t  key;
  EventBits_t bits;

  (void)argument;

  for (;;)
  {
    key = key_scan(0);

    if (key == KEY0_PRES)
    {
      /* ==== 计数信号量：最多攒 5 个请求 ==== */
      if (xSemaphoreGive(xSemManual) == pdTRUE)
      {
        g_manual_req++;
        g_msg = "KEY0: manual sample";
      }
      else
      {
        g_msg = "KEY0: request full";
      }
    }
    else if (key == KEY1_PRES)
    {
      /* ==== 事件组：切换暂停位 ==== */
      bits = xEventGroupGetBits(xEvt);
      if (bits & BIT_PAUSE)
      {
        xEventGroupClearBits(xEvt, BIT_PAUSE);
        g_msg = "KEY1: resume";
      }
      else
      {
        xEventGroupSetBits(xEvt, BIT_PAUSE);
        g_msg = "KEY1: paused";
      }
    }
    else if (key == KEY2_PRES)
    {
      /* ==== 事件组：请求清零 ==== */
      xEventGroupSetBits(xEvt, BIT_RESET);
    }
    else if (key == WKUP_PRES)
    {
      /* ==== 事件组 + 软件定时器组合：使能报警并启动 3s 单次定时器 ==== */
      bits = xEventGroupGetBits(xEvt);
      if (bits & BIT_ALARM_EN)
      {
        xEventGroupClearBits(xEvt, BIT_ALARM_EN | BIT_ALARM);
        xTimerStop(xTimerAlarmOff, 0);
        g_msg = "WK_UP: alarm off";
      }
      else
      {
        xEventGroupSetBits(xEvt, BIT_ALARM_EN);
        xTimerStart(xTimerAlarmOff, 0);
        g_msg = "WK_UP: alarm on 3s";
      }
    }
    else
    {
      /* 无按键 */
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

/**
  * @brief 显示任务：周期刷新 LCD
  * @note  只有它碰屏幕，其它任务一律不写 LCD —— 避免抢屏
  */
static void TaskDisplay(void *argument)
{
  (void)argument;

  for (;;)
  {
    ui_refresh();
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}
/* USER CODE END Application */

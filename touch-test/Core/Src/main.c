/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : 触摸屏实验 —— 屏幕上画一个"画板", 手指划过留下红点
  ******************************************************************************
  * @attention
  *
  * 本工程由 lcd-test 复制而来, 在其基础上把正点原子"实验27 触摸屏实验"的
  * BSP 驱动(touch.c / ctiic.c / gt9xxx.c / ft5206.c)移植进来。
  *
  * 相对官方例程做的两处改造, 都是为了摆脱对 24C02 EEPROM 的依赖:
  *   1. 官方 delay_us 用的是 SysTick 轮询, 这里换成 DWT 周期计数器 -> bsp_delay.c
  *   2. 官方把电阻屏校准参数存在外部 24C02, 这里改存 STM32 内部 Flash 末页
  *      -> cal_store.c
  *
  * 显示方式: LCD 仪表盘(固定坐标, 只刷新变化的字段), 不用串口。
  *   串口 printf 仅作兜底, 在本实验里没有使用。
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include "lcd.h"
#include "touch.h"
#include "bsp_delay.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* 界面配色(RGB565): 自己定义, 不依赖 lcd.h 里的颜色宏, 免得和别处重名 */
#define UI_BG       0x0000u     /* 背景黑 */
#define UI_HDR      0x001Fu     /* 顶栏深蓝 */
#define UI_WHITE    0xFFFFu
#define UI_GRAY     0x8410u
#define UI_RED      0xF800u
#define UI_GREEN    0x07E0u
#define UI_YELLOW   0xFFE0u
#define UI_CYAN     0x07FFu

#define UI_FONT     16u         /* 本工程只保留 12/16 号字库, 这里用 16 号 */
#define UI_HDR_H    20u         /* 顶栏高度 */
#define UI_CANVAS_Y 62u         /* 画布上边界 */
#define UI_STA_H    24u         /* 底部状态行高度 */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static uint16_t g_w;            /* 屏幕宽 */
static uint16_t g_h;            /* 屏幕高 */
static uint16_t g_cy0;          /* 画布上边 y */
static uint16_t g_cy1;          /* 画布下边 y */

/**
 * @brief  手工把 16 位数按十六进制显示出来
 * @note   本工程的 lcd_show_xnum 只支持十进制(正点原子原版有十六进制分支,
 *         这一版被裁掉了), 而屏幕 ID(比如 0x5510)用十进制看毫无意义,
 *         所以这里自己拆 4 个 nibble 转成字符, 也顺便看清"数值 -> 字符"的关系。
 */
static void ui_show_hex4(uint16_t x, uint16_t y, uint16_t value, uint16_t color)
{
    const char *hexdig = "0123456789ABCDEF";
    uint8_t i;
    char    c;

    for (i = 0; i < 4u; i++)
    {
        c = hexdig[(value >> (12u - (i * 4u))) & 0x0Fu];
        lcd_show_char((uint16_t)(x + (i * (UI_FONT / 2u))), y, c, UI_FONT, 0, color);
    }
}

/**
 * @brief  把画布区域擦成白色
 */
static void ui_clear_canvas(void)
{
    g_back_color = UI_WHITE;
    lcd_fill(2, g_cy0, g_w - 3, g_cy1, UI_WHITE);
}

/**
 * @brief  在画布上画一个红点(触点画出来的就是这个)
 */
static void ui_draw_dot(uint16_t x, uint16_t y)
{
    /* 只画在画布内, 防止点到顶栏/状态行时把标签糊掉 */
    if ((x < g_w) && (y > g_cy0) && (y < g_cy1))
    {
        lcd_fill_circle(x, y, 2, UI_RED);
    }
}

/**
 * @brief  画一次静态元素(顶栏、标题、清屏按钮、信息行、画布边框)
 * @note   这些内容在屏幕上的位置是固定的, 只在上电时画一次;
 *         之后变的只有画布里的点和底部状态行。
 */
static void ui_layout(void)
{
    g_w = lcddev.width;
    g_h = lcddev.height;
    g_cy0 = UI_CANVAS_Y;
    g_cy1 = g_h - UI_STA_H - 2;

    lcd_clear(UI_BG);

    /* --- 顶栏 --- */
    lcd_fill(0, 0, g_w - 1, UI_HDR_H - 1, UI_HDR);
    g_back_color = UI_HDR;
    lcd_show_string(4, 2, 120, UI_FONT, UI_FONT, "TOUCH TEST", UI_WHITE);

    /* --- 右上角 CLEAR 按钮(静态画一次, 命中判断靠坐标) --- */
    lcd_fill(g_w - 46, 2, g_w - 3, 17, UI_RED);
    g_back_color = UI_RED;
    lcd_show_string(g_w - 40, 2, 40, UI_FONT, UI_FONT, "CLR", UI_WHITE);

    /* --- 信息第 1 行: 屏幕 ID 和分辨率 --- */
    g_back_color = UI_BG;
    lcd_show_string(4, 24, 30, UI_FONT, UI_FONT, "ID:", UI_CYAN);
    lcd_show_string(28, 24, 20, UI_FONT, UI_FONT, "0x", UI_WHITE);
    ui_show_hex4(44, 24, lcddev.id, UI_WHITE);
    lcd_show_string(84, 24, 30, UI_FONT, UI_FONT, "SZ:", UI_CYAN);
    lcd_show_num(108, 24, g_w, 3, UI_FONT, UI_WHITE);
    lcd_show_string(132, 24, 10, UI_FONT, UI_FONT, "x", UI_WHITE);
    lcd_show_num(144, 24, g_h, 3, UI_FONT, UI_WHITE);

    /* --- 信息第 2 行: 触摸屏类型 --- */
    lcd_show_string(4, 44, 30, UI_FONT, UI_FONT, "TP:", UI_CYAN);
    if (tp_dev.touchtype & 0x80)        /* bit7 = 1 表示电容屏 */
    {
        lcd_show_string(28, 44, 96, UI_FONT, UI_FONT, "CAPACITIVE", UI_GREEN);
    }
    else
    {
        lcd_show_string(28, 44, 96, UI_FONT, UI_FONT, "RESISTIVE", UI_YELLOW);
    }

    /* --- 画布边框 + 清屏 --- */
    lcd_draw_rectangle(1, g_cy0 - 2, g_w - 2, g_cy1 + 2, UI_GRAY);
    ui_clear_canvas();
}

/**
 * @brief  刷新底部状态行(坐标 / 触点个数 / 按下状态)
 * @note   每个字段宽度固定, 所以新值一定盖住旧值, 不会残留脏点
 */
static void ui_status(uint16_t x, uint16_t y, uint8_t down, uint8_t pts)
{
    uint16_t sy = g_h - UI_STA_H + 4;

    g_back_color = UI_BG;

    lcd_show_string(4, sy, 20, UI_FONT, UI_FONT, "X:", UI_CYAN);
    lcd_show_num(24, sy, x, 4, UI_FONT, UI_WHITE);

    lcd_show_string(64, sy, 20, UI_FONT, UI_FONT, "Y:", UI_CYAN);
    lcd_show_num(84, sy, y, 4, UI_FONT, UI_WHITE);

    lcd_show_string(120, sy, 20, UI_FONT, UI_FONT, "P:", UI_CYAN);
    lcd_show_num(136, sy, pts, 1, UI_FONT, UI_WHITE);

    lcd_show_string(158, sy, 70, UI_FONT, UI_FONT,
                    (down != 0) ? (char *)"DOWN" : (char *)"UP  ",
                    (down != 0) ? UI_GREEN : UI_GRAY);
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */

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
  /* USER CODE BEGIN 2 */
  lcd_init();                                             /* 1. 先把屏点亮 */
  delay_init((uint16_t)(SystemCoreClock / 1000000u));     /* 2. 微秒延时(触摸时序要用) */

  tp_dev.init();      /* 3. 触摸屏初始化: 自动识别电容/电阻;
                       *    电阻屏若 Flash 里没有校准值, 这里会先要求点 4 个十字 */
  ui_layout();        /* 4. 画静态界面(必须在触摸初始化之后, 因为它可能清屏) */
  ui_status(0, 0, 0, 0);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* 本循环体里所有变量都声明在块首(C89 要求"声明在语句前") */
    uint8_t  i;
    uint8_t  down;
    uint8_t  pts = 0;
    uint8_t  maxp;

    tp_dev.scan(0);                                 /* 扫描一次触摸状态 */
    down = ((tp_dev.sta & TP_PRES_DOWN) != 0) ? 1 : 0;

    if (down != 0)
    {
      if ((tp_dev.x[0] > (g_w - 50)) && (tp_dev.y[0] < UI_HDR_H))
      {
        ui_clear_canvas();                          /* 点到右上角 CLR: 清画布 */
      }
      else
      {
        /* 电阻屏只有 1 个点; 电容屏最多 5 个点, sta 的 bit i 对应第 i 个触点 */
        maxp = ((tp_dev.touchtype & 0x80) != 0) ? 5 : 1;

        for (i = 0; i < maxp; i++)
        {
          if (((i == 0) && (down != 0)) || ((tp_dev.sta & (1u << i)) != 0))
          {
            ui_draw_dot(tp_dev.x[i], tp_dev.y[i]);
            pts++;
          }
        }
      }
    }

    ui_status(tp_dev.x[0], tp_dev.y[0], down, pts);
    delay_ms(10);                                   /* 100Hz 扫描, 足够跟手 */
    /* USER CODE END 3 */
  }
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
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/

/**
  ******************************************************************************
  * @file    main.c
  * @brief   LCD 颜色轮换检测 —— 单独的一份"验收程序"
  *
  *  用途：不依赖 FatFs / FreeRTOS / SDIO，只要求工程里已经有 LCD 驱动，
  *        用来快速确认三件事：
  *          1) FSMC 时序对不对（对的话纯色是干净的一片，不会花屏/错位）
  *          2) R/G/B 三原色通道有没有接反（红显示成蓝就是这里能看出来）
  *          3) 有没有坏点、坏线、边缘错位
  *
  *  依赖：只依赖 lcd.h 里这几个函数
  *          lcd_init()  lcd_clear()  lcd_fill()  lcd_show_string()  lcd_draw_point()
  *        以及全局变量 lcddev（含 width / height / id）
  *        换到别的工程时，如果驱动函数名不一样，只改这几个调用即可。
  *
  *  流程（循环执行，一直转）：
  *        A. 全屏纯色轮换 8 色 × 0.9 秒
  *        B. 8 色竖条纹
  *        C. 16 级灰阶
  *        D. R/G 双通道渐变
  *        E. 边框 + 网格 + 十字线
  *        F. 面板信息（ID / 分辨率 / 方向）
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "lcd.h"

/* Private define ------------------------------------------------------------*/
#define T_HOLD      900u        /* 每个纯色停留时间(ms) */
#define T_QUICK     600u        /* 其它画面停留时间(ms) */

/* Private variables ---------------------------------------------------------*/
/* 8 个标准测试色：红 绿 蓝 白 黑 黄 青 品红 */
static const uint16_t g_colors[8] = {RED, GREEN, BLUE, WHITE, BLACK, YELLOW, 0x07FF, 0xF81F};

/* 每个颜色配对的文字色，保证在底色上看得见 */
static const uint16_t g_texts[8]  = {WHITE, BLACK, WHITE, BLACK, WHITE, BLACK, BLACK, WHITE};

static const char *g_names[8] =
{
    "RED", "GREEN", "BLUE", "WHITE", "BLACK", "YELLOW", "CYAN", "MAGENTA"
};

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

static uint16_t str_len(const char *s)
{
  uint16_t n = 0;
  while (s[n]) n++;
  return n;
}

/**
 * @brief  在指定 y 行居中显示字符串（16 号字，每个字符 8 像素宽）
 */
static void text_center(uint16_t y, const char *s, uint16_t color)
{
  uint16_t w = str_len(s) * 8;
  uint16_t x = (lcddev.width > w) ? (uint16_t)((lcddev.width - w) / 2) : 0;
  lcd_show_string(x, y, w, 16, 16, (char *)s, color);
}

/**
 * @brief  16 位数转 "0xABCD" 形式的字符串（这个驱动没有 printf 可用的格式化）
 */
static void hex4(uint16_t v, char *out)
{
  static const char h[] = "0123456789ABCDEF";
  out[0] = '0';
  out[1] = 'x';
  out[2] = h[(v >> 12) & 0x0F];
  out[3] = h[(v >>  8) & 0x0F];
  out[4] = h[(v >>  4) & 0x0F];
  out[5] = h[v & 0x0F];
  out[6] = 0;
}

/**
 * @brief  阶段 A：全屏纯色轮换
 *         这是最基本的验证——纯色不纯（有条纹/噪点）就是 FSMC 时序或数据线问题
 */
static void phase_solid(void)
{
  uint8_t i;
  for (i = 0; i < 8; i++)
  {
    lcd_clear(g_colors[i]);
    text_center(lcddev.height / 2 - 8, g_names[i], g_texts[i]);
    HAL_Delay(T_HOLD);
  }
}

/**
 * @brief  阶段 B：8 色竖条纹
 *         看条纹边界是否笔直、有没有偏色，能发现个别数据线接触不良
 */
static void phase_bars(void)
{
  uint8_t i;
  uint16_t w = lcddev.width / 8;
  for (i = 0; i < 8; i++)
  {
    lcd_fill(i * w, 0, (i + 1) * w - 1, lcddev.height - 1, g_colors[i]);
  }
  HAL_Delay(T_HOLD);
}

/**
 * @brief  阶段 C：16 级灰阶
 *         灰阶跳变不均匀 = 数据线某一位有问题（比如 D4 断了会出现规律性跳变）
 */
static void phase_gray(void)
{
  uint8_t i;
  uint16_t h = lcddev.height / 16;
  for (i = 0; i < 16; i++)
  {
    /* 用 5/6/5 位拼出等亮度的灰：R=G=B 取同一档 */
    uint16_t c = (uint16_t)(((i * 31 / 15) << 11) | ((i * 63 / 15) << 5) | (i * 31 / 15));
    lcd_fill(0, i * h, lcddev.width - 1, (i + 1) * h - 1, c);
  }
  HAL_Delay(T_QUICK);
}

/**
 * @brief  阶段 D：横向渐变（红 -> 蓝），纵向叠一点绿
 *         渐变出现"台阶"是正常的（RGB565 只有 32/64 级），出现竖条才是问题
 */
static void phase_gradient(void)
{
  uint16_t x, y;

  for (x = 0; x < lcddev.width; x++)
  {
    uint16_t r = (uint16_t)((uint32_t)x * 31 / (lcddev.width - 1));
    uint16_t b = 31 - r;
    for (y = 0; y < lcddev.height; y += 16)
    {
      /* 每 16 行一段绿色，方便同时看纵向通道 */
      uint16_t g = (uint16_t)((uint32_t)y * 63 / (lcddev.height - 1));
      uint16_t c = (uint16_t)((r << 11) | (g << 5) | b);
      uint16_t y1 = (y + 15 < lcddev.height) ? (uint16_t)(y + 15) : (uint16_t)(lcddev.height - 1);
      lcd_fill(x, y, x, y1, c);
    }
  }
  HAL_Delay(T_QUICK);
}

/**
 * @brief  阶段 E：边框 + 网格 + 十字线
 *         用来检查坐标映射：四边各留 2 像素黑边，网格每 32 像素一条，
 *         如果网格间距在边缘变大/变小，说明分辨率或窗口设置不对
 */
static void phase_grid(void)
{
  uint16_t x, y;

  lcd_clear(BLACK);

  /* 外框 */
  lcd_fill(0, 0, lcddev.width - 1, 1, WHITE);
  lcd_fill(0, lcddev.height - 2, lcddev.width - 1, lcddev.height - 1, WHITE);
  lcd_fill(0, 0, 1, lcddev.height - 1, WHITE);
  lcd_fill(lcddev.width - 2, 0, lcddev.width - 1, lcddev.height - 1, WHITE);

  /* 网格 */
  for (x = 32; x < lcddev.width; x += 32)
  {
    lcd_fill(x, 2, x, lcddev.height - 3, GRAY);
  }
  for (y = 32; y < lcddev.height; y += 32)
  {
    lcd_fill(2, y, lcddev.width - 3, y, GRAY);
  }

  /* 十字线（正中心） */
  lcd_fill(lcddev.width / 2 - 1, 0, lcddev.width / 2 + 1, lcddev.height - 1, RED);
  lcd_fill(0, lcddev.height / 2 - 1, lcddev.width - 1, lcddev.height / 2 + 1, RED);

  text_center(2, "GRID TEST", YELLOW);
  HAL_Delay(T_QUICK);
}

/**
 * @brief  阶段 F：面板信息
 *         把驱动读到的 ID 和分辨率显示出来，方便判断 lcd_init() 识别到哪块屏
 */
static void phase_info(void)
{
  char id_str[8];

  lcd_clear(BLACK);
  text_center(8,  "LCD COLOR TEST", BLUE);
  text_center(32, "PANEL INFO", WHITE);

  text_center(64, "ID:", GRAY);
  hex4(lcddev.id, id_str);
  text_center(80, id_str, GREEN);

  /* 分辨率用 "W240 H320" 的形式拼出来显示 */
  {
    static char wh[20];
    uint8_t n = 0;
    char tmp[6];

    wh[n++] = 'W';
    wh[n++] = (char)('0' + (lcddev.width / 100) % 10);
    wh[n++] = (char)('0' + (lcddev.width / 10) % 10);
    wh[n++] = (char)('0' + lcddev.width % 10);
    wh[n++] = ' ';
    wh[n++] = 'H';
    wh[n++] = (char)('0' + (lcddev.height / 100) % 10);
    wh[n++] = (char)('0' + (lcddev.height / 10) % 10);
    wh[n++] = (char)('0' + lcddev.height % 10);
    wh[n] = 0;
    (void)tmp;
    text_center(112, wh, YELLOW);
  }

  text_center(144, "DIR: 0=VERT 1=HORZ", GRAY);
  text_center(160, (lcddev.dir == 0) ? "DIR = 0 (PORTRAIT)" : "DIR = 1 (LANDSCAPE)", WHITE);

  text_center(208, "PASS: no dead pixel?", GREEN);
  text_center(240, "LOOP AGAIN ...", GRAY);
  HAL_Delay(1800);
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  HAL_Init();
  SystemClock_Config();

  /* LCD 初始化：内部会配 FSMC、读面板 ID、执行面板厂家的初始化序列 */
  lcd_init();
  lcd_clear(BLACK);

  /* 先闪 2 次白色，确认背光和复位都正常 */
  {
    uint8_t i;
    for (i = 0; i < 2; i++)
    {
      lcd_clear(WHITE);
      HAL_Delay(120);
      lcd_clear(BLACK);
      HAL_Delay(120);
    }
  }

  while (1)
  {
    phase_solid();      /* A 纯色 */
    phase_bars();       /* B 条纹 */
    phase_gray();       /* C 灰阶 */
    phase_gradient();   /* D 渐变 */
    phase_grid();       /* E 网格 */
    phase_info();       /* F 信息 */
  }
}

/**
  * @brief System Clock Configuration  (72MHz)
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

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

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                              | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

#ifdef  USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
}
#endif /* USE_FULL_ASSERT */

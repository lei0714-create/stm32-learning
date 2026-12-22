/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c
  * @brief   FatFs + 板载 SPI FLASH（W25Q256）实验
  *
  *  与之前的 FatFs + SDIO 实验相比，只换了"磁盘"这一层：
  *    SDIO + sd_diskio.c  ->  SPI2 + norflash.c + flash_diskio.c
  *  FatFs 本身（ff.c）一行没改 —— 这正是 FatFs 的设计：磁盘驱动是可插拔的。
  *
  *  屏幕按顺序跑 6 组 API，每组的返回值都显示出来，方便对照 ff.h 的 FRESULT 枚举：
  *    1. f_mount      挂载文件系统（没有文件系统时用 f_mkfs 格式化一次）
  *    2. 磁盘信息      不是 FatFs API，是 flash_diskio 报给我们的
  *    3. f_open/f_write/f_close   创建并写入
  *    4. f_open/f_read/f_close    读回并逐字节比对
  *    5. f_getfree    查剩余空间
  *    6. f_opendir/f_readdir      遍历根目录
  *
  *  注意：整个工程必须塞进 32KB（Keil Lite 版链接上限），所以全程不用 printf、
  *        不用浮点、只用短文件名（_USE_LFN 0）。
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "gpio.h"
#include "usart.h"
#include "fatfs.h"
#include "flash_diskio.h"
#include "norflash.h"
#include "lcd.h"
#include "ff.h"

/* Private define ------------------------------------------------------------*/
#define UI_X        2        /* 文字起始 x 坐标 */
#define UI_W        236      /* 一行文字的最大宽度(像素) */
#define UI_Y0       0        /* 第一行 y 坐标 */
#define UI_DY       18       /* 行高 */
#define UI_LINES    17       /* 320 像素高 / 18 ≈ 17 行 */

/* Private variables ---------------------------------------------------------*/
static FATFS  g_fs;                 /* 文件系统对象（约 600 字节，放全局区） */
static FIL    g_file;               /* 文件对象（约 570 字节） */
static uint8_t g_buf[512];          /* 读缓冲区：一个扇区 */
static uint8_t g_wr[] = "Hello, STM32 FatFs on SPI FLASH!";  /* 33 字节 */

static uint8_t g_row;               /* 当前正在画的行号 */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);

/* USER CODE BEGIN 0 */

/* ---------- 极简字符串拼接（不用 sprintf，省栈也不用浮点库） ---------- */
static char *cat_str(char *dst, const char *src)
{
  while (*src) *dst++ = *src++;
  *dst = '\0';
  return dst;
}

static char *cat_u32(char *dst, uint32_t v)
{
  char tmp[11];
  uint8_t n = 0;
  if (v == 0) { *dst++ = '0'; *dst = '\0'; return dst; }
  while (v > 0) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
  while (n > 0) *dst++ = tmp[--n];
  *dst = '\0';
  return dst;
}

/* ---------- 画一行，行号自动 +1 ---------- */
static void ui_line(const char *s, uint16_t color)
{
  lcd_show_string(UI_X, UI_Y0 + g_row * UI_DY, UI_W, UI_DY, 16, (char *)s, color);
  if (g_row < UI_LINES - 1) g_row++;
}

static void ui_line_num(const char *label, uint32_t value, uint16_t color)
{
  char line[40];
  cat_u32(cat_str(line, label), value);   /* 注意：cat_xxx 返回的是"末尾指针"，不能直接传给 ui_line */
  ui_line(line, color);
}

/* 把一段数据变成可显示的一行（不可打印字符显示成点） */
static void ui_show_data(const char *tag, const uint8_t *data, uint32_t len)
{
  char line[44];
  char *p = cat_str(line, tag);
  uint32_t i;
  for (i = 0; i < len && i < 22; i++)
  {
    uint8_t c = data[i];
    if (c < 0x20 || c > 0x7E) c = '.';
    *p++ = (char)c;
  }
  *p = '\0';
  ui_line(line, BLACK);
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  */
int main(void)
{
  FRESULT res;
  uint32_t num;
  DWORD  free_clust;
  FATFS *fs_ptr;
  uint32_t mb;
  uint32_t i;
  uint8_t  same;
  uint8_t  st;
  char line[44];

  HAL_Init();
  SystemClock_Config();

  lcd_init();
  lcd_clear(WHITE);

  MX_GPIO_Init();

  ui_line("FatFs + SPI FLASH W25Q256", BLUE);
  ui_line("LCD out, no USART", GRAY);
  ui_line("", BLACK);

  /* ======================================================================
   * 0. 注册磁盘驱动
   *    MX_FATFS_Init() 只做一件事：FATFS_LinkDriver(&FLASH_Driver, FLASHPath)
   *    把 flash_diskio.c 里那张函数指针表注册成 "0:" 盘，
   *    真正初始化 SPI/FLASH 要等 f_mount -> disk_initialize 才发生
   * ==================================================================== */
  MX_FATFS_Init();
  ui_line_num("0 link ret = ", (uint32_t)retFLASH, BLACK);

  /* ======================================================================
   * 1. f_mount：挂载文件系统
   *    参数3 = 1 表示立即挂载（内部读 BPB 引导扇区、解析 FAT 表）
   *    FR_NO_FILESYSTEM = 13 表示这片 FLASH 还没有 FAT 文件系统
   * ==================================================================== */
  st = FLASH_initialize(0);            /* 手动把磁盘驱动初始化一次，便于看返回值 */
  ui_line_num("  disk st = ", (uint32_t)st, BLACK);

  mb = (uint32_t)(((uint64_t)FLASH_SECTOR_COUNT * FLASH_SECTOR_SIZE) / 1024 / 1024);
  {
    char *p = cat_str(line, "2 id 0x");
    const char *h = "0123456789ABCDEF";
    *p++ = h[(g_norflash_type >> 12) & 0x0F];
    *p++ = h[(g_norflash_type >> 8) & 0x0F];
    *p++ = h[(g_norflash_type >> 4) & 0x0F];
    *p++ = h[g_norflash_type & 0x0F];
    *p = '\0';
    p = cat_str(p, " disk ");
    p = cat_u32(p, mb);
    cat_str(p, "MB");
    ui_line(line, BLACK);
  }

  res = f_mount(&g_fs, "0:", 1);
  ui_line_num("1 mount res = ", (uint32_t)res, (res == FR_OK) ? BLUE : RED);

  /* 挂载失败就尝试格式化一次，把结果也显示出来（方便定位到底是哪一步错） */
  if (res != FR_OK)
  {
    res = f_mkfs("0:", 0, 0);
    ui_line_num("  mkfs res = ", (uint32_t)res, BLACK);

    f_mount(NULL, "0:", 1);
    res = f_mount(&g_fs, "0:", 1);
    ui_line_num("  remount res = ", (uint32_t)res, BLACK);
  }

  if (res != FR_OK)
  {
    ui_line("mount failed, stop", RED);
    while (1) { }
  }

  /* ======================================================================
   * 2. 磁盘信息（不是 FatFs API，是 flash_diskio 报给我们的）
   *    W25Q256 = 0xEF18；ID 读到 0x0000/0xFFFF 说明 SPI 没通
   * ==================================================================== */
  /* ======================================================================
   * 3. f_open + f_write + f_close：建文件并写入
   *    FA_CREATE_ALWAYS 覆盖创建，FA_WRITE 打开写
   *    f_close 必须调，否则缓存不落盘
   * ==================================================================== */
  res = f_open(&g_file, "0:text.txt", FA_CREATE_ALWAYS | FA_WRITE);
  num = 0;
  if (res == FR_OK)
  {
    res = f_write(&g_file, g_wr, sizeof(g_wr) - 1, &num);
    f_close(&g_file);
  }
  {
    char *p = cat_str(line, "3 write ");
    p = cat_u32(p, num);
    p = cat_str(p, " res ");
    cat_u32(p, (uint32_t)res);
    ui_line(line, (res == FR_OK) ? BLACK : RED);
  }

  /* ======================================================================
   * 4. f_open + f_read + f_close：读回来并逐字节比对
   * ==================================================================== */
  res = f_open(&g_file, "0:text.txt", FA_READ | FA_OPEN_EXISTING);
  num = 0;
  same = 0;
  if (res == FR_OK)
  {
    res = f_read(&g_file, g_buf, sizeof(g_buf) - 1, &num);
    g_buf[num] = 0;
    f_close(&g_file);
    ui_show_data("  [", g_buf, num);

    same = (num == (sizeof(g_wr) - 1)) ? 1 : 0;
    for (i = 0; i < num && i < sizeof(g_wr) - 1; i++)
    {
      if (g_buf[i] != g_wr[i]) { same = 0; break; }
    }
  }
  {
    char *p = cat_str(line, "4 read ");
    p = cat_u32(p, num);
    p = cat_str(p, " res ");
    p = cat_u32(p, (uint32_t)res);
    cat_str(p, same ? " OK" : " FAIL");
    ui_line(line, same ? BLUE : RED);
  }

  /* ======================================================================
   * 5. f_getfree：剩余空间
   *    返回空闲簇数，乘每簇扇区数(csize)再乘 512 字节 -> MB
   * ==================================================================== */
  res = f_getfree("0:", &free_clust, &fs_ptr);
  mb = 0;
  if (res == FR_OK)
  {
    mb = (uint32_t)(((uint64_t)free_clust * fs_ptr->csize) / 2048);
  }
  {
    char *p = cat_str(line, "5 free ");
    p = cat_u32(p, mb);
    p = cat_str(p, "MB res ");
    cat_u32(p, (uint32_t)res);
    ui_line(line, (res == FR_OK) ? BLACK : RED);
  }

  /* ======================================================================
   * 6. f_opendir + f_readdir：遍历根目录（应该有 TEXT.TXT）
   * ==================================================================== */
  ui_line("6 root dir:", BLACK);
  {
    DIR dir;
    FILINFO fno;
    uint8_t shown = 0;

    res = f_opendir(&dir, "0:");
    if (res == FR_OK)
    {
      while (shown < 2)
      {
        res = f_readdir(&dir, &fno);
        if (res != FR_OK || fno.fname[0] == 0) break;
        ui_show_data("  ", (const uint8_t *)fno.fname, 22);
        shown++;
      }
      f_closedir(&dir);
    }
    if (shown == 0) ui_line("  (empty)", GRAY);
  }

  ui_line("*** ALL DONE ***", BLUE);

  f_mount(NULL, "0:", 1);   /* 卸载，把缓存刷回 FLASH */

  while (1)
  {
  }
}

/**
  * @brief System Clock Configuration  (72MHz)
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

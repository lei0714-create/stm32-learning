/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c
  * @brief   FatFs + SDIO 实验：一块 LCD 仪表盘上跑完 6 组 API
  *
  *  本工程来自老师例程 Demo-FATFS+SDIO.OK，做了三处关键改动：
  *    1) 把 printf/串口输出全部换成 LCD 显示（本机偏好，也省掉 stdio 的体积）
  *    2) ffconf.h 关掉中文代码页与长文件名（_CODE_PAGE=437, _USE_LFN=0），
  *       否则 cc936.c 的中文码表一张就十几万字节，32KB 的 Lite 版链接器根本装不下
  *    3) 简化成"上电自动跑一遍"，每步结果直接写在屏幕上，方便对照学习
  *
  *  屏上 6 组操作对应 6 组 API：
  *    1. f_mount / f_mount(NULL)      挂载、卸载文件系统
  *    2. HAL_SD_GetCardInfo           读 SD 卡本身的信息（卡类型、容量）
  *    3. f_open(FA_CREATE_ALWAYS) + f_write + f_close    创建并写入
  *    4. f_open(FA_READ) + f_read + f_close              打开并读取
  *    5. f_getfree                    查剩余空间
  *    6. f_opendir + f_readdir        遍历根目录
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "gpio.h"
#include "sdio.h"
#include "fatfs.h"
#include "lcd.h"
#include "ff.h"

/* Private define ------------------------------------------------------------*/
#define UI_X        2        /* 文字起始 x 坐标 */
#define UI_W        236      /* 一行文字的最大宽度(像素) */
#define UI_Y0       0        /* 第一行 y 坐标 */
#define UI_DY       16       /* 行高 = 字体高度 */
#define UI_LINES    20       /* 240x320 屏，16 号字可以排 20 行 */

/* Private variables ---------------------------------------------------------*/
static FATFS  g_fs;                 /* 文件系统对象，598 字节，必须放全局区 */
static FIL    g_file;               /* 文件对象，570 字节 */
static uint8_t g_buf[512];          /* 读写缓冲区 */
static uint8_t g_wr[] = "Hello, STM32 FatFs demo!";   /* 要写进文件的内容(26字节) */

/* 当前正在使用的行号，每画一行 +1，出错时可以停在原地 */
static uint8_t g_row;

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/**
 * @brief  在字符串尾部追加一段文字，返回新的结尾指针
 *         自己写而不是用 sprintf：RTOS/裸机里都省栈，也不会把浮点库拖进来
 */
static char *cat_str(char *dst, const char *src)
{
  while (*src) *dst++ = *src++;
  *dst = '\0';
  return dst;
}

/**
 * @brief  在字符串尾部追加一个十进制无符号数
 */
static char *cat_u32(char *dst, uint32_t v)
{
  char tmp[11];
  uint8_t n = 0;
  if (v == 0)
  {
    *dst++ = '0';
    *dst = '\0';
    return dst;
  }
  while (v > 0) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
  while (n > 0) *dst++ = tmp[--n];
  *dst = '\0';
  return dst;
}

/**
 * @brief  在某一行显示字符串，然后行号自动 +1
 */
static void ui_line(const char *s, uint16_t color)
{
  lcd_show_string(UI_X, UI_Y0 + g_row * UI_DY, UI_W, UI_DY, 16, (char *)s, color);
  if (g_row < UI_LINES - 1) g_row++;
}

/**
 * @brief  显示 "标签 + 数字"，如 "   => res = 0"
 */
static void ui_line_num(const char *label, uint32_t value, uint16_t color)
{
  char line[40];
  char *p = cat_str(line, label);
  cat_u32(p, value);
  ui_line(line, color);
}

/**
 * @brief  显示 FRESULT 的数值 + 简单含义
 *         FatFs 的返回值是这样定义的：0=FR_OK，非 0 见 ff.h 里的枚举
 */
static void ui_result(const char *label, FRESULT res)
{
  char line[44];
  char *p = cat_str(line, label);
  cat_u32(p, (uint32_t)res);
  if (res == FR_OK)
  {
    ui_line(line, BLUE);
  }
  else
  {
    p = cat_str(p, "  <== ERROR");
    ui_line(line, RED);
    ui_line("   (见 ff.h 里 FRESULT 枚举)", RED);
  }
}

/**
 * @brief  把一段可能含不可打印字符的数据变成可显示的一行
 */
static void ui_show_data(const char *tag, const uint8_t *data, uint32_t len)
{
  char line[44];
  char *p = cat_str(line, tag);
  uint32_t i;
  for (i = 0; i < len && i < 24; i++)
  {
    uint8_t c = data[i];
    if (c < 0x20 || c > 0x7E) c = '.';    /* 回车换行等一律显示成点 */
    *p++ = (char)c;
  }
  *p = '\0';
  ui_line(line, BLACK);
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  FRESULT res;
  uint32_t num;                        /* f_read/f_write 实际搬运的字节数 */
  HAL_SD_CardInfoTypeDef card;
  DWORD  free_clust;                   /* 剩余簇数 */
  FATFS *fs_ptr;
  uint32_t mb;

  HAL_Init();
  SystemClock_Config();

  /* 屏幕先亮起来，后面所有结果都往这块屏上写 */
  lcd_init();
  lcd_clear(WHITE);
  lcd_show_string(2, 300, 236, 16, 16, (char *)"RST: rerun the test", GRAY);

  MX_GPIO_Init();

  ui_line("FatFs + SDIO  (STM32F103)", BLUE);
  ui_line("LCD output, no USART", GRAY);
  ui_line("", BLACK);

  /* ======================================================================
   * 0. 初始化 SDIO 与 FatFs 的"底层"部分
   *    MX_SDIO_SD_Init()  : 配 SDIO 外设，HAL_SD_Init 会发 CMD0/CMD8/ACMD41..
   *                         最后切到 4 位总线
   *    MX_FATFS_Init()    : FatFs 的驱动注册（diskio -> sd_diskio -> bsp_driver_sd）
   *    这两步只和硬件打交道，还不认识"文件"，文件系统要等 f_mount 才解析
   * ==================================================================== */
  MX_SDIO_SD_Init();
  MX_FATFS_Init();

  /* ======================================================================
   * 1. f_mount：把 SD 卡上的文件系统"挂"到驱动器号 "0:" 上
   *    参数1 文件系统对象指针  参数2 驱动器路径  参数3 1=立即挂载(0=延迟到首次访问)
   *    内部会读引导扇区、解析 FAT 表，把 BPB 里的参数填进 g_fs
   *    返回值 FR_OK=0 成功；FR_NO_FILESYSTEM=13 表示卡上没有 FAT 文件系统
   * ==================================================================== */
  ui_line("1 f_mount(\"0:\",1)", BLUE);
  res = f_mount(&g_fs, "0:", 1);
#if FF_USE_MKFS
  if (res == FR_NO_FILESYSTEM)
  {
    ui_line("   no FS, f_mkfs ...", RED);
    res = f_mkfs("0:", 0, 0);          /* 旧接口：驱动器、分区规则(0=FDISK)、簇大小(0=自动) */
    f_mount(NULL, "0:", 1);            /* 格式化后必须卸载再重新挂载 */
    res = f_mount(&g_fs, "0:", 1);
  }
#endif
  ui_result("   res = ", res);
  if (res != FR_OK)
  {
    ui_line("   check: SD card inserted?", RED);
    while (1) { }                       /* 挂在屏幕上，方便看错误码 */
  }
  ui_line_num("   fs_type = ", (uint32_t)g_fs.fs_type, BLACK);

  /* ======================================================================
   * 2. 读 SD 卡本身的信息（这一步跟 FatFs 无关，是 SDIO 驱动给的）
   *    CardType: 0=SDSC(标准容量,<=2G) 1=SDHC/SDXC(高容量) 3=SECURED
   *    容量 = BlockSize * BlockNbr
   * ==================================================================== */
  ui_line("2 SD card info", BLUE);
  if (HAL_SD_GetCardState(&hsd) == HAL_SD_CARD_TRANSFER)
  {
    HAL_SD_GetCardInfo(&hsd, &card);
    ui_line_num("   CardType = ", (uint32_t)card.CardType, BLACK);
    mb = (uint32_t)(((uint64_t)card.BlockSize * card.BlockNbr) / 1024 / 1024);
    ui_line_num("   capacity MB = ", mb, BLACK);
  }
  else
  {
    ui_line("   card not in TRANSFER", RED);
  }

  /* ======================================================================
   * 3. f_open + f_write + f_close：创建/覆盖一个文件并写数据
   *    FA_CREATE_ALWAYS : 文件存在就清空重建
   *    FA_WRITE         : 以写方式打开
   *    f_write 的第4个参数返回"实际写入字节数"，可能小于请求值
   *    f_close 必须调用，否则数据还在缓存里没落盘
   * ==================================================================== */
  ui_line("3 f_open CREATE+WRITE", BLUE);
  res = f_open(&g_file, "0:text.txt", FA_CREATE_ALWAYS | FA_WRITE);
  if (res == FR_OK)
  {
    res = f_write(&g_file, g_wr, sizeof(g_wr) - 1, &num);
    f_close(&g_file);
    ui_line_num("   wrote bytes = ", num, BLACK);
  }
  ui_result("   res = ", res);

  /* ======================================================================
   * 4. f_open + f_read + f_close：把刚才写的读回来
   *    FA_READ | FA_OPEN_EXISTING : 只读打开已存在的文件
   * ==================================================================== */
  ui_line("4 f_read", BLUE);
  res = f_open(&g_file, "0:text.txt", FA_READ | FA_OPEN_EXISTING);
  if (res == FR_OK)
  {
    res = f_read(&g_file, g_buf, sizeof(g_buf) - 1, &num);
    g_buf[(num < sizeof(g_buf)) ? num : sizeof(g_buf) - 1] = 0;
    f_close(&g_file);
    ui_show_data("   [", g_buf, num);
    ui_line_num("   read bytes = ", num, BLACK);
  }
  ui_result("   res = ", res);

  /* ======================================================================
   * 5. f_getfree：查剩余空间
   *    返回"空闲簇数"，真正的容量还要乘上每簇扇区数(csize)，
   *    1 个扇区 = 512 字节，所以 MB = clst * csize / 2048
   * ==================================================================== */
  ui_line("5 f_getfree", BLUE);
  res = f_getfree("0:", &free_clust, &fs_ptr);
  if (res == FR_OK)
  {
    mb = (uint32_t)(((uint64_t)free_clust * fs_ptr->csize) / 2048);
    ui_line_num("   free MB = ", mb, BLACK);
  }
  ui_result("   res = ", res);

  /* ======================================================================
   * 6. f_opendir + f_readdir：遍历根目录
   *    f_readdir 每调一次取一个目录项，直到 fname[0]==0 表示结束
   * ==================================================================== */
  ui_line("6 opendir + readdir", BLUE);
  {
    DIR dir;
    FILINFO fno;
    uint8_t shown = 0;

    res = f_opendir(&dir, "0:");
    if (res == FR_OK)
    {
      while (shown < 3)
      {
        res = f_readdir(&dir, &fno);
        if (res != FR_OK || fno.fname[0] == 0) break;
        ui_show_data("   ", (const uint8_t *)fno.fname, 28);
        shown++;
      }
      f_closedir(&dir);
    }
    if (shown == 0) ui_line("   (empty dir)", GRAY);
  }

  ui_line("", BLACK);
  ui_line("*** ALL DONE ***", BLUE);

  /* 取消挂载：让 FatFs 把缓存起来的数据刷回卡里 */
  f_mount(NULL, "0:", 1);

  while (1)
  {
  }
}

/**
  * @brief System Clock Configuration  (72MHz, 与其它实验一致)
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

/* USER CODE BEGIN 4 */
/**
  * @brief  SDIO 出错时被 HAL 回调：屏幕还在，就写一行错误码
  *         （HAL 的 ErrorCode 每一位代表一类错误，见 stm32f1xx_hal_sd.h）
  */
void HAL_SD_ErrorCallback(SD_HandleTypeDef *hsd_handle)
{
  char line[40];
  char *p = cat_str(line, "SDIO ERROR code = ");
  cat_u32(p, hsd_handle->ErrorCode);
  lcd_show_string(2, 300, 236, 16, 16, (char *)"SDIO ERROR!", RED);
  lcd_show_string(2, 300, 236, 16, 16, line, RED);
}
/* USER CODE END 4 */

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

# STM32F103 学习实验集

一块正点原子战舰 STM32F103ZET6 开发板、CubeMX + HAL + Keil MDK 上做完的一批嵌入式小实验。每个目录是一个独立、可单独编译烧录的 Keil 工程（都保留了各自的一份 Drivers 拷贝），方便拿来对比或单独运行；最终的综合能力整合在单独的示波器项目仓库里。

## 环境

- 开发板：正点原子战舰 STM32F103ZET6（8 MHz HSE × 9 → 72 MHz），板载 4.3 寸 800×480 TFT（FSMC 8080 并口）、按键、LED、SPI Flash（NM25Q128）、SD 卡座
- STM32CubeMX 6.3.0 + STM32F1xx HAL V1.8.7
- Keil MDK 5.36（Arm Compiler 5 与 Arm Compiler 6 混合，各工程配置不同）；`touch-test` 与几个 LCD 工程用 AC6，其余用 AC5
- 无外扩模块；SD 卡相关实验需要一张 FAT32 的 microSD 卡

各工程编译方式：用 Keil 打开 `MDK-ARM/<工程名>.uvprojx`，目标名与目录名相同，Rebuild 后按 F8 下载（ST-Link V2，SWD）。仓库不包含 `.uvoptx`，第一次打开在 `Options for Target → Debug` 里选一次 ST-Link Debugger 即可。

## 实验一览

| 目录 | 内容 | 涉及外设 / 知识点 | 显示 |
|---|---|---|---|
| `led-test-baremetal` | GPIO 点灯、按键轮询与 EXTI 外部中断、ADC1 通道 1 电位器、printf 重定向 | GPIO / EXTI / ADC / USART | 串口 |
| `led-test` | FreeRTOS 三任务 + 计数信号量做生产者-消费者 | FreeRTOS 任务/信号量，LCD | LCD |
| `adc-dma` | TIM3 TRGO 触发 ADC1，DMA1_CH1 搬运 512 点到内存 | 定时器主从触发 / ADC / DMA | 串口 |
| `lcd-test` | 正点原子 LCD 驱动移植基线（FSMC） | FSMC / 8080 并口 | LCD |
| `ir-test` | NEC 红外遥控解码，TIM4 CH4 输入捕获 + 捕获极性切换 + 溢出计时 | 输入捕获 / 定时器 / 状态机 | LCD |
| `temp-lcd` | 芯片内部温度传感器（ADC 通道 16）+ VREF | ADC / 内部传感器 | LCD |
| `sd-test` | SDIO 4 位模式裸块读写，按键写块、读回逐字节比对 | SDIO / 块设备 | 串口 |
| `touch-test` | 电阻/电容触摸屏支持、五点校准、画点；校准参数存内部 Flash 末页，DWT 微秒延时 | SPI 触摸芯片 / 内部 Flash / DWT | LCD |
| `timers-test` | FreeRTOS 软件定时器：xTimerCreate / Start / Stop / ChangePeriod / IsTimerActive / GetPeriod | FreeRTOS 软件定时器 + 定时器任务 | LCD |
| `rtos-final` | FreeRTOS 综合实验：5 个任务、二值/计数信号量、队列、事件组、互斥量、2 个软件定时器、TIM2 200 ms 中断采集；ADC 采内部温度与 VREFINT 换算温度电压并报警 | FreeRTOS 全套内核机制 / 中断管理 | LCD |
| `fatfs-test` | FatFs + SDIO SD 卡：mount / 写文件 / 读回 / getfree / readdir | SDIO / FatFs | LCD |
| `fatfs-flash` | FatFs + 板载 SPI Flash（W25Q/NM25Q）：同样的 6 组 API 流程，含擦除 4 KB 块的读-改-写与回读校验 | SPI / NOR Flash / FatFs 磁盘层 | LCD |
| `lcd-chk` | LCD 颜色检测：纯色、彩条、16 级灰阶、渐变、网格、面板信息六阶段 | LCD 驱动 / FSMC 时序 | LCD |

### 说明文档

- `adc-dma/设计思路.md` —— 数据流图、逐参数表、时序核算
- `sd-test/设计思路.md` —— SDIO 引脚、识别时钟、命令流程
- `rtos-final/任务总结说明.md` —— 任务划分、内核机制落点、公式推导与调试记录

### 几个踩过的坑

- FreeRTOS 任务里不能在中断回调等优先级低于 SysTick 的地方调用带阻塞的 HAL 延时；EXTI 消抖用 `HAL_GetTick()` 时间戳而非 `HAL_Delay()`。
- F1 上电必须调 `HAL_ADCEx_Calibration_Start()`，CubeMX 生成的代码里没有。
- `MX_DMA_Init()` 必须早于 `MX_ADC1_Init()`，否则在 DMA 时钟未开时写寄存器会丢失配置。
- 内部温度传感器要手动置 `ADC_CR2_TSVREFE`。
- 触摸屏校准参数原来存 24C02，这块板子没有 EEPROM，改为存内部 Flash 末页（并做魔数、权限、半字对齐校验）。
- 用芯片内部 Flash 做参数存储时，擦除最小单位为页、编程最小单位为半字，且只能把 1 写为 0。

## License

本仓库中自行编写的代码与文档采用 MIT License，见 [LICENSE](LICENSE)。第三方组件（STM32F1xx HAL、CMSIS、FreeRTOS、FatFs 等）的版权与许可归各自作者所有。

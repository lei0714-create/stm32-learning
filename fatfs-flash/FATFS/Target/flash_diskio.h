/**
  ******************************************************************************
  * @file    flash_diskio.h
  * @brief   FatFs 磁盘驱动：板载 SPI NOR FLASH（W25Q256）
  *
  *          对标 CubeMX 自动生成的 sd_diskio，把"磁盘"抽象成一块线性块设备：
  *            扇区大小 512 字节、扇区数 24576（12 MB）、擦除块 8 扇区（4 KB）
  *
  *          为什么 FLASH 需要一个"假磁盘"层：
  *          FatFS 只认"按扇区读/写/取参数"这三个动作，它不知道底下是 SD 卡、
  *          NAND 还是 SPI FLASH。这一层就是翻译官。
  ******************************************************************************
  */
#ifndef __FLASH_DISKIO_H
#define __FLASH_DISKIO_H

#ifdef __cplusplus
 extern "C" {
#endif

#include "ff_gen_drv.h"

/* 磁盘能力参数（FatFS 通过 ioctl 查询） */
#define FLASH_SECTOR_SIZE     512U        /* 逻辑扇区 = 512 字节，FATFS 的硬要求 */
#define FLASH_SECTOR_COUNT    (12U*1024U*2U)  /* 24576 扇区 = 12 MB */
#define FLASH_BLOCK_SIZE      8U          /* 擦除块 = 8 扇区 = 4 KB（W25Q256 扇区大小） */
#define FLASH_FATFS_BASE      0U          /* 文件系统起始地址 = FLASH 0 地址 */

DSTATUS FLASH_initialize(BYTE lun);
extern Diskio_drvTypeDef FLASH_Driver;

uint8_t FLASH_GetType(void);   /* 返回读到的 FLASH ID，供 LCD 显示用 */

#ifdef __cplusplus
}
#endif

#endif /* __FLASH_DISKIO_H */

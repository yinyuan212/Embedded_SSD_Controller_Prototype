/*
 * flash_hal.h
 *
 *  Created on: Mar 31, 2026
 *      Author: yinyuan212
 */


#ifndef FLASH_HAL_H
#define FLASH_HAL_H

#include <stdint.h>
#include <string.h>

// 定義模擬的 Flash 規格 (配合未來 W25Q128 的物理特性)
#define PAGE_SIZE       256
#define SECTOR_SIZE     4096  // 最小抹除單位
#define FLASH_CAPACITY  (64 * 1024) // 先割 64KB 的 RAM 來玩

void Flash_HAL_Init(void);
void Flash_HAL_Read_Page(uint32_t page_addr, uint8_t *buffer);
void Flash_HAL_Write_Page(uint32_t page_addr, uint8_t *data);
void Flash_HAL_Erase_Sector(uint32_t sector_addr);

#endif

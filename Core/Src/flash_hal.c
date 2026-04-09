/*
 * flash_hal.c
 *
 *  Created on: Mar 31, 2026
 *      Author: yinyuan212
 */


#include "flash_hal.h"
#include <stdio.h>

// 這就是我們的實體儲存空間！(在 RAM 裡面)
uint8_t virtual_flash[FLASH_CAPACITY];

void Flash_HAL_Init(void) {
    // 模擬 Flash 出廠時，裡面全是 0xFF
    memset(virtual_flash, 0xFF, FLASH_CAPACITY);
    printf("[HAL] Virtual Flash Initialized. Size: %d Bytes\r\n", FLASH_CAPACITY);
}

void Flash_HAL_Read_Page(uint32_t page_addr, uint8_t *buffer) {
    memcpy(buffer, &virtual_flash[page_addr], PAGE_SIZE);
}

void Flash_HAL_Write_Page(uint32_t page_addr, uint8_t *data) {
    // 真實的 Flash 只能把 1 寫成 0，不能把 0 寫成 1。
    // 這裡我們簡單模擬覆蓋，但你的 FTL 演算法必須保證寫入前該位置已經是 0xFF！
    memcpy(&virtual_flash[page_addr], data, PAGE_SIZE);
}

void Flash_HAL_Erase_Sector(uint32_t sector_addr) {
    // 抹除就是把那個 Sector 的資料全部恢復成 0xFF
    memset(&virtual_flash[sector_addr], 0xFF, SECTOR_SIZE);
    printf("[HAL] Erased Sector at 0x%08lX\r\n", sector_addr);
}

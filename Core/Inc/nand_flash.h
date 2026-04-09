/*
 * nand_falsh.h
 *
 *  Created on: Mar 31, 2026
 *      Author: yinyuan212
 */

#ifndef NAND_FLASH_H
#define NAND_FLASH_H

#include <stdint.h>
#include <stdbool.h>

/* ====================================================================
 * NAND Flash Memory Configuration (微縮版：STM32 RAM & W25Q128 適用)
 * ==================================================================== */
// W25Q128 的物理限制：寫入最小單位是 Page (256 Bytes)，抹除最小單位是 Sector (4 KB)
#define NAND_BYTES_PER_PAGE     256
#define NAND_PAGES_PER_BLOCK    16      // 16 Pages * 256B = 4096B (4KB, 對應一個 Sector)
#define NAND_OOB_BYTES_PER_PAGE 8       // OOB 不需要 64 Bytes，8 Bytes 足夠存 LPN 和狀態
#define NAND_TOTAL_BLOCKS       16      // 總共 16 個 Blocks (16 * 4KB = 64KB，完美放進 MCU RAM)
#define NAND_MAX_ERASE_COUNT    100000  // W25Q128 官方保證抹除次數通常為 10 萬次

// Status codes for NAND operations (保持不變)
typedef enum {
    NAND_SUCCESS,
    NAND_ERR_OUT_OF_BOUNDS,
    NAND_ERR_BAD_BLOCK,
    NAND_ERR_PAGE_NOT_FREE,
    NAND_ERR_BLOCK_WORN_OUT,
    NAND_ERR_NO_FREE_BLOCKS
} NandStatus;

// Page 狀態機 (保持不變)
typedef enum {
    PAGE_FREE,
    PAGE_VALID,
    PAGE_INVALID
} PageStatus;

// NandPage 結構 (微縮後：256 + 8 + 4 + 4 = 272 Bytes)
typedef struct {
    uint8_t data[NAND_BYTES_PER_PAGE];
    uint8_t oob[NAND_OOB_BYTES_PER_PAGE];
    PageStatus status;
    uint32_t logical_page_addr; // LPN stored in OOB
} NandPage;

// NandBlock 結構 (微縮後：16 * 272 + 4 + 1 + padding ≈ 4.3 KB)
typedef struct {
    NandPage pages[NAND_PAGES_PER_BLOCK];
    uint32_t erase_count;
    bool is_bad_block;
} NandBlock;

// Flash Memory Interface (保持不變)
void nand_init(void);
NandStatus nand_read_page(uint32_t physical_block, uint32_t physical_page, uint8_t *buffer);
NandStatus nand_program_page(uint32_t physical_block, uint32_t physical_page, const uint8_t *buffer, uint32_t lpa);
NandStatus nand_erase_block(uint32_t physical_block);
void nand_cleanup(void);
NandStatus nand_mark_page_invalid(uint32_t physical_block, uint32_t physical_page);
PageStatus nand_get_page_status(uint32_t physical_block, uint32_t physical_page);
NandStatus nand_read_page_metadata(uint32_t physical_block, uint32_t physical_page, uint32_t *lpa);

#endif // NAND_FLASH_H

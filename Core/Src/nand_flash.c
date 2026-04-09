/*
 * nand_flash.c
 *
 *  Created on: Mar 31, 2026
 *      Author: yinyuan212
 */


#include "nand_flash.h"
#include "ftl_mapping.h" // For INVALID_PPA
#include <stdio.h>       // 保留給 printf 透過 UART 輸出
#include <string.h>

/*
 * [韌體化改造 1] 將指標改為靜態全域陣列。
 * 陣列大小在編譯時期就會決定，直接吃掉我們算好的 68.8KB RAM。
 */
static NandBlock flash_memory[NAND_TOTAL_BLOCKS];
static bool is_initialized = false;

void nand_init(void) {
    if (is_initialized) {
        return;
    }

    // [韌體化改造 2] 不需要 calloc 和錯誤檢查了，直接對陣列操作
    for (int b = 0; b < NAND_TOTAL_BLOCKS; b++) {
        flash_memory[b].erase_count = 0;
        flash_memory[b].is_bad_block = false;

        for (int p = 0; p < NAND_PAGES_PER_BLOCK; p++) {
            // Flash 抹除後的預設值是 0xFF，所以初始化也要填 0xFF
            memset(flash_memory[b].pages[p].data, 0xFF, NAND_BYTES_PER_PAGE);
            memset(flash_memory[b].pages[p].oob, 0xFF, NAND_OOB_BYTES_PER_PAGE);
            flash_memory[b].pages[p].status = PAGE_FREE;
            flash_memory[b].pages[p].logical_page_addr = INVALID_PPA;
        }
    }

    is_initialized = true;
    printf("[NAND] Virtual Flash Initialized: %d Blocks, %d Pages/Block\r\n",
           NAND_TOTAL_BLOCKS, NAND_PAGES_PER_BLOCK);
}

NandStatus nand_read_page(uint32_t physical_block, uint32_t physical_page, uint8_t *buffer) {
    if (physical_block >= NAND_TOTAL_BLOCKS || physical_page >= NAND_PAGES_PER_BLOCK) {
        return NAND_ERR_OUT_OF_BOUNDS;
    }

    if (flash_memory[physical_block].is_bad_block) {
        return NAND_ERR_BAD_BLOCK;
    }

    memcpy(buffer, flash_memory[physical_block].pages[physical_page].data, NAND_BYTES_PER_PAGE);
    return NAND_SUCCESS;
}

NandStatus nand_program_page(uint32_t physical_block, uint32_t physical_page, const uint8_t *buffer, uint32_t lpa) {
    if (physical_block >= NAND_TOTAL_BLOCKS || physical_page >= NAND_PAGES_PER_BLOCK) {
        return NAND_ERR_OUT_OF_BOUNDS;
    }

    NandPage *page = &flash_memory[physical_block].pages[physical_page];

    if (page->status != PAGE_FREE) {
        return NAND_ERR_PAGE_NOT_FREE;
    }

    memcpy(page->data, buffer, NAND_BYTES_PER_PAGE);
    page->status = PAGE_VALID;
    page->logical_page_addr = lpa;

    return NAND_SUCCESS;
}

NandStatus nand_erase_block(uint32_t physical_block) {
    if (physical_block >= NAND_TOTAL_BLOCKS) {
        return NAND_ERR_OUT_OF_BOUNDS;
    }

    NandBlock *blk = &flash_memory[physical_block];

    // 模擬 Wear Leveling 的極限測試
    if (blk->erase_count >= NAND_MAX_ERASE_COUNT) {
        blk->is_bad_block = true;
        printf("[NAND] Block %lu worn out! Marked as BAD.\r\n", physical_block);
        return NAND_ERR_BLOCK_WORN_OUT;
    }

    for (int p = 0; p < NAND_PAGES_PER_BLOCK; p++) {
        memset(blk->pages[p].data, 0xFF, NAND_BYTES_PER_PAGE);
        memset(blk->pages[p].oob, 0xFF, NAND_OOB_BYTES_PER_PAGE);
        blk->pages[p].status = PAGE_FREE;
        blk->pages[p].logical_page_addr = INVALID_PPA;
    }

    blk->erase_count++;
    return NAND_SUCCESS;
}

void nand_cleanup(void) {
    /* * [韌體化改造 3] 因為改用靜態陣列，不需要 free()。
     * 可以改為重置初始化旗標，或是直接呼叫 nand_init() 重新填 0xFF。
     */
    is_initialized = false;
    printf("[NAND] Flash Memory Cleanup complete.\r\n");
}

NandStatus nand_mark_page_invalid(uint32_t physical_block, uint32_t physical_page) {
    if (physical_block >= NAND_TOTAL_BLOCKS || physical_page >= NAND_PAGES_PER_BLOCK) {
        return NAND_ERR_OUT_OF_BOUNDS;
    }

    // Can only invalidate a valid page
    if (flash_memory[physical_block].pages[physical_page].status != PAGE_VALID) {
        // This is not strictly an error, but might indicate an FTL bug
        // For now, we allow it
    }

    flash_memory[physical_block].pages[physical_page].status = PAGE_INVALID;
    return NAND_SUCCESS;
}

PageStatus nand_get_page_status(uint32_t physical_block, uint32_t physical_page) {
    // Note: No bounds check here for performance, assuming caller is trusted.
    return flash_memory[physical_block].pages[physical_page].status;
}

NandStatus nand_read_page_metadata(uint32_t physical_block, uint32_t physical_page, uint32_t *lpa) {
    if (physical_block >= NAND_TOTAL_BLOCKS || physical_page >= NAND_PAGES_PER_BLOCK) {
        return NAND_ERR_OUT_OF_BOUNDS;
    }
    if (flash_memory[physical_block].is_bad_block) {
        return NAND_ERR_BAD_BLOCK;
    }

    *lpa = flash_memory[physical_block].pages[physical_page].logical_page_addr;
    return NAND_SUCCESS;
}

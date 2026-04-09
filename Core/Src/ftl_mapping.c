/*
 * ftl_mapping.c
 *
 *  Created on: Mar 31, 2026
 *      Author: yinyuan212
 */


#include "ftl_mapping.h"
#include "garbage_collect.h"
#include "nand_flash.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* * [韌體化改造 1] 捨棄 malloc，改用靜態全域陣列。
 * 這樣編譯器 (Linker) 會在編譯時期直接幫你把 RAM 空間預留下來，
 * 絕對不會發生執行到一半 Out of Memory 的問題。
 */
static uint32_t l2p_table[NUM_LOGICAL_PAGES];

// Active block for incoming writes
uint32_t current_active_block = 0;
static uint32_t next_free_page_offset = 0;

void ftl_init(void) {
    // [韌體化改造 2] 不需要 malloc 也不需要檢查指標了，直接初始化陣列
    for (uint32_t i = 0; i < NUM_LOGICAL_PAGES; i++) {
        l2p_table[i] = INVALID_PPA;
    }

    current_active_block = 0;
    next_free_page_offset = 0;
    printf("[FTL] Mapping Table initialized. Total Logical Pages: %u\r\n", NUM_LOGICAL_PAGES);
}

static NandStatus get_next_free_page(uint32_t *pblock, uint32_t *poffset) {
    if (next_free_page_offset >= NAND_PAGES_PER_BLOCK) {
        if (gc_is_needed()) {
            printf("[FTL] Free blocks running low, triggering GC...\r\n");
            gc_trigger();
        }

        int new_block = gc_get_free_block();
        if (new_block < 0) {
            printf("[FATAL] No free blocks even after GC!\r\n");
            /* [韌體化改造 3] MCU 不能 exit()，用 while(1) 鎖住系統方便抓 Bug */
            while(1) {
                // 等待硬體重置，或者讓工程師用 Debugger 停在這裡看 Call Stack
            }
        }

        current_active_block = (uint32_t)new_block;
        next_free_page_offset = 0;
    }

    *pblock = current_active_block;
    *poffset = next_free_page_offset;
    next_free_page_offset++;

    return NAND_SUCCESS;
}

NandStatus ftl_write(uint32_t lpa, const uint8_t *data) {
    if (lpa >= NUM_LOGICAL_PAGES) {
        return NAND_ERR_OUT_OF_BOUNDS;
    }

    uint32_t physical_block, physical_page;
    NandStatus status = get_next_free_page(&physical_block, &physical_page);
    if (status != NAND_SUCCESS) {
        return status;
    }

    // Program the data (呼叫底層 HAL)
    status = nand_program_page(physical_block, physical_page, data, lpa);
    if (status != NAND_SUCCESS) {
        return status;
    }

    // Update mapping table
    uint32_t old_ppa = l2p_table[lpa];
    uint32_t new_ppa = (physical_block * NAND_PAGES_PER_BLOCK) + physical_page;
    l2p_table[lpa] = new_ppa;

    // If the logical page was previously mapped, mark the old physical page as invalid
    if (old_ppa != INVALID_PPA) {
        uint32_t old_block = old_ppa / NAND_PAGES_PER_BLOCK;
        uint32_t old_page = old_ppa % NAND_PAGES_PER_BLOCK;
        nand_mark_page_invalid(old_block, old_page);
    }

    return NAND_SUCCESS;
}

NandStatus ftl_read(uint32_t lpa, uint8_t *buffer) {
    if (lpa >= NUM_LOGICAL_PAGES) {
        return NAND_ERR_OUT_OF_BOUNDS;
    }

    uint32_t ppa = l2p_table[lpa];
    if (ppa == INVALID_PPA) {
        // Read unwritten page, return zeros or 0xFF
        // Flash 的預設空白狀態通常是 0xFF，這裡配合你的模擬器邏輯先留 0
        memset(buffer, 0, NAND_BYTES_PER_PAGE);
        return NAND_SUCCESS;
    }

    uint32_t physical_block = ppa / NAND_PAGES_PER_BLOCK;
    uint32_t physical_page = ppa % NAND_PAGES_PER_BLOCK;

    return nand_read_page(physical_block, physical_page, buffer);
}

void ftl_cleanup(void) {
    /* [韌體化改造 4] 因為是靜態陣列，不需要 free()。
     * 可以改為將整個 Table 重置為 INVALID_PPA，模擬系統格式化。
     */
    for (uint32_t i = 0; i < NUM_LOGICAL_PAGES; i++) {
        l2p_table[i] = INVALID_PPA;
    }
    current_active_block = 0;
    next_free_page_offset = 0;
}

void ftl_update_mapping(uint32_t lpa, uint32_t ppa) {
    if (lpa >= NUM_LOGICAL_PAGES) {
        return;
    }
    l2p_table[lpa] = ppa;
}

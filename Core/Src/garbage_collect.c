/*
 * garbage_collect.c
 *
 *  Created on: Mar 31, 2026
 *      Author: yinyuan212
 */


#include "garbage_collect.h"
#include "ftl_mapping.h"
#include "nand_flash.h"
#include <stdio.h>

#define GC_THRESHOLD_LOW 5

static uint32_t free_block_list[NAND_TOTAL_BLOCKS];
static int free_block_count = 0;

// Need to know the FTL's current active block to avoid collecting it
extern uint32_t current_active_block;

void gc_init(void) {
    free_block_count = 0;
    // 保留 Block 0 作為初始的 current_active_block，其餘都加入 Free List
    for (uint32_t i = 1; i < NAND_TOTAL_BLOCKS; i++) {
        free_block_list[free_block_count++] = i;
    }
    printf("[GC] Initialized: %d free blocks available.\r\n", free_block_count);
}

bool gc_is_needed(void) {
    return free_block_count <= GC_THRESHOLD_LOW;
}

int gc_get_free_block(void) {
    if (free_block_count <= 0) {
        return -1;
    }
    return free_block_list[--free_block_count];
}

void gc_add_free_block(uint32_t block_index) {
    if (free_block_count >= NAND_TOTAL_BLOCKS) return;
    free_block_list[free_block_count++] = block_index;
}

/*
    Greedy Strategy: 挑選 invalid page 最多的 block
*/
NandStatus gc_trigger(void) {
    printf("[GC] --- Garbage Collection Triggered ---\r\n");

    // 1. Find Victim Block
    int victim_block = -1;
    int max_invalid_pages = -1;

    for (uint32_t b = 0; b < NAND_TOTAL_BLOCKS; b++) {
        // Don't collect the current active block
        if (b == current_active_block) {
            continue;
        }

        int invalid_pages = 0;
        for (uint32_t p = 0; p < NAND_PAGES_PER_BLOCK; p++) {
            if (nand_get_page_status(b, p) == PAGE_INVALID) {
                invalid_pages++;
            }
        }

        if (invalid_pages > max_invalid_pages) {
            max_invalid_pages = invalid_pages;
            victim_block = b;
        }
    }

    if (victim_block == -1 || max_invalid_pages == 0) {
        printf("[GC] No victim block found with invalid pages. Nothing to collect.\r\n");
        return NAND_SUCCESS;
    }

    printf("[GC] Victim block is %d with %d invalid pages.\r\n", victim_block, max_invalid_pages);

    // 2. 檢查是否真的有「活著的資料 (Valid Pages)」需要搬家？
	if (max_invalid_pages < NAND_PAGES_PER_BLOCK) {
		// 代表有存活的資料，必須拿一個新的 Block 來安置它們
		int new_block_idx = gc_get_free_block();
		if (new_block_idx < 0) {
			printf("[GC FATAL] Could not get a free block for migration!\r\n");
			return NAND_ERR_NO_FREE_BLOCKS;
		}

		uint32_t new_block = (uint32_t)new_block_idx;
		uint32_t new_page_offset = 0;
		uint8_t page_buffer[NAND_BYTES_PER_PAGE];

		// 3. Live Page Migration (活著的資料搬家)
		for (uint32_t p = 0; p < NAND_PAGES_PER_BLOCK; p++) {
			if (nand_get_page_status(victim_block, p) == PAGE_VALID) {
				uint32_t lpa;
				nand_read_page(victim_block, p, page_buffer);
				nand_read_page_metadata(victim_block, p, &lpa);

				if (new_page_offset >= NAND_PAGES_PER_BLOCK) {
					 printf("[GC FATAL] Ran out of space in migration block!\r\n");
					 return NAND_ERR_OUT_OF_BOUNDS;
				}

				nand_program_page(new_block, new_page_offset, page_buffer, lpa);

				uint32_t new_ppa = new_block * NAND_PAGES_PER_BLOCK + new_page_offset;
				ftl_update_mapping(lpa, new_ppa);

				printf("[GC] Migrated LPA %lu to new PPA %lu\r\n", lpa, new_ppa);
				new_page_offset++;
			}
		}

		// 搬家完成後，這個 new_block 裡面可能還有剩餘的空白 Page。
		// 在專業的企業級 FTL 中，這個 Block 會被直接移交給 FTL 繼續寫入。
		// 在我們這個輕量級雛形中，我們先讓它成為「封閉 Block」，避免邏輯過度複雜。

	} else {
		// 如果 max_invalid_pages == 16，代表這是一個 100% 垃圾的 Block！
		printf("[GC] Victim block is 100%% dirty. No migration needed!\r\n");
		// 什麼都不用做，直接進入 Step 4 把它抹除回收即可！
	}

	// 4. Erase victim block
	printf("[GC] Erasing victim block %d.\r\n", victim_block);
	nand_erase_block(victim_block);

	// 5. Add victim block back to free list
	gc_add_free_block(victim_block);
}

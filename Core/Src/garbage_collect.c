#include "garbage_collect.h"
#include "ftl_mapping.h"
#include "nand_flash.h"
#include <stdio.h>
#include <string.h>

typedef enum {
    BLOCK_FREE,
    BLOCK_ACTIVE,
    BLOCK_CLOSED
} BlockState;

typedef struct {
    BlockState state;
    uint16_t valid_count;
    uint16_t invalid_count;
    uint32_t p2l_map[NAND_PAGES_PER_BLOCK];
} BlockInfo;

static BlockInfo block_table[TOTAL_NAND_BLOCKS];
static uint32_t free_block_count = 0;

void gc_init(void) {
    free_block_count = TOTAL_NAND_BLOCKS;
    for (uint32_t i = 0; i < TOTAL_NAND_BLOCKS; i++) {
        block_table[i].state = BLOCK_FREE;
        block_table[i].valid_count = 0;
        block_table[i].invalid_count = 0;
        for (uint32_t j = 0; j < NAND_PAGES_PER_BLOCK; j++) {
            block_table[i].p2l_map[j] = 0xFFFFFFFF;
        }
    }
    printf("[GC] Engine initialized. Total blocks: %d\r\n", TOTAL_NAND_BLOCKS);
}

bool gc_is_needed(void) {
    return (free_block_count <= GC_THRESHOLD_BLOCKS);
}

int gc_get_free_block(void) {
    for (uint32_t i = 0; i < TOTAL_NAND_BLOCKS; i++) {
        if (block_table[i].state == BLOCK_FREE) {
            block_table[i].state = BLOCK_ACTIVE;
            free_block_count--;
            return (int)i;
        }
    }
    return -1;
}

void nand_mark_page_invalid(uint32_t block, uint32_t page) {
    if (block < TOTAL_NAND_BLOCKS && page < NAND_PAGES_PER_BLOCK) {
        block_table[block].valid_count--;
        block_table[block].invalid_count++;
        block_table[block].p2l_map[page] = 0xFFFFFFFF;
    }
}

void gc_record_p2l(uint32_t physical_block, uint32_t physical_page, uint32_t lpa) {
    if (physical_block < TOTAL_NAND_BLOCKS && physical_page < NAND_PAGES_PER_BLOCK) {
        block_table[physical_block].p2l_map[physical_page] = lpa;
        block_table[physical_block].valid_count++;
    }
}

void gc_trigger(void) {
    uint32_t victim_block = 0;
    uint16_t max_invalid = 0;
    bool found_victim = false;

    for (uint32_t i = 0; i < TOTAL_NAND_BLOCKS; i++) {
        if (block_table[i].state == BLOCK_CLOSED || block_table[i].state == BLOCK_ACTIVE) {
            if (block_table[i].invalid_count > max_invalid) {
                max_invalid = block_table[i].invalid_count;
                victim_block = i;
                found_victim = true;
            }
        }
    }

    if (!found_victim) {
        printf("[GC] Warning: No suitable victim block found.\r\n");
        return;
    }

    printf("[GC] Triggered. Victim block: %lu, Invalid pages: %u\r\n", victim_block, max_invalid);

    int new_block_idx = gc_get_free_block();
    if (new_block_idx < 0) {
        printf("[FATAL] System halted: No free block available for GC relocation.\r\n");
        while(1);
    }

    uint32_t new_block = (uint32_t)new_block_idx;
    uint32_t new_page_offset = 0;
    uint8_t temp_buffer[NAND_BYTES_PER_PAGE];

    NAND_Block_Erase((uint16_t)(new_block * NAND_PAGES_PER_BLOCK));

    for (uint32_t page = 0; page < NAND_PAGES_PER_BLOCK; page++) {
        uint32_t lpa = block_table[victim_block].p2l_map[page];

        if (lpa != 0xFFFFFFFF) {
            uint16_t old_ppa = (uint16_t)((victim_block * NAND_PAGES_PER_BLOCK) + page);
            NAND_Page_Read(old_ppa, temp_buffer, NAND_BYTES_PER_PAGE);

            uint16_t new_ppa = (uint16_t)((new_block * NAND_PAGES_PER_BLOCK) + new_page_offset);
            NAND_Page_Program(new_ppa, temp_buffer, NAND_BYTES_PER_PAGE);

            gc_record_p2l(new_block, new_page_offset, lpa);
            ftl_update_mapping(lpa, new_ppa);

            new_page_offset++;
        }
    }

    NAND_Block_Erase((uint16_t)(victim_block * NAND_PAGES_PER_BLOCK));

    block_table[victim_block].state = BLOCK_FREE;
    block_table[victim_block].valid_count = 0;
    block_table[victim_block].invalid_count = 0;
    for (uint32_t j = 0; j < NAND_PAGES_PER_BLOCK; j++) {
        block_table[victim_block].p2l_map[j] = 0xFFFFFFFF;
    }
    free_block_count++;

    printf("[GC] Completed. Block %lu erased, valid data moved to block %lu.\r\n", victim_block, new_block);
}

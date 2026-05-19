#include "ftl_mapping.h"
#include "nand_flash.h"
#include "garbage_collect.h"
#include <stdio.h>
#include <string.h>

static uint32_t l2p_table[NUM_LOGICAL_PAGES];

uint32_t current_active_block = 0;
static uint32_t next_free_page_offset = 0;

void ftl_init(void) {
    for (uint32_t i = 0; i < NUM_LOGICAL_PAGES; i++) {
        l2p_table[i] = INVALID_PPA;
    }

    current_active_block = 0;
    next_free_page_offset = 0;

    NAND_Block_Erase(0);
    printf("[FTL] Mapping table initialized. Total LBA: %u\r\n", NUM_LOGICAL_PAGES);
}

static NandStatus get_next_free_page(uint32_t *pblock, uint32_t *poffset) {
    if (next_free_page_offset >= NAND_PAGES_PER_BLOCK) {
        if (gc_is_needed()) {
            printf("[FTL] Low free blocks detected. Triggering GC...\r\n");
            gc_trigger();
        }

        int new_block = gc_get_free_block();
        if (new_block < 0) {
            printf("[FATAL] System halted: Out of free blocks after GC.\r\n");
            while(1) {}
        }

        current_active_block = (uint32_t)new_block;
        next_free_page_offset = 0;

        uint16_t absolute_page_addr = current_active_block * NAND_PAGES_PER_BLOCK;
        NAND_Block_Erase(absolute_page_addr);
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

    uint16_t absolute_ppa = (physical_block * NAND_PAGES_PER_BLOCK) + physical_page;
    NAND_Page_Program(absolute_ppa, (uint8_t*)data, NAND_BYTES_PER_PAGE);

    uint32_t old_ppa = l2p_table[lpa];
    l2p_table[lpa] = absolute_ppa;

    gc_record_p2l(physical_block, physical_page, lpa);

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
        memset(buffer, 0, NAND_BYTES_PER_PAGE);
        return NAND_SUCCESS;
    }

    NAND_Page_Read((uint16_t)ppa, buffer, NAND_BYTES_PER_PAGE);
    return NAND_SUCCESS;
}

void ftl_cleanup(void) {
    for (uint32_t i = 0; i < NUM_LOGICAL_PAGES; i++) {
        l2p_table[i] = INVALID_PPA;
    }
    current_active_block = 0;
    next_free_page_offset = 0;
}

void ftl_update_mapping(uint32_t lpa, uint32_t ppa) {
    if (lpa < NUM_LOGICAL_PAGES) {
        l2p_table[lpa] = ppa;
    }
}

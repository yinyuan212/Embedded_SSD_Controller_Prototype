#include "ftl_mapping.h"
#include "nand_flash.h"
#include "garbage_collect.h"
#include <string.h>

static uint32_t l2p_table[NUM_LOGICAL_PAGES];
uint32_t current_active_block = 0;
static uint32_t next_free_page_offset = 0;

// 🚀 封裝要存入 NAND 的系統狀態
typedef struct {
    uint32_t signature;
    uint32_t active_block;
    uint32_t free_page_offset;
    uint32_t table[NUM_LOGICAL_PAGES];
} FtlMetadata;

static bool ftl_load_metadata(void) {
    FtlMetadata meta;
    uint16_t sys_page_start = SYSTEM_BLOCK_INDEX * NAND_PAGES_PER_BLOCK;

    uint8_t *ptr = (uint8_t*)&meta;
    uint32_t bytes_remaining = sizeof(FtlMetadata);
    uint16_t page_offset = 0;

    // 從 NAND 一頁一頁讀回大結構體
    while (bytes_remaining > 0) {
        uint8_t page_buf[NAND_BYTES_PER_PAGE] = {0};
        uint32_t to_read = (bytes_remaining < NAND_BYTES_PER_PAGE) ? bytes_remaining : NAND_BYTES_PER_PAGE;

        NAND_Page_Read(sys_page_start + page_offset, page_buf, NAND_BYTES_PER_PAGE);
        memcpy(ptr, page_buf, to_read);

        ptr += to_read;
        bytes_remaining -= to_read;
        page_offset++;
    }

    // 檢查簽章是否正確
    if (meta.signature == METADATA_SIGNATURE) {
        current_active_block = meta.active_block;
        next_free_page_offset = meta.free_page_offset;
        memcpy(l2p_table, meta.table, sizeof(l2p_table));
        return true;
    }
    return false;
}

// ============================================================================
// [核心邏輯]
// ============================================================================
void ftl_init(void) {

    gc_init(); // 🚀 修正 1：系統開機第一步，必須先喚醒 GC 引擎！

    // 嘗試從 System Block 讀取快照
    if (ftl_load_metadata()) {
        // (暫時省略 GC 狀態重建，先專注測試寫入與 GC 觸發)
    } else {
        // 全新開機 (Format)
        for (uint32_t i = 0; i < NUM_LOGICAL_PAGES; i++) {
            l2p_table[i] = INVALID_PPA;
        }

        // 🚀 修正 2：不要寫死 Block 0，而是向 GC 申請一個合法的 Free Block
        int first_block = gc_get_free_block();
        if (first_block < 0) while(1); // 錯誤防呆

        current_active_block = (uint32_t)first_block;
        next_free_page_offset = 0;

        // 抹除剛申請到的 Block
        NAND_Block_Erase(current_active_block * NAND_PAGES_PER_BLOCK);
    }
}

// ... 下方的 get_next_free_page, ftl_write, ftl_read 完全不變 ...
static NandStatus get_next_free_page(uint32_t *pblock, uint32_t *poffset) {
    if (next_free_page_offset >= NAND_PAGES_PER_BLOCK) {
        if (gc_is_needed()) gc_trigger();
        int new_block = gc_get_free_block();
        if (new_block < 0) while(1) {}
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
    if (lpa >= NUM_LOGICAL_PAGES) return NAND_ERR_OUT_OF_BOUNDS;
    uint32_t physical_block, physical_page;
    NandStatus status = get_next_free_page(&physical_block, &physical_page);
    if (status != NAND_SUCCESS) return status;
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
    if (lpa >= NUM_LOGICAL_PAGES) return NAND_ERR_OUT_OF_BOUNDS;
    uint32_t ppa = l2p_table[lpa];
    if (ppa == INVALID_PPA) {
        memset(buffer, 0, NAND_BYTES_PER_PAGE);
        return NAND_SUCCESS;
    }
    NAND_Page_Read((uint16_t)ppa, buffer, NAND_BYTES_PER_PAGE);
    return NAND_SUCCESS;
}

// ============================================================================
// [持久化層] Metadata 儲存與讀取邏輯
// ============================================================================
void ftl_save_metadata(void) {
    FtlMetadata meta;
    meta.signature = METADATA_SIGNATURE;
    meta.active_block = current_active_block;
    meta.free_page_offset = next_free_page_offset;
    memcpy(meta.table, l2p_table, sizeof(l2p_table));

    uint16_t sys_page_start = SYSTEM_BLOCK_INDEX * NAND_PAGES_PER_BLOCK;

    // 寫入前必須先抹除整個 System Block
    NAND_Block_Erase(sys_page_start);

    // 把大結構體切成 64 Bytes 一頁一頁寫入 NAND
    uint8_t *ptr = (uint8_t*)&meta;
    uint32_t bytes_remaining = sizeof(FtlMetadata);
    uint16_t page_offset = 0;

    while (bytes_remaining > 0) {
        uint8_t page_buf[NAND_BYTES_PER_PAGE] = {0};
        uint32_t to_write = (bytes_remaining < NAND_BYTES_PER_PAGE) ? bytes_remaining : NAND_BYTES_PER_PAGE;

        memcpy(page_buf, ptr, to_write);
        NAND_Page_Program(sys_page_start + page_offset, page_buf, NAND_BYTES_PER_PAGE);

        ptr += to_write;
        bytes_remaining -= to_write;
        page_offset++;
    }
}

void ftl_update_mapping(uint32_t lpa, uint32_t ppa) {
    if (lpa < NUM_LOGICAL_PAGES) l2p_table[lpa] = ppa;
}

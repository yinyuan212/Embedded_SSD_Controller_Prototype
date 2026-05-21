#ifndef FTL_MAPPING_H
#define FTL_MAPPING_H

#include <stdint.h>
#include "nand_flash.h"

// ==========================================
// 系統邏輯規格 (Logical Specs)
// ==========================================
#define NUM_LOGICAL_PAGES    256       // Host 視角下的總可用頁數 (LBA)
#define INVALID_PPA          0xFFFFFFFF // 尚未寫入資料的空地址標記

// ==========================================
// 持久化 (Persistence) 系統設定
// ==========================================
// 保留最後一個 Block 作為系統快照區
#define SYSTEM_BLOCK_INDEX   (TOTAL_NAND_BLOCKS - 1)
// 神奇數字 (Magic Number)，用來驗證 NAND 裡面有沒有存過有效的 Table
#define METADATA_SIGNATURE   0x5AA51234

void ftl_init(void);
NandStatus ftl_write(uint32_t lpa, const uint8_t *data);
NandStatus ftl_read(uint32_t lpa, uint8_t *buffer);
void ftl_update_mapping(uint32_t lpa, uint32_t ppa);
void ftl_save_metadata(void);

#endif /* FTL_MAPPING_H */

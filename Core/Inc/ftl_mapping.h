#ifndef FTL_MAPPING_H
#define FTL_MAPPING_H

#include <stdint.h>
#include "nand_flash.h"

// 這些數字請依照你的 W25N Flash 規格或模擬需求調整
#define NUM_LOGICAL_PAGES    1024
#define NAND_PAGES_PER_BLOCK 64
#define NAND_BYTES_PER_PAGE  64 // 配合我們目前測試用的 64 Bytes
#define INVALID_PPA          0xFFFFFFFF


void ftl_init(void);
NandStatus ftl_write(uint32_t lpa, const uint8_t *data);
NandStatus ftl_read(uint32_t lpa, uint8_t *buffer);
void ftl_cleanup(void);
void ftl_update_mapping(uint32_t lpa, uint32_t ppa);

#endif /* FTL_MAPPING_H */

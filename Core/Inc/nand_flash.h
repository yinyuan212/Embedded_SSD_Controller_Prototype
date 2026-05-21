#ifndef NAND_FLASH_H
#define NAND_FLASH_H

#include <stdint.h>

// --- GC 與硬體常數定義 ---
// 假設 Host 看到的容量是 1024 Pages (LBA 0~1023)
// 實體 Flash 必須給更多，這叫做 Over-Provisioning (OP 超額配置)
// 這裡給予 16 個資料 Block + 4 個備用 Block = 總共 20 個實體 Block
// ==========================================
// 晶片實體物理規格 (Physical Specs)
// ==========================================
#define NAND_BYTES_PER_PAGE  64   // 每頁有幾個 Bytes (目前模擬用)
#define NAND_PAGES_PER_BLOCK 64   // 每個區塊有幾頁
#define TOTAL_NAND_BLOCKS    100   // 整顆晶片總共有幾個區塊

// 真實硬體容量
//#define NAND_BYTES_PER_PAGE  64   // 每頁有幾個 Bytes
//#define NAND_PAGES_PER_BLOCK 2048 // 每個區塊有幾頁
//#define TOTAL_NAND_BLOCKS    1024 // 整顆晶片總共有幾個區塊

typedef enum {
    NAND_SUCCESS = 0,
    NAND_ERR_OUT_OF_BOUNDS,
    NAND_ERR_NO_FREE_BLOCKS,
    NAND_ERR_PROGRAM_FAIL,
    NAND_ERR_READ_FAIL
} NandStatus;

// 僅公開硬體操作的必備介面
void NAND_Init(void);
void NAND_Unlock_All(void);
void NAND_Wait_Ready(void);
void NAND_Write_Enable(void);
void NAND_Block_Erase(uint16_t page_addr);
void NAND_Page_Program(uint16_t page_addr, uint8_t *data, uint16_t len);
void NAND_Page_Read(uint16_t page_addr, uint8_t *buffer, uint16_t len);

#endif /* NAND_FLASH_H */

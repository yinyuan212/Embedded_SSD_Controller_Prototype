#ifndef GARBAGE_COLLECT_H
#define GARBAGE_COLLECT_H

#include <stdint.h>
#include <stdbool.h>

// --- GC 與硬體常數定義 ---
// 假設 Host 看到的容量是 1024 Pages (LBA 0~1023)
// 實體 Flash 必須給更多，這叫做 Over-Provisioning (OP 超額配置)
// 這裡給予 16 個資料 Block + 4 個備用 Block = 總共 20 個實體 Block
#define TOTAL_NAND_BLOCKS    20
#define NAND_PAGES_PER_BLOCK 64
#define NAND_BYTES_PER_PAGE  64

// 當系統剩餘的 Free Block 少於等於這個數字時，強制觸發 GC
#define GC_THRESHOLD_BLOCKS  2

// --- 介面宣告 ---
void gc_init(void);
bool gc_is_needed(void);
int  gc_get_free_block(void);

// 供 FTL 呼叫，用來標記舊資料為垃圾
void nand_mark_page_invalid(uint32_t block, uint32_t page);

// 供 FTL 呼叫，用來建立反向映射 (PPA -> LBA)，GC 搬移資料時才知道要更新哪個 LBA
void gc_record_p2l(uint32_t physical_block, uint32_t physical_page, uint32_t lpa);

// 執行垃圾回收核心演算法
void gc_trigger(void);

#endif /* GARBAGE_COLLECT_H */

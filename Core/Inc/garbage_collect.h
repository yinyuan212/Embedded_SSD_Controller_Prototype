#ifndef GARBAGE_COLLECT_H
#define GARBAGE_COLLECT_H

#include <stdint.h>
#include <stdbool.h>

// 當系統剩餘的 Free Block 少於等於這個數字時，強制觸發 GC
#define GC_THRESHOLD_BLOCKS  5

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

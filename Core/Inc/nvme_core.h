#ifndef NVME_CORE_H
#define NVME_CORE_H

#include <stdint.h>
#include "cmsis_os.h" // 引入 FreeRTOS API

// 定義 SSD 操作碼 (Opcode)
#define NVME_OP_READ  0x01
#define NVME_OP_WRITE 0x02
#define NVME_OP_SAVE  0x03

// 這是要在 Submission Queue (SQ) 裡面排隊的包裹結構
typedef struct {
    uint32_t cmd_id;   // 指令編號 (對應 Python 腳本的 CMD_ID)
    uint8_t  opcode;   // 讀取(0x01) 或 寫入(0x02)
    uint32_t lba;      // 邏輯區塊位址
    uint8_t  data[64]; // 寫入時挾帶的資料 (配合先前的測試，先開 64 Bytes)
} NVMe_SQ_Entry;

typedef struct {
    uint32_t cmd_id;
    uint8_t  status;   // 0 代表成功，非 0 代表錯誤
    uint8_t  data[64]; // 讀取指令時回傳給 Host 的資料
} NVMe_CQ_Entry;

// 宣告全域的 SQ Handle (這個變數稍後會由 CubeMX 在 main.c 自動產生)
extern osMessageQueueId_t SQ_QueueHandle;
extern osMessageQueueId_t CQ_QueueHandle;

#endif /* NVME_CORE_H */

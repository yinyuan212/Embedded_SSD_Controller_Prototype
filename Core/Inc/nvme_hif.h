// nvme_hif.h
#ifndef NVME_HIF_H
#define NVME_HIF_H

#include <stdint.h>
#include <stdbool.h>

#define QUEUE_DEPTH 64

typedef struct {
    uint32_t cmd_id;
    uint8_t  opcode;   // 0x01: Read, 0x02: Write
    uint32_t lba;
    uint32_t length;
} NVMe_SQ_Entry;

typedef struct {
    uint32_t cmd_id;
    uint8_t  status;   // 0x00: Success, 0x01: Error
} NVMe_CQ_Entry;

// 函式宣告
void NVMe_Init(void);
bool Host_Push_SQ(NVMe_SQ_Entry cmd);
bool SSD_Push_CQ(uint32_t cmd_id, uint8_t status);
bool SSD_Fetch_SQ(NVMe_SQ_Entry *cmd_out);

#endif

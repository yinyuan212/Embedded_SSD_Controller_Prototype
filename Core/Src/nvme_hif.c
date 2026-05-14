/*
 * nvme_hif.c
 *
 *  Created on: May 4, 2026
 *      Author: yinyuan212
 */


// nvme_hif.c
#include "nvme_hif.h"
#include "FreeRTOS.h"
#include "task.h"

#include "cmsis_os.h"      // 提供 osDelay()
#include "main.h"          // 提供 HAL_UART_Transmit 與 HAL_MAX_DELAY
#include <stdio.h>         // 提供 sprintf()
#include <string.h>        // 提供 memset(), strlen(), strcpy()
#include "nand_flash.h"    // 提供 NAND_BYTES_PER_PAGE, NandStatus, NAND_SUCCESS
#include "ftl_mapping.h"   // 提供 ftl_write(), ftl_read()

// 引入定義在 main.c 的 UART 控制代碼
extern UART_HandleTypeDef huart2;

// 實體化全域寫入緩衝區 (假設 Page Size 為 2048 Bytes，請依實際情況調整)
uint8_t global_write_buffer[2048];

// 實體佇列變數 (封裝在這裡，不讓外部亂改)
typedef struct {
    NVMe_SQ_Entry queue[QUEUE_DEPTH];
    volatile uint32_t head;
    volatile uint32_t tail;
} Submission_Queue;

typedef struct {
    NVMe_CQ_Entry queue[QUEUE_DEPTH];
    volatile uint32_t head;
    volatile uint32_t tail;
} Completion_Queue;

Submission_Queue SQ;
Completion_Queue CQ;

void NVMe_Init(void) {
    SQ.head = 0; SQ.tail = 0;
    CQ.head = 0; CQ.tail = 0;
}

uint8_t rw_buffer[NAND_BYTES_PER_PAGE];

void NVMe_WorkerTask(void *argument) {
    NVMe_SQ_Entry current_cmd;
    char cq_response_str[128]; // 用來組裝回傳給 Python 的字串

    for(;;) {
        // 1. 從 SQ 抓取任務
        if (SSD_Fetch_SQ(&current_cmd)) {
            NandStatus status = NAND_SUCCESS;

            // 2. 執行 FTL 讀寫
            if (current_cmd.opcode == 0x02) { // Write
                // 從剛剛的 global_write_buffer 拿資料寫入
                status = ftl_write(current_cmd.lba, global_write_buffer);

                // 3. 組裝 CQ 成功字串 (Write)
                sprintf(cq_response_str, "C,%lu,%d,\n\r", current_cmd.cmd_id, (status == NAND_SUCCESS ? 0 : 1));
            }
            else if (current_cmd.opcode == 0x01) { // Read
                memset(rw_buffer, 0, sizeof(rw_buffer));
                status = ftl_read(current_cmd.lba, rw_buffer);

                // 3. 組裝 CQ 成功字串 (Read，附帶讀出的資料)
                sprintf(cq_response_str, "C,%lu,%d,%s\n\r", current_cmd.cmd_id, (status == NAND_SUCCESS ? 0 : 1), rw_buffer);
            }

            // 4. 將狀態推入內部的 Completion Queue (紀錄用)
            SSD_Push_CQ(current_cmd.cmd_id, (status == NAND_SUCCESS ? 0 : 1));

            // 5. 【關鍵】扮演 MSI-X 中斷，直接透過 UART 告訴 Python 完成了！
            HAL_UART_Transmit(&huart2, (uint8_t*)cq_response_str, strlen(cq_response_str), HAL_MAX_DELAY);
        }

        osDelay(1);
    }
}

bool Host_Push_SQ(NVMe_SQ_Entry cmd) {
    uint32_t next_tail = (SQ.tail + 1) % QUEUE_DEPTH;
    if (next_tail == SQ.head) return false;

    taskENTER_CRITICAL(); // FreeRTOS 的臨界區段保護
    SQ.queue[SQ.tail] = cmd;
    SQ.tail = next_tail;
    taskEXIT_CRITICAL();
    return true;
}

// SSD 從 SQ 拿指令出來
bool SSD_Fetch_SQ(NVMe_SQ_Entry *cmd_out) {
    if (SQ.head == SQ.tail) return false; // 沒指令

    taskENTER_CRITICAL();
    *cmd_out = SQ.queue[SQ.head];
    SQ.head = (SQ.head + 1) % QUEUE_DEPTH;
    taskEXIT_CRITICAL();
    return true;
}

// SSD 將執行結果放進 CQ，並準備通知 Host
bool SSD_Push_CQ(uint32_t cmd_id, uint8_t status) {
    // 預覽下一個 Tail 的位置
    uint32_t next_tail = (CQ.tail + 1) % QUEUE_DEPTH;

    // 檢查 CQ 是否已滿 (代表 Host 當機或太忙，來不及把結果收走)
    if (next_tail == CQ.head) {
        return false; // CQ Full!
    }

    // 進入 FreeRTOS 臨界區段，保護指標操作
    taskENTER_CRITICAL();

    CQ.queue[CQ.tail].cmd_id = cmd_id;
    CQ.queue[CQ.tail].status = status;
    CQ.tail = next_tail; // 敲響 CQ Tail Doorbell

    taskEXIT_CRITICAL();

    // 在真實的 PCIe 實體層，這裡會觸發 MSI-X 硬體中斷通知 Host
    // 我們目前在 STM32 裡純模擬，Host (main 迴圈) 如果有去輪詢 CQ 就會發現它

    return true;
}

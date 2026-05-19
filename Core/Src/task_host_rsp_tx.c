#include "nvme_core.h"
#include "main.h"
#include <stdio.h>
#include <string.h>
#include <task_host_rsp_tx.h>

extern UART_HandleTypeDef huart2;
extern osMessageQueueId_t CQ_QueueHandle;

// Task C

void Start_Host_Rsp_TX_Task(void *argument)
{
    NVMe_CQ_Entry cq_entry;
    char tx_buffer[128];

    for(;;)
    {
        // 監聽 CQ 佇列，沒有封包時進入休眠交出 CPU
        osStatus_t status = osMessageQueueGet(CQ_QueueHandle, &cq_entry, NULL, osWaitForever);

        if (status == osOK) {
            // 嚴格依照 Python 腳本的協議格式化：C,<CMD_ID>,<STATUS>,<DATA>\n
            snprintf(tx_buffer, sizeof(tx_buffer), "C,%lu,%u,%s\n",
                     cq_entry.cmd_id, cq_entry.status, (char*)cq_entry.data);

            // 透過 UART 將結果傳送給 Host
            HAL_UART_Transmit(&huart2, (uint8_t*)tx_buffer, strlen(tx_buffer), HAL_MAX_DELAY);
        }
    }
}

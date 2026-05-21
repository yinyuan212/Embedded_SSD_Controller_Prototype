#include "task_ftl_worker.h"
#include "nvme_core.h"
#include "ftl_mapping.h"
#include "nand_flash.h"
#include <string.h>
#include <stdio.h>

extern osMessageQueueId_t SQ_QueueHandle;
extern osMessageQueueId_t CQ_QueueHandle;

// Task B

void Start_FTL_Worker_Task(void *argument)
{
    NVMe_SQ_Entry rx_cmd;
    NVMe_CQ_Entry tx_rsp;
    uint8_t read_buffer[64] = {0};

    NAND_Init(); // 初始化底層
    ftl_init();  // 初始化 FTL 真大腦

    for(;;)
    {
        osStatus_t status = osMessageQueueGet(SQ_QueueHandle, &rx_cmd, NULL, osWaitForever);

        if (status == osOK) {

        	uint32_t count = osMessageQueueGetCount(SQ_QueueHandle);
//			printf("[Task B] Semaphore/Count value = %lu\r\n", count);

            tx_rsp.cmd_id = rx_cmd.cmd_id;
            tx_rsp.status = 0;
            memset(tx_rsp.data, 0, sizeof(tx_rsp.data));

            if (rx_cmd.opcode == NVME_OP_WRITE) {
                // 🎯 直接委託 FTL 處理異地寫入與映射
                NandStatus ftl_stat = ftl_write(rx_cmd.lba, rx_cmd.data);
                if (ftl_stat != NAND_SUCCESS) {
                    tx_rsp.status = 1; // 發生寫入錯誤
                }
            }
            else if (rx_cmd.opcode == NVME_OP_READ) {
                // 🎯 直接委託 FTL 查表並讀取實體資料
                NandStatus ftl_stat = ftl_read(rx_cmd.lba, read_buffer);
                if (ftl_stat != NAND_SUCCESS) {
                    tx_rsp.status = 1;
                } else {
                    memcpy(tx_rsp.data, read_buffer, sizeof(tx_rsp.data));
                }
            } else if (rx_cmd.opcode == NVME_OP_SAVE) {
                ftl_save_metadata();
                tx_rsp.status = 0;
            }

            osMessageQueuePut(CQ_QueueHandle, &tx_rsp, 0, osWaitForever);
        }
    }
}

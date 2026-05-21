#include "nvme_core.h"
#include "main.h"
#include <stdio.h>
#include <string.h>
#include <task_host_cmd_rx.h>

// 宣告外部硬體 Handle (這是唯一需要從 main.c 借用的硬體資源)
extern UART_HandleTypeDef huart2;

// ============================================================================
// [私有變數區] 加上 static 進行封裝，其他檔案無法存取，保證資料安全
// ============================================================================
#define UART_BUF_SIZE 128
static uint8_t rx_byte;
static char host_cmd_buffer[UART_BUF_SIZE];
static volatile uint8_t cmd_idx = 0;
static volatile uint8_t cmd_ready = 0;


// ============================================================================
// [硬體中斷區] HAL Callback 可以放在任何 .c 檔，集中管理通訊邏輯
// ============================================================================
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == USART2) {
        // 清除硬體錯誤旗標 (避免 Overrun 鎖死)
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);

        // 重新啟動中斷接收
        HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
    }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == USART2) {
        if (rx_byte == '\n') {
            host_cmd_buffer[cmd_idx] = '\0'; // 字串結尾
            cmd_ready = 1;                   // 立起旗標通知 Task
        } else {
            // 加入防呆：只接收正常字元，忽略 \r 或垃圾訊號
            if (cmd_idx < UART_BUF_SIZE - 1 && rx_byte != '\r') {
                host_cmd_buffer[cmd_idx++] = rx_byte;
            }
        }

        if (cmd_ready == 0) {
            HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
        }
    }
}


// Task A
void Start_Host_CMD_RX_Task(void *argument)
{
    NVMe_SQ_Entry sq_entry;

    printf("\r\n[Task A] Host RX Task Started (Encapsulated Mode). Waiting for Python...\r\n");

    // 🚀 新增：開機淨身儀式，強制清除所有剛開機吸收到雜訊的錯誤旗標
	__HAL_UART_CLEAR_OREFLAG(&huart2);
	__HAL_UART_CLEAR_NEFLAG(&huart2);
	__HAL_UART_CLEAR_FEFLAG(&huart2);

    // 🚀 啟動第一次 UART 中斷接收
    HAL_UART_Receive_IT(&huart2, &rx_byte, 1);

    /* Infinite loop */
    for(;;)
    {
        // 檢查中斷是否已經把一整行字串收完了
        if (cmd_ready == 1) {
            char op_char;

            // --- 解析字串並包裝成 Struct ---
            if (host_cmd_buffer[0] == 'W') {
                sscanf(host_cmd_buffer, "%c,%lu,%lu,%s", &op_char, &sq_entry.cmd_id, &sq_entry.lba, sq_entry.data);
                sq_entry.opcode = NVME_OP_WRITE;
            }
            else if (host_cmd_buffer[0] == 'R') {
                sscanf(host_cmd_buffer, "%c,%lu,%lu", &op_char, &sq_entry.cmd_id, &sq_entry.lba);
                sq_entry.opcode = NVME_OP_READ;
                memset(sq_entry.data, 0, sizeof(sq_entry.data));
            } else if (host_cmd_buffer[0] == 'S') {
                sscanf(host_cmd_buffer, "%c,%lu", &op_char, &sq_entry.cmd_id);
                sq_entry.opcode = NVME_OP_SAVE;
                sq_entry.lba = 0;
                memset(sq_entry.data, 0, sizeof(sq_entry.data));
            }

            // --- 將 Struct 推入 Submission Queue ---
            osStatus_t status = osMessageQueuePut(SQ_QueueHandle, &sq_entry, 0, 10);
			if (status == osOK) {
				// 🚀 透視眼：偷看目前 Queue 裡面有幾個包裹 (等於 Semaphore 的計數值)
				uint32_t count = osMessageQueueGetCount(SQ_QueueHandle);
//				printf("[Task A] Semaphore/Count value = %lu\r\n", count);
			}

            if (status == osOK) {
                printf("[Task A] Push to SQ -> CMD:%lu, OP:%d, LBA:%lu\r\n",
                        sq_entry.cmd_id, sq_entry.opcode, sq_entry.lba);
            } else {
                printf("[Error] SQ is FULL! Task B is too slow.\r\n");
            }

            // --- 處理完畢，重置狀態並重新張開中斷的耳朵 ---
            cmd_idx = 0;
            cmd_ready = 0;
            HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
        }
        else {
            // 安心睡覺，交出 CPU
            osDelay(5);
        }
    }
}

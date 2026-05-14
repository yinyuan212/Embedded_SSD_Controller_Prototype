/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "cmsis_os.h"
#include "usb_host.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "nand_flash.h"
#include "ftl_mapping.h"
#include "garbage_collect.h"
#include "nvme_hif.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart2;

/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* USER CODE BEGIN PV */
uint8_t flash_id_buffer[5] = {0}; // 用來裝 NAND 晶片回傳的 ID
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART2_UART_Init(void);
void StartDefaultTask(void *argument);

/* USER CODE BEGIN PFP */
void Test_Read_W25N_ID(void);

// --- 巨集定義，方便控制 CS 腳位 ---
#define NAND_CS_LOW()  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET)
#define NAND_CS_HIGH() HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET)

void NAND_Unlock_All(void) {
    // 指令 0x1F (寫入狀態暫存器) + 暫存器位址 0xA0 (SR1) + 資料 0x00 (全解鎖)
    uint8_t cmd[3] = {0x1F, 0xA0, 0x00};

    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd, 3, HAL_MAX_DELAY);
    NAND_CS_HIGH();
}

// 1. 等待晶片忙碌結束 (最重要！)
void NAND_Wait_Ready(void) {
    uint8_t cmd[2] = {0x0F, 0xC0}; // 讀取狀態暫存器 3 (Status Register 3)
    uint8_t status = 0xFF;

    do {
        NAND_CS_LOW();
        HAL_SPI_Transmit(&hspi1, cmd, 2, HAL_MAX_DELAY);
        HAL_SPI_Receive(&hspi1, &status, 1, HAL_MAX_DELAY);
        NAND_CS_HIGH();
    } while ((status & 0x01) == 0x01); // 檢查最低位元 (BUSY Bit)，如果是 1 代表還在忙
}

// 2. 開啟寫入權限 (每次 Erase 或 Program 前都要呼叫)
void NAND_Write_Enable(void) {
    uint8_t cmd = 0x06;
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, &cmd, 1, HAL_MAX_DELAY);
    NAND_CS_HIGH();
}

// 3. 區塊抹除 (Block Erase) - 寫入前必須先抹除！
void NAND_Block_Erase(uint16_t page_addr) {
    NAND_Write_Enable(); // 解鎖

    // 指令 0xD8 + 8-bit Dummy (0x00) + 16-bit Page 位址
    uint8_t cmd[4] = {0xD8, 0x00, (uint8_t)(page_addr >> 8), (uint8_t)(page_addr & 0xFF)};

    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd, 4, HAL_MAX_DELAY);
    NAND_CS_HIGH();

    NAND_Wait_Ready(); // 等待抹除完成 (可能需要幾毫秒)
}

// 4. 寫入資料 (Page Program)
void NAND_Page_Program(uint16_t page_addr, uint8_t *data, uint16_t len) {
    NAND_Write_Enable(); // 解鎖

    // --- 階段 A：把資料推入晶片內部的 Buffer ---
    // 指令 0x02 + 16-bit Column 位址 (這裡從 0x0000 開始寫)
    uint8_t cmd_load[3] = {0x02, 0x00, 0x00};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_load, 3, HAL_MAX_DELAY);
    HAL_SPI_Transmit(&hspi1, data, len, HAL_MAX_DELAY); // 傳送真實資料
    NAND_CS_HIGH();

    // --- 階段 B：命令晶片把 Buffer 的資料燒進 Flash 陣列 ---
    // 指令 0x10 + 8-bit Dummy (0x00) + 16-bit Page 位址
    uint8_t cmd_exec[4] = {0x10, 0x00, (uint8_t)(page_addr >> 8), (uint8_t)(page_addr & 0xFF)};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_exec, 4, HAL_MAX_DELAY);
    NAND_CS_HIGH();

    NAND_Wait_Ready(); // 等待燒錄完成
}

// 5. 讀取資料 (Page Read)
void NAND_Page_Read(uint16_t page_addr, uint8_t *buffer, uint16_t len) {
    // --- 階段 A：命令晶片把資料從陣列抽到 Buffer ---
    // 指令 0x13 + 8-bit Dummy (0x00) + 16-bit Page 位址
    uint8_t cmd_read[4] = {0x13, 0x00, (uint8_t)(page_addr >> 8), (uint8_t)(page_addr & 0xFF)};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_read, 4, HAL_MAX_DELAY);
    NAND_CS_HIGH();

    NAND_Wait_Ready(); // 等待資料抽取完成

    // --- 階段 B：把資料從 Buffer 讀回 STM32 ---
    // 指令 0x03 + 16-bit Column 位址 (0x0000) + 8-bit Dummy (0x00)
    uint8_t cmd_get[4] = {0x03, 0x00, 0x00, 0x00};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_get, 4, HAL_MAX_DELAY);
    HAL_SPI_Receive(&hspi1, buffer, len, HAL_MAX_DELAY); // 接收真實資料
    NAND_CS_HIGH();
}
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
extern uint8_t global_write_buffer[];
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_SPI1_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
//  Test_Read_W25N_ID();
  uint16_t target_page = 0x0000; // 我們拿第 0 頁來開刀

  // 準備要寫入的資料
//  uint8_t write_buf[64] = "Hello NAND! This is a test from STM32.";
  // 準備用來接收的空白 Buffer
  uint8_t read_buf[64] = {0};

  printf("\r\n--- 測試開始 ---\r\n");
  NAND_Unlock_All();

//  // 1. 抹除區塊 (這一步絕對不能省)
//  printf("1. Erasing Block 0...\r\n");
//  NAND_Block_Erase(target_page);
//
//  // 2. 寫入資料
//  printf("2. Programming Page 0...\r\n");
//  NAND_Page_Program(target_page, write_buf, 64);

  // 3. 讀取資料
  printf("3. Reading Page 0...\r\n");
  NAND_Page_Read(target_page, read_buf, 64);

  // 4. 印出結果驗證
  printf("Read Data: %s\r\n", read_buf);
  printf("--- end ---\r\n");
  // 1. 直接硬體強制開啟 USART2 中斷，優先權設 5 (配合 FreeRTOS)
//    HAL_NVIC_SetPriority(USART2_IRQn, 5, 0);
//    HAL_NVIC_EnableIRQ(USART2_IRQn);
//
//
//    printf("\r\n=== NVMe SSD Controller Booting ===\r\n");
//
//    // 1. 初始化底層 Flash、FTL Mapping Table 以及 GC 模組
//    nand_init();
//    ftl_init();
//    gc_init();
//
//    // 2. 初始化 NVMe 的 SQ 與 CQ
//    NVMe_Init();
//
//    // 3. 模擬電腦 (Host) 瞬間下達多筆讀寫指令
//    printf("[HOST] Sending async commands to Submission Queue...\r\n");

    // 這裡我們只先塞 5 個指令測試 (注意：不要超過 QUEUE_DEPTH，否則 Queue 會滿)
//    for (int i = 0; i < 5; i++) {
//        NVMe_SQ_Entry cmd;
//        cmd.cmd_id = 1000 + i; // 指令編號
//        cmd.opcode = 0x02;     // 0x02 代表寫入 (Write)
//        cmd.lba = i * 2;       // 邏輯位址 (LBA 0, 2, 4, 6, 8)
//        cmd.length = NAND_BYTES_PER_PAGE;
//
//        // 瞬間推進 SQ
//        if (Host_Push_SQ(cmd)) {
//            printf("[HOST] Pushed CMD_ID: %lu, LBA: %lu to SQ\r\n", cmd.cmd_id, cmd.lba);
//        } else {
//            printf("[HOST] SQ is FULL! Cannot push CMD_ID: %lu\r\n", cmd.cmd_id);
//        }
//    }
//
//    printf("[HOST] All commands pushed! OS Kernel Starting...\r\n\n");
  /* USER CODE END 2 */

  /* Init scheduler */
  osKernelInitialize();

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
    /* add threads, ... */
    // 1. 宣告定義在 nvme_hif.c 中的任務函數
    extern void NVMe_WorkerTask(void *argument);   // 👈 就是這行不見了！

    // 2. 設定 NVMe_WorkerTask 的屬性 (給大一點的 Stack Size 以免 FTL 寫入時當機)
    const osThreadAttr_t nvmeTask_attributes = {
      .name = "nvmeTask",
      .stack_size = 512 * 4,
      .priority = (osPriority_t) osPriorityNormal,
    };

    // 3. 創建並啟動 SSD 核心任務
    osThreadNew(NVMe_WorkerTask, NULL, &nvmeTask_attributes);
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

  /* Start scheduler */
  osKernelStart();

  /* We should never get here as control is now taken by the scheduler */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_128;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(CS_I2C_SPI_GPIO_Port, CS_I2C_SPI_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(OTG_FS_PowerSwitchOn_GPIO_Port, OTG_FS_PowerSwitchOn_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOD, LD4_Pin|LD3_Pin|LD5_Pin|LD6_Pin
                          |Audio_RST_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : CS_I2C_SPI_Pin */
  GPIO_InitStruct.Pin = CS_I2C_SPI_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(CS_I2C_SPI_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : OTG_FS_PowerSwitchOn_Pin */
  GPIO_InitStruct.Pin = OTG_FS_PowerSwitchOn_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(OTG_FS_PowerSwitchOn_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : PDM_OUT_Pin */
  GPIO_InitStruct.Pin = PDM_OUT_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.Alternate = GPIO_AF5_SPI2;
  HAL_GPIO_Init(PDM_OUT_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_EVT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : PA4 */
  GPIO_InitStruct.Pin = GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : BOOT1_Pin */
  GPIO_InitStruct.Pin = BOOT1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(BOOT1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : CLK_IN_Pin */
  GPIO_InitStruct.Pin = CLK_IN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.Alternate = GPIO_AF5_SPI2;
  HAL_GPIO_Init(CLK_IN_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : LD4_Pin LD3_Pin LD5_Pin LD6_Pin
                           Audio_RST_Pin */
  GPIO_InitStruct.Pin = LD4_Pin|LD3_Pin|LD5_Pin|LD6_Pin
                          |Audio_RST_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pins : I2S3_MCK_Pin I2S3_SCK_Pin I2S3_SD_Pin */
  GPIO_InitStruct.Pin = I2S3_MCK_Pin|I2S3_SCK_Pin|I2S3_SD_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.Alternate = GPIO_AF6_SPI3;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : OTG_FS_OverCurrent_Pin */
  GPIO_InitStruct.Pin = OTG_FS_OverCurrent_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(OTG_FS_OverCurrent_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : Audio_SCL_Pin Audio_SDA_Pin */
  GPIO_InitStruct.Pin = Audio_SCL_Pin|Audio_SDA_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : MEMS_INT2_Pin */
  GPIO_InitStruct.Pin = MEMS_INT2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_EVT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(MEMS_INT2_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
#ifdef __GNUC__
#define PUTCHAR_PROTOTYPE int __io_putchar(int ch)
#else
#define PUTCHAR_PROTOTYPE int fputc(int ch, FILE *f)
#endif

PUTCHAR_PROTOTYPE
{
    // 將 printf 的字元透過 UART2 傳送出去
    HAL_UART_Transmit(&huart2, (uint8_t *)&ch, 1, HAL_MAX_DELAY);
    return ch;
}

// --- 改良版：接收中斷 (過濾掉干擾字元) ---
#define UART_BUF_SIZE 128
uint8_t rx_byte;
char host_cmd_buffer[UART_BUF_SIZE];
volatile uint8_t cmd_idx = 0;
volatile uint8_t cmd_ready = 0;

// --- 新增：錯誤重生機制 ---
// 當發生 Overrun 或干擾時，強制清除錯誤並重新張開耳朵
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == USART2) {
        // 清除硬體錯誤旗標
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);

        // 重新啟動中斷接收！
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

extern SPI_HandleTypeDef hspi1;

void Test_Read_W25N_ID(void) {
    uint8_t reset_cmd = 0xFF; // W25N Device Reset 指令
    uint8_t tx_cmd[5] = {0x9F, 0x00, 0x00, 0x00, 0x00};

    // --- 階段 1：強制硬體重置 (Device Reset) ---
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    HAL_SPI_Transmit(&hspi1, &reset_cmd, 1, HAL_MAX_DELAY);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);

    // 給 NAND Flash 1000 毫秒的時間重置內部狀態機 (極度重要)
    HAL_Delay(1000);

    // --- 階段 2：讀取 JEDEC ID ---
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    HAL_SPI_TransmitReceive(&hspi1, tx_cmd, flash_id_buffer, 5, HAL_MAX_DELAY);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);

    printf("W25N ID: ");
    for(int i = 0; i < 5; i++) {
        printf("%02X ", flash_id_buffer[i]);
    }
    printf("\r\n");
}
/* USER CODE END 4 */

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* init code for USB_HOST */
  MX_USB_HOST_Init();
  /* USER CODE BEGIN 5 */
  printf("NVMe Controller Ready. Waiting for Host commands...\r\n");

      // 啟動第一次 UART 接收中斷
      HAL_UART_Receive_IT(&huart2, &rx_byte, 1);

      for(;;) {
          // 檢查是否有來自 Python 的完整指令
          if (cmd_ready == 1) {
              NVMe_SQ_Entry new_cmd = {0};
              char cmd_type;
              char payload[64] = {0};

              // 解析字串: "W,100,10,Data" 或 "R,101,10"
              if (host_cmd_buffer[0] == 'W') {
                  sscanf(host_cmd_buffer, "%c,%lu,%lu,%63s", &cmd_type, &new_cmd.cmd_id, &new_cmd.lba, payload);
                  new_cmd.opcode = 0x02; // Write

                  // 【重要】你需要一個全域或獨立的 Buffer 來暫存寫入的 Payload，供 FTL 使用
                  // 這裡簡化處理，實際建議將 payload 指標放入 SQ_Entry 中
                  strcpy((char*)global_write_buffer, payload);
              }
              else if (host_cmd_buffer[0] == 'R') {
                  sscanf(host_cmd_buffer, "%c,%lu,%lu", &cmd_type, &new_cmd.cmd_id, &new_cmd.lba);
                  new_cmd.opcode = 0x01; // Read
              }

              // 將解析好的結構體推入 Submission Queue
              if (Host_Push_SQ(new_cmd)) {
                  // 推送成功
              }

              // 清理狀態，重新開啟 UART 接收
              cmd_idx = 0;
              memset(host_cmd_buffer, 0, UART_BUF_SIZE);
              cmd_ready = 0;
              HAL_UART_Receive_IT(&huart2, &rx_byte, 1);
          }

          osDelay(10); // 讓出 CPU
      }
  /* USER CODE END 5 */
}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM6 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM6)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */

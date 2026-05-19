#include "nand_flash.h"
#include "main.h" // 為了使用 HAL 庫與 GPIO 定義

// 引入 main.c 宣告的實體硬體變數
extern SPI_HandleTypeDef hspi1;

// 封裝 CS 腳位控制，不對外公開
#define NAND_CS_LOW()  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET)
#define NAND_CS_HIGH() HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET)

void NAND_Init(void) {
    // 預留未來硬體初始化或 Reset 邏輯位置
    NAND_Unlock_All();
}

void NAND_Unlock_All(void) {
    uint8_t cmd[3] = {0x1F, 0xA0, 0x00};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd, 3, HAL_MAX_DELAY);
    NAND_CS_HIGH();
}

void NAND_Wait_Ready(void) {
    uint8_t cmd[2] = {0x0F, 0xC0};
    uint8_t status = 0xFF;
    do {
        NAND_CS_LOW();
        HAL_SPI_Transmit(&hspi1, cmd, 2, HAL_MAX_DELAY);
        HAL_SPI_Receive(&hspi1, &status, 1, HAL_MAX_DELAY);
        NAND_CS_HIGH();
    } while ((status & 0x01) == 0x01); // 檢查 BUSY 位元
}

void NAND_Write_Enable(void) {
    uint8_t cmd = 0x06;
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, &cmd, 1, HAL_MAX_DELAY);
    NAND_CS_HIGH();
}

void NAND_Block_Erase(uint16_t page_addr) {
    NAND_Write_Enable();
    uint8_t cmd[4] = {0xD8, 0x00, (uint8_t)(page_addr >> 8), (uint8_t)(page_addr & 0xFF)};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd, 4, HAL_MAX_DELAY);
    NAND_CS_HIGH();
    NAND_Wait_Ready();
}

void NAND_Page_Program(uint16_t page_addr, uint8_t *data, uint16_t len) {
    NAND_Write_Enable();
    uint8_t cmd_load[3] = {0x02, 0x00, 0x00};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_load, 3, HAL_MAX_DELAY);
    HAL_SPI_Transmit(&hspi1, data, len, HAL_MAX_DELAY);
    NAND_CS_HIGH();

    uint8_t cmd_exec[4] = {0x10, 0x00, (uint8_t)(page_addr >> 8), (uint8_t)(page_addr & 0xFF)};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_exec, 4, HAL_MAX_DELAY);
    NAND_CS_HIGH();
    NAND_Wait_Ready();
}

void NAND_Page_Read(uint16_t page_addr, uint8_t *buffer, uint16_t len) {
    uint8_t cmd_read[4] = {0x13, 0x00, (uint8_t)(page_addr >> 8), (uint8_t)(page_addr & 0xFF)};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_read, 4, HAL_MAX_DELAY);
    NAND_CS_HIGH();
    NAND_Wait_Ready();

    uint8_t cmd_get[4] = {0x03, 0x00, 0x00, 0x00};
    NAND_CS_LOW();
    HAL_SPI_Transmit(&hspi1, cmd_get, 4, HAL_MAX_DELAY);
    HAL_SPI_Receive(&hspi1, buffer, len, HAL_MAX_DELAY);
    NAND_CS_HIGH();
}

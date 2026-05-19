#ifndef NAND_FLASH_H
#define NAND_FLASH_H

#include <stdint.h>

typedef enum {
    NAND_SUCCESS = 0,
    NAND_ERR_OUT_OF_BOUNDS,
    NAND_ERR_NO_FREE_BLOCKS,
    NAND_ERR_PROGRAM_FAIL,
    NAND_ERR_READ_FAIL
} NandStatus;

// 僅公開硬體操作的必備介面
void NAND_Init(void);
void NAND_Unlock_All(void);
void NAND_Wait_Ready(void);
void NAND_Write_Enable(void);
void NAND_Block_Erase(uint16_t page_addr);
void NAND_Page_Program(uint16_t page_addr, uint8_t *data, uint16_t len);
void NAND_Page_Read(uint16_t page_addr, uint8_t *buffer, uint16_t len);

#endif /* NAND_FLASH_H */

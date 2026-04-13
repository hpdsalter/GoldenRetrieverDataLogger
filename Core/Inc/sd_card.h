#ifndef SD_CARD_H
#define SD_CARD_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

#define SD_CMD0   0   /* GO_IDLE_STATE */
#define SD_CMD1   1   /* SEND_OP_COND */
#define SD_CMD8   8   /* SEND_IF_COND */
#define SD_CMD9   9   /* SEND_CSD */
#define SD_CMD12  12  /* STOP_TRANSMISSION */
#define SD_CMD16  16  /* SET_BLOCKLEN */
#define SD_CMD17  17  /* READ_SINGLE_BLOCK */
#define SD_CMD24  24  /* WRITE_SINGLE_BLOCK */
#define SD_CMD55  55  /* APP_CMD */
#define SD_CMD58  58  /* READ_OCR */
#define SD_ACMD41 41  /* SD_SEND_OP_COND */

typedef struct {
    SPI_HandleTypeDef *hspi;
    GPIO_TypeDef *cs_port;
    uint16_t cs_pin;
    uint8_t card_type;   /* 0=unknown, 1=SDv1, 2=SDv2, 3=SDHC */
} SD_Handle;

uint8_t SD_Init(SD_Handle *sd);
uint8_t SD_ReadBlock(SD_Handle *sd, uint32_t sector, uint8_t *buf);
uint8_t SD_WriteBlock(SD_Handle *sd, uint32_t sector, const uint8_t *buf);
uint8_t SD_GetSectorCount(SD_Handle *sd, uint32_t *count);

#endif

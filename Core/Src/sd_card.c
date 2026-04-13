#include "sd_card.h"
#include <string.h>

#define SD_TIMEOUT  200   /* ms */
#define SD_DUMMY    0xFF

static void CS_Low(SD_Handle *sd)  { HAL_GPIO_WritePin(sd->cs_port, sd->cs_pin, GPIO_PIN_RESET); }
static void CS_High(SD_Handle *sd) { HAL_GPIO_WritePin(sd->cs_port, sd->cs_pin, GPIO_PIN_SET); }

static uint8_t SPI_TxRx(SD_Handle *sd, uint8_t data)
{
    uint8_t rx;
    HAL_SPI_TransmitReceive(sd->hspi, &data, &rx, 1, 10);
    return rx;
}

static void SPI_TxMulti(SD_Handle *sd, const uint8_t *buf, uint16_t len)
{
    HAL_SPI_Transmit(sd->hspi, (uint8_t *)buf, len, 100);
}

static void SPI_RxMulti(SD_Handle *sd, uint8_t *buf, uint16_t len)
{
    memset(buf, 0xFF, len);
    HAL_SPI_TransmitReceive(sd->hspi, buf, buf, len, 100);
}

static uint8_t SD_SendCmd(SD_Handle *sd, uint8_t cmd, uint32_t arg)
{
    uint8_t crc = 0xFF;
    if (cmd == SD_CMD0) crc = 0x95;   /* valid CRC for CMD0 */
    if (cmd == SD_CMD8) crc = 0x87;   /* valid CRC for CMD8(0x1AA) */

    /* Wait for card ready */
    uint32_t start = HAL_GetTick();
    while (SPI_TxRx(sd, SD_DUMMY) != 0xFF) {
        if (HAL_GetTick() - start > SD_TIMEOUT) return 0xFF;
    }

    SPI_TxRx(sd, 0x40 | cmd);
    SPI_TxRx(sd, (arg >> 24) & 0xFF);
    SPI_TxRx(sd, (arg >> 16) & 0xFF);
    SPI_TxRx(sd, (arg >> 8) & 0xFF);
    SPI_TxRx(sd, arg & 0xFF);
    SPI_TxRx(sd, crc);

    /* Wait for response (R1: bit 7 = 0) */
    uint8_t resp;
    for (int i = 0; i < 10; i++) {
        resp = SPI_TxRx(sd, SD_DUMMY);
        if (!(resp & 0x80)) break;
    }
    return resp;
}

uint8_t SD_Init(SD_Handle *sd)
{
    sd->card_type = 0;

    /* Power up: CS high, send 80+ clocks */
    CS_High(sd);
    for (int i = 0; i < 10; i++)
        SPI_TxRx(sd, SD_DUMMY);

    /* CMD0: enter SPI mode */
    CS_Low(sd);
    uint8_t r = SD_SendCmd(sd, SD_CMD0, 0);
    CS_High(sd);
    SPI_TxRx(sd, SD_DUMMY);
    if (r != 0x01) return 1;

    /* CMD8: check SDv2 */
    CS_Low(sd);
    r = SD_SendCmd(sd, SD_CMD8, 0x000001AA);
    if (r == 0x01) {
        /* SDv2 card */
        uint8_t ocr[4];
        for (int i = 0; i < 4; i++)
            ocr[i] = SPI_TxRx(sd, SD_DUMMY);
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);

        if (ocr[2] != 0x01 || ocr[3] != 0xAA) return 2;

        /* ACMD41 with HCS bit */
        uint32_t start = HAL_GetTick();
        do {
            CS_Low(sd);
            SD_SendCmd(sd, SD_CMD55, 0);
            CS_High(sd);
            SPI_TxRx(sd, SD_DUMMY);

            CS_Low(sd);
            r = SD_SendCmd(sd, SD_ACMD41, 0x40000000);
            CS_High(sd);
            SPI_TxRx(sd, SD_DUMMY);

            if (HAL_GetTick() - start > 2000) return 3;
        } while (r != 0x00);

        /* CMD58: read OCR for CCS bit */
        CS_Low(sd);
        r = SD_SendCmd(sd, SD_CMD58, 0);
        for (int i = 0; i < 4; i++)
            ocr[i] = SPI_TxRx(sd, SD_DUMMY);
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);

        sd->card_type = (ocr[0] & 0x40) ? 3 : 2;  /* SDHC=3, SDv2=2 */
    } else {
        /* SDv1 or MMC */
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);

        uint32_t start = HAL_GetTick();
        do {
            CS_Low(sd);
            SD_SendCmd(sd, SD_CMD55, 0);
            CS_High(sd);
            SPI_TxRx(sd, SD_DUMMY);

            CS_Low(sd);
            r = SD_SendCmd(sd, SD_ACMD41, 0);
            CS_High(sd);
            SPI_TxRx(sd, SD_DUMMY);

            if (HAL_GetTick() - start > 2000) return 4;
        } while (r != 0x00);

        sd->card_type = 1;  /* SDv1 */

        /* Set block size to 512 */
        CS_Low(sd);
        SD_SendCmd(sd, SD_CMD16, 512);
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);
    }

    /* Non-SDHC: set block size to 512 */
    if (sd->card_type == 2) {
        CS_Low(sd);
        SD_SendCmd(sd, SD_CMD16, 512);
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);
    }

    return 0;
}

uint8_t SD_ReadBlock(SD_Handle *sd, uint32_t sector, uint8_t *buf)
{
    /* SDv1/v2 use byte addressing; SDHC uses block addressing */
    uint32_t addr = (sd->card_type == 3) ? sector : sector * 512;

    CS_Low(sd);
    uint8_t r = SD_SendCmd(sd, SD_CMD17, addr);
    if (r != 0x00) {
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);
        return 1;
    }

    /* Wait for data token 0xFE */
    uint32_t start = HAL_GetTick();
    while (SPI_TxRx(sd, SD_DUMMY) != 0xFE) {
        if (HAL_GetTick() - start > SD_TIMEOUT) {
            CS_High(sd);
            SPI_TxRx(sd, SD_DUMMY);
            return 2;
        }
    }

    SPI_RxMulti(sd, buf, 512);
    SPI_TxRx(sd, SD_DUMMY);  /* discard CRC */
    SPI_TxRx(sd, SD_DUMMY);

    CS_High(sd);
    SPI_TxRx(sd, SD_DUMMY);
    return 0;
}

uint8_t SD_WriteBlock(SD_Handle *sd, uint32_t sector, const uint8_t *buf)
{
    uint32_t addr = (sd->card_type == 3) ? sector : sector * 512;

    CS_Low(sd);
    uint8_t r = SD_SendCmd(sd, SD_CMD24, addr);
    if (r != 0x00) {
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);
        return 1;
    }

    SPI_TxRx(sd, SD_DUMMY);   /* gap byte */
    SPI_TxRx(sd, 0xFE);       /* data token */
    SPI_TxMulti(sd, buf, 512);
    SPI_TxRx(sd, SD_DUMMY);   /* dummy CRC */
    SPI_TxRx(sd, SD_DUMMY);

    /* Check data response */
    r = SPI_TxRx(sd, SD_DUMMY);
    if ((r & 0x1F) != 0x05) {
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);
        return 2;
    }

    /* Wait for write to complete */
    uint32_t start = HAL_GetTick();
    while (SPI_TxRx(sd, SD_DUMMY) == 0x00) {
        if (HAL_GetTick() - start > 500) {
            CS_High(sd);
            SPI_TxRx(sd, SD_DUMMY);
            return 3;
        }
    }

    CS_High(sd);
    SPI_TxRx(sd, SD_DUMMY);
    return 0;
}

uint8_t SD_GetSectorCount(SD_Handle *sd, uint32_t *count)
{
    CS_Low(sd);
    uint8_t r = SD_SendCmd(sd, SD_CMD9, 0);
    if (r != 0x00) {
        CS_High(sd);
        SPI_TxRx(sd, SD_DUMMY);
        return 1;
    }

    /* Wait for data token */
    uint32_t start = HAL_GetTick();
    while (SPI_TxRx(sd, SD_DUMMY) != 0xFE) {
        if (HAL_GetTick() - start > SD_TIMEOUT) {
            CS_High(sd);
            return 2;
        }
    }

    uint8_t csd[16];
    SPI_RxMulti(sd, csd, 16);
    SPI_TxRx(sd, SD_DUMMY);
    SPI_TxRx(sd, SD_DUMMY);
    CS_High(sd);
    SPI_TxRx(sd, SD_DUMMY);

    if ((csd[0] >> 6) == 1) {
        /* CSD v2 (SDHC) */
        uint32_t c_size = ((uint32_t)(csd[7] & 0x3F) << 16)
                        | ((uint32_t)csd[8] << 8)
                        | csd[9];
        *count = (c_size + 1) * 1024;
    } else {
        /* CSD v1 */
        uint32_t c_size = ((uint32_t)(csd[6] & 0x03) << 10)
                        | ((uint32_t)csd[7] << 2)
                        | (csd[8] >> 6);
        uint8_t c_size_mult = ((csd[9] & 0x03) << 1) | (csd[10] >> 7);
        uint8_t read_bl_len = csd[5] & 0x0F;
        *count = (c_size + 1) << (c_size_mult + 2 + read_bl_len - 9);
    }
    return 0;
}

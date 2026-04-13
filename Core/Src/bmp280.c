#include "bmp280.h"
#include <math.h>

/* Sea-level pressure in Pa for altitude calculation */
#define SEA_LEVEL_PA 101325.0f

HAL_StatusTypeDef BMP280_Init(I2C_HandleTypeDef *hi2c, BMP280_Calib *calib)
{
    HAL_StatusTypeDef ret;
    uint8_t val;

    /* Check chip ID (should be 0x58) */
    ret = HAL_I2C_Mem_Read(hi2c, BMP280_ADDR, BMP280_REG_ID,
                           I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    /* Accept BMP280 (0x58) and BME280 (0x60) */
    if (ret != HAL_OK)
        return HAL_ERROR;
    if (val != 0x58 && val != 0x60)
        return HAL_ERROR;

    /* Soft reset */
    val = 0xB6;
    ret = HAL_I2C_Mem_Write(hi2c, BMP280_ADDR, BMP280_REG_RESET,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    if (ret != HAL_OK) return ret;
    HAL_Delay(10);

    /* Read calibration data (26 bytes starting at 0x88) */
    uint8_t cal[26];
    ret = HAL_I2C_Mem_Read(hi2c, BMP280_ADDR, BMP280_REG_CALIB,
                           I2C_MEMADD_SIZE_8BIT, cal, 26, 100);
    if (ret != HAL_OK) return ret;

    calib->dig_T1 = (uint16_t)(cal[1]  << 8 | cal[0]);
    calib->dig_T2 = (int16_t) (cal[3]  << 8 | cal[2]);
    calib->dig_T3 = (int16_t) (cal[5]  << 8 | cal[4]);
    calib->dig_P1 = (uint16_t)(cal[7]  << 8 | cal[6]);
    calib->dig_P2 = (int16_t) (cal[9]  << 8 | cal[8]);
    calib->dig_P3 = (int16_t) (cal[11] << 8 | cal[10]);
    calib->dig_P4 = (int16_t) (cal[13] << 8 | cal[12]);
    calib->dig_P5 = (int16_t) (cal[15] << 8 | cal[14]);
    calib->dig_P6 = (int16_t) (cal[17] << 8 | cal[16]);
    calib->dig_P7 = (int16_t) (cal[19] << 8 | cal[18]);
    calib->dig_P8 = (int16_t) (cal[21] << 8 | cal[20]);
    calib->dig_P9 = (int16_t) (cal[23] << 8 | cal[22]);

    /* Config: standby 62.5ms, IIR filter coeff 4 */
    val = (0x01 << 5) | (0x02 << 2);  /* t_sb=62.5ms, filter=x4 */
    ret = HAL_I2C_Mem_Write(hi2c, BMP280_ADDR, BMP280_REG_CONFIG,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    if (ret != HAL_OK) return ret;

    /* ctrl_meas: temp oversampling x2, press oversampling x16, normal mode */
    val = (0x02 << 5) | (0x05 << 2) | 0x03;
    ret = HAL_I2C_Mem_Write(hi2c, BMP280_ADDR, BMP280_REG_CTRL_MEAS,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    return ret;
}

/* Bosch compensation formulas (from BMP280 datasheet) */
static int32_t BMP280_CompensateTemp(BMP280_Calib *calib, int32_t adc_T)
{
    int32_t var1 = ((((adc_T >> 3) - ((int32_t)calib->dig_T1 << 1)))
                    * ((int32_t)calib->dig_T2)) >> 11;
    int32_t var2 = (((((adc_T >> 4) - ((int32_t)calib->dig_T1))
                    * ((adc_T >> 4) - ((int32_t)calib->dig_T1))) >> 12)
                    * ((int32_t)calib->dig_T3)) >> 14;
    calib->t_fine = var1 + var2;
    return (calib->t_fine * 5 + 128) >> 8;  /* returns temp in 0.01 degC */
}

static uint32_t BMP280_CompensatePress(BMP280_Calib *calib, int32_t adc_P)
{
    int64_t var1 = ((int64_t)calib->t_fine) - 128000;
    int64_t var2 = var1 * var1 * (int64_t)calib->dig_P6;
    var2 = var2 + ((var1 * (int64_t)calib->dig_P5) << 17);
    var2 = var2 + (((int64_t)calib->dig_P4) << 35);
    var1 = ((var1 * var1 * (int64_t)calib->dig_P3) >> 8)
           + ((var1 * (int64_t)calib->dig_P2) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)calib->dig_P1) >> 33;
    if (var1 == 0) return 0;

    int64_t p = 1048576 - adc_P;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)calib->dig_P9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)calib->dig_P8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)calib->dig_P7) << 4);
    return (uint32_t)p;  /* returns pressure in Pa as Q24.8 */
}

HAL_StatusTypeDef BMP280_Read(I2C_HandleTypeDef *hi2c, BMP280_Calib *calib, BMP280_Data *data)
{
    uint8_t buf[6];
    HAL_StatusTypeDef ret;

    ret = HAL_I2C_Mem_Read(hi2c, BMP280_ADDR, BMP280_REG_PRESS_MSB,
                           I2C_MEMADD_SIZE_8BIT, buf, 6, 100);
    if (ret != HAL_OK) return ret;

    int32_t adc_P = ((int32_t)buf[0] << 12) | ((int32_t)buf[1] << 4) | (buf[2] >> 4);
    int32_t adc_T = ((int32_t)buf[3] << 12) | ((int32_t)buf[4] << 4) | (buf[5] >> 4);

    int32_t temp_raw = BMP280_CompensateTemp(calib, adc_T);
    uint32_t press_raw = BMP280_CompensatePress(calib, adc_P);

    data->temperature_c = temp_raw / 100.0f;
    data->pressure_pa = press_raw / 256.0f;

    /* Hypsometric formula for altitude */
    data->altitude_m = 44330.0f * (1.0f - powf(data->pressure_pa / SEA_LEVEL_PA, 0.1903f));

    return HAL_OK;
}

#ifndef BMP280_H
#define BMP280_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

#define BMP280_ADDR          (0x76 << 1)

#define BMP280_REG_CALIB     0x88
#define BMP280_REG_ID        0xD0
#define BMP280_REG_RESET     0xE0
#define BMP280_REG_STATUS    0xF3
#define BMP280_REG_CTRL_MEAS 0xF4
#define BMP280_REG_CONFIG    0xF5
#define BMP280_REG_PRESS_MSB 0xF7

typedef struct {
    uint16_t dig_T1;
    int16_t  dig_T2, dig_T3;
    uint16_t dig_P1;
    int16_t  dig_P2, dig_P3, dig_P4, dig_P5;
    int16_t  dig_P6, dig_P7, dig_P8, dig_P9;
    int32_t  t_fine;
} BMP280_Calib;

typedef struct {
    float temperature_c;
    float pressure_pa;
    float altitude_m;
} BMP280_Data;

HAL_StatusTypeDef BMP280_Init(I2C_HandleTypeDef *hi2c, BMP280_Calib *calib);
HAL_StatusTypeDef BMP280_Read(I2C_HandleTypeDef *hi2c, BMP280_Calib *calib, BMP280_Data *data);

#endif

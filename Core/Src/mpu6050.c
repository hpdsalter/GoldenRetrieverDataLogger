#include "mpu6050.h"

#define ACCEL_SCALE  (16384.0f)  /* LSB/g for +-2g range */
#define GYRO_SCALE   (131.0f)    /* LSB/(deg/s) for +-250 deg/s range */
#define TEMP_SCALE   (340.0f)
#define TEMP_OFFSET  (36.53f)

HAL_StatusTypeDef MPU6050_Init(I2C_HandleTypeDef *hi2c)
{
    HAL_StatusTypeDef ret;
    uint8_t val;

    /* Check WHO_AM_I */
    ret = HAL_I2C_Mem_Read(hi2c, MPU6050_ADDR, MPU6050_REG_WHO_AM_I,
                           I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    /* Accept MPU-6050 (0x68), MPU-9250 (0x71), MPU-9255 (0x73), MPU-6500 (0x70) */
    if (ret != HAL_OK)
        return HAL_ERROR;
    if (val != 0x68 && val != 0x70 && val != 0x71 && val != 0x73)
        return HAL_ERROR;

    /* Wake up: clear SLEEP bit, use internal 8 MHz oscillator */
    val = 0x00;
    ret = HAL_I2C_Mem_Write(hi2c, MPU6050_ADDR, MPU6050_REG_PWR_MGMT_1,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    if (ret != HAL_OK) return ret;

    /* Sample rate divider: 1 kHz / (1+9) = 100 Hz */
    val = 9;
    ret = HAL_I2C_Mem_Write(hi2c, MPU6050_ADDR, MPU6050_REG_SMPLRT_DIV,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    if (ret != HAL_OK) return ret;

    /* DLPF config: bandwidth ~44 Hz */
    val = 0x03;
    ret = HAL_I2C_Mem_Write(hi2c, MPU6050_ADDR, MPU6050_REG_CONFIG,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    if (ret != HAL_OK) return ret;

    /* Gyro: +-250 deg/s */
    val = 0x00;
    ret = HAL_I2C_Mem_Write(hi2c, MPU6050_ADDR, MPU6050_REG_GYRO_CONFIG,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    if (ret != HAL_OK) return ret;

    /* Accel: +-2g */
    val = 0x00;
    ret = HAL_I2C_Mem_Write(hi2c, MPU6050_ADDR, MPU6050_REG_ACCEL_CONFIG,
                            I2C_MEMADD_SIZE_8BIT, &val, 1, 100);
    return ret;
}

HAL_StatusTypeDef MPU6050_Read(I2C_HandleTypeDef *hi2c, MPU6050_Data *data)
{
    uint8_t buf[14];
    HAL_StatusTypeDef ret;

    ret = HAL_I2C_Mem_Read(hi2c, MPU6050_ADDR, MPU6050_REG_ACCEL_XOUT_H,
                           I2C_MEMADD_SIZE_8BIT, buf, 14, 100);
    if (ret != HAL_OK) return ret;

    int16_t raw_ax = (int16_t)(buf[0]  << 8 | buf[1]);
    int16_t raw_ay = (int16_t)(buf[2]  << 8 | buf[3]);
    int16_t raw_az = (int16_t)(buf[4]  << 8 | buf[5]);
    int16_t raw_t  = (int16_t)(buf[6]  << 8 | buf[7]);
    int16_t raw_gx = (int16_t)(buf[8]  << 8 | buf[9]);
    int16_t raw_gy = (int16_t)(buf[10] << 8 | buf[11]);
    int16_t raw_gz = (int16_t)(buf[12] << 8 | buf[13]);

    data->ax = raw_ax / ACCEL_SCALE;
    data->ay = raw_ay / ACCEL_SCALE;
    data->az = raw_az / ACCEL_SCALE;
    data->gx = raw_gx / GYRO_SCALE;
    data->gy = raw_gy / GYRO_SCALE;
    data->gz = raw_gz / GYRO_SCALE;
    data->temp_c = raw_t / TEMP_SCALE + TEMP_OFFSET;

    return HAL_OK;
}

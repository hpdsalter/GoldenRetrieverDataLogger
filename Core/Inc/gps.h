#ifndef GPS_H
#define GPS_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

#define GPS_DMA_BUF_SIZE  512
#define GPS_LINE_BUF_SIZE 128

typedef struct {
    float latitude;       /* decimal degrees, + = N */
    float longitude;      /* decimal degrees, + = E */
    float speed_knots;
    float altitude_m;
    float course_deg;
    uint8_t hour, minute, second;
    uint8_t day, month, year;
    uint8_t satellites;
    bool fix_valid;
    bool data_ready;
} GPS_Data;

typedef struct {
    uint8_t dma_buf[GPS_DMA_BUF_SIZE];
    char line_buf[GPS_LINE_BUF_SIZE];
    uint16_t line_pos;
    uint16_t last_ndtr;
} GPS_Handle;

void GPS_Init(GPS_Handle *gps, UART_HandleTypeDef *huart);
void GPS_Process(GPS_Handle *gps, UART_HandleTypeDef *huart, GPS_Data *data);

#endif

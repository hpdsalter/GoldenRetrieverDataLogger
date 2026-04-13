#include "gps.h"
#include <string.h>
#include <stdlib.h>

void GPS_Init(GPS_Handle *gps, UART_HandleTypeDef *huart)
{
    memset(gps, 0, sizeof(*gps));
    gps->last_ndtr = GPS_DMA_BUF_SIZE;
    HAL_UART_Receive_DMA(huart, gps->dma_buf, GPS_DMA_BUF_SIZE);
}

/* Convert NMEA ddmm.mmmm to decimal degrees */
static float nmea_to_decimal(const char *s, char hemisphere)
{
    float raw = strtof(s, NULL);
    int deg = (int)(raw / 100);
    float min = raw - deg * 100.0f;
    float result = deg + min / 60.0f;
    if (hemisphere == 'S' || hemisphere == 'W')
        result = -result;
    return result;
}

/* Get next comma-delimited field; returns pointer past the comma */
static const char *next_field(const char *p)
{
    while (*p && *p != ',') p++;
    if (*p == ',') p++;
    return p;
}

/* Verify NMEA checksum: *XX at end */
static bool nmea_checksum_ok(const char *sentence)
{
    if (sentence[0] != '$') return false;
    uint8_t ck = 0;
    const char *p = sentence + 1;
    while (*p && *p != '*') ck ^= (uint8_t)*p++;
    if (*p != '*') return false;
    uint8_t expected = (uint8_t)strtol(p + 1, NULL, 16);
    return ck == expected;
}

/*
 * Parse $GPRMC: time,status,lat,N/S,lon,E/W,speed,course,date,...
 * Parse $GPGGA: time,lat,N/S,lon,E/W,fix,sats,hdop,alt,M,...
 */
static void parse_sentence(const char *line, GPS_Data *data)
{
    if (!nmea_checksum_ok(line))
        return;

    if (strncmp(line, "$GPRMC", 6) == 0) {
        const char *f = line + 7;   /* skip "$GPRMC," */

        /* Time: hhmmss.ss */
        if (*f != ',') {
            int t = atoi(f);
            data->hour   = t / 10000;
            data->minute = (t / 100) % 100;
            data->second = t % 100;
        }
        f = next_field(f);

        /* Status: A=valid, V=void */
        data->fix_valid = (*f == 'A');
        f = next_field(f);

        /* Latitude */
        if (*f != ',') {
            char hemi;
            const char *lat_str = f;
            f = next_field(f);
            hemi = *f;
            data->latitude = nmea_to_decimal(lat_str, hemi);
        } else {
            f = next_field(f);
        }
        f = next_field(f);

        /* Longitude */
        if (*f != ',') {
            char hemi;
            const char *lon_str = f;
            f = next_field(f);
            hemi = *f;
            data->longitude = nmea_to_decimal(lon_str, hemi);
        } else {
            f = next_field(f);
        }
        f = next_field(f);

        /* Speed in knots */
        if (*f != ',')
            data->speed_knots = strtof(f, NULL);
        f = next_field(f);

        /* Course */
        if (*f != ',')
            data->course_deg = strtof(f, NULL);
        f = next_field(f);

        /* Date: ddmmyy */
        if (*f != ',') {
            int d = atoi(f);
            data->day   = d / 10000;
            data->month = (d / 100) % 100;
            data->year  = d % 100;
        }

        data->data_ready = true;

    } else if (strncmp(line, "$GPGGA", 6) == 0) {
        const char *f = line + 7;
        f = next_field(f);  /* skip time */
        f = next_field(f);  /* skip lat */
        f = next_field(f);  /* skip N/S */
        f = next_field(f);  /* skip lon */
        f = next_field(f);  /* skip E/W */
        f = next_field(f);  /* skip fix quality */

        /* Satellites */
        if (*f != ',')
            data->satellites = atoi(f);
        f = next_field(f);

        f = next_field(f);  /* skip HDOP */

        /* Altitude */
        if (*f != ',')
            data->altitude_m = strtof(f, NULL);
    }
}

void GPS_Process(GPS_Handle *gps, UART_HandleTypeDef *huart, GPS_Data *data)
{
    uint16_t ndtr = __HAL_DMA_GET_COUNTER(huart->hdmarx);
    uint16_t head = GPS_DMA_BUF_SIZE - ndtr;
    uint16_t tail = GPS_DMA_BUF_SIZE - gps->last_ndtr;

    /* Process new bytes from circular DMA buffer */
    while (tail != head) {
        uint8_t c = gps->dma_buf[tail];
        tail = (tail + 1) % GPS_DMA_BUF_SIZE;

        if (c == '\n' || c == '\r') {
            if (gps->line_pos > 0) {
                gps->line_buf[gps->line_pos] = '\0';
                parse_sentence(gps->line_buf, data);
                gps->line_pos = 0;
            }
        } else if (gps->line_pos < GPS_LINE_BUF_SIZE - 1) {
            gps->line_buf[gps->line_pos++] = (char)c;
        }
    }

    gps->last_ndtr = ndtr;
}

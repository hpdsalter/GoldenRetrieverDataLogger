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
#include "dma.h"
#include "fatfs.h"
#include "i2c.h"
#include "spi.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "mpu6050.h"
#include "bmp280.h"
#include "gps.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define LOG_INTERVAL_MS  100   /* 10 Hz logging rate */
#define SYNC_INTERVAL_MS 2000  /* flush to SD every 2 seconds */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
static BMP280_Calib bmp_calib;
static MPU6050_Data imu;
static BMP280_Data  baro;
static GPS_Data     gps_data;
static GPS_Handle   gps;

static FATFS fs;
static FIL  logfile;
static char log_buf[256];
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static uint8_t DataLogger_Init(void);
static void DataLogger_WriteHeader(void);
static void DataLogger_LogEntry(uint32_t timestamp);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* --- Onboard LED on PC13 (active LOW) for diagnostics --- */
static void LED_Init(void)
{
  __HAL_RCC_GPIOC_CLK_ENABLE();
  GPIO_InitTypeDef gi = {0};
  gi.Pin = GPIO_PIN_13;
  gi.Mode = GPIO_MODE_OUTPUT_PP;
  gi.Pull = GPIO_NOPULL;
  gi.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &gi);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET); /* LED off */
}

static void LED_On(void)  { HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET); }
static void LED_Off(void) { HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET); }

/* Blink N times, then pause — repeats forever (does not return) */
static void LED_ErrorBlink(uint8_t count)
{
  while (1)
  {
    for (uint8_t i = 0; i < count; i++)
    {
      LED_On();  HAL_Delay(200);
      LED_Off(); HAL_Delay(200);
    }
    HAL_Delay(1000);
  }
}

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
  MX_DMA_Init();
  MX_I2C1_Init();
  MX_USART1_UART_Init();
  MX_SPI2_Init();
  MX_FATFS_Init();
  /* USER CODE BEGIN 2 */
  LED_Init();
  HAL_Delay(100);

  uint8_t init_ok = DataLogger_Init();

  uint32_t last_log  = 0;
  uint32_t last_sync = 0;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    uint32_t now = HAL_GetTick();

    /* Process incoming GPS bytes from DMA buffer */
    GPS_Process(&gps, &huart1, &gps_data);

    if (init_ok && (now - last_log >= LOG_INTERVAL_MS))
    {
      last_log = now;

      MPU6050_Read(&hi2c1, &imu);
      BMP280_Read(&hi2c1, &bmp_calib, &baro);
      DataLogger_LogEntry(now);
    }

    /* Periodic flush to ensure data survives power loss */
    if (init_ok && (now - last_sync >= SYNC_INTERVAL_MS))
    {
      last_sync = now;
      f_sync(&logfile);
    }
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
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 200;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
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
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

static uint8_t DataLogger_Init(void)
{
  /* Initialize sensors — blink error code on failure */
  if (MPU6050_Init(&hi2c1) != HAL_OK)
    LED_ErrorBlink(1);  /* 1 blink = MPU6050 fail */
  if (BMP280_Init(&hi2c1, &bmp_calib) != HAL_OK)
    LED_ErrorBlink(2);  /* 2 blinks = BMP280 fail */

  GPS_Init(&gps, &huart1);

  memset(&gps_data, 0, sizeof(gps_data));

  /* Mount SD card */
  if (f_mount(&fs, "", 1) != FR_OK)
    LED_ErrorBlink(3);  /* 3 blinks = SD mount fail */

  /* Create a unique log file: LOG_000.CSV, LOG_001.CSV, ... */
  char fname[16];
  FRESULT fr;
  uint8_t file_opened = 0;
  for (int i = 0; i < 1000; i++)
  {
    snprintf(fname, sizeof(fname), "LOG_%03d.CSV", i);
    fr = f_open(&logfile, fname, FA_CREATE_NEW | FA_WRITE);
    if (fr == FR_OK)
    {
      file_opened = 1;
      break;
    }
    if (fr != FR_EXIST)
      break;
  }
  if (!file_opened)
    LED_ErrorBlink(4);  /* 4 blinks = file open fail */

  DataLogger_WriteHeader();
  f_sync(&logfile);

  /* Success — LED solid ON */
  LED_On();
  return 1;
}

static void DataLogger_WriteHeader(void)
{
  f_puts("time_ms,ax,ay,az,gx,gy,gz,imu_temp,"
         "pressure_pa,bmp_temp,bmp_alt,"
         "lat,lon,gps_speed_kn,gps_alt,gps_sats,gps_fix\n",
         &logfile);
}

static void DataLogger_LogEntry(uint32_t timestamp)
{
  int len = snprintf(log_buf, sizeof(log_buf),
    "%lu,"                                   /* time_ms */
    "%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.1f,"   /* IMU */
    "%.1f,%.2f,%.1f,"                        /* BMP280 */
    "%.6f,%.6f,%.1f,%.1f,%u,%u\n",           /* GPS */
    (unsigned long)timestamp,
    imu.ax, imu.ay, imu.az,
    imu.gx, imu.gy, imu.gz,
    imu.temp_c,
    baro.pressure_pa, baro.temperature_c, baro.altitude_m,
    gps_data.latitude, gps_data.longitude,
    gps_data.speed_knots, gps_data.altitude_m,
    gps_data.satellites,
    gps_data.fix_valid ? 1u : 0u);

  UINT bw;
  f_write(&logfile, log_buf, len, &bw);
}

/* USER CODE END 4 */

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
#ifdef USE_FULL_ASSERT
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

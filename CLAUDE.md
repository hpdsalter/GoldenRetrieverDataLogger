# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Parafoil descent datalogger on an STM32F411CEU6 (Black Pill). Logs IMU, GPS, barometric, and altitude data to an SD card at 10 Hz during parafoil descent after drone release.

## Hardware & Peripherals

| Sensor/Module | Interface | Pins | Address/Notes |
|---|---|---|---|
| MPU6050 (IMU) | I2C1 @ 400 kHz | PB6 (SCL), PB7 (SDA) | 0x68 (AD0→GND) |
| BMP280 (Barometer) | I2C1 @ 400 kHz | PB6 (SCL), PB7 (SDA) | 0x76 (SDO→GND, CSB→3V3) |
| uBlox NEO-6M (GPS) | USART1 @ 9600 baud | PA9 (TX), PA10 (RX) | DMA2_Stream2 circular RX |
| SD Card (SPI module) | SPI2 @ 390 kHz init | PB10 (SCK), PB14 (MISO), PB15 (MOSI), PB12 (CS) | Software NSS, FATFS user-defined |

- Clock: 100 MHz HCLK from 25 MHz HSE via PLL (M=25, N=200, P=2). APB1=50 MHz, APB2=100 MHz.
- Debug: SWD on PA13/PA14.
- Stack: 0x1000 (4 KB), Heap: 0x800 (2 KB) — set in `STM32F411CEUX_FLASH.ld`.

## Build

STM32CubeIDE project (`.cproject`/`.project` present). Build and flash from within STM32CubeIDE or via headless builder:

```
stm32cubeide --launcher.suppressErrors -nosplash -application org.eclipse.cdt.managedbuilder.core.headlessbuild -import . -build ParafoilDataLogger/Debug
```

Linker scripts: `STM32F411CEUX_FLASH.ld` (flash target), `STM32F411CEUX_RAM.ld` (RAM debug).

## Code Structure

### CubeMX-generated (do not edit outside USER CODE blocks)

- `Core/Src/main.c` — entry point, clock config, main loop
- `Core/Src/i2c.c`, `spi.c`, `usart.c`, `dma.c`, `gpio.c` — peripheral init, HAL handles (`hi2c1`, `hspi2`, `huart1`)
- `Core/Src/stm32f4xx_it.c` — interrupt handlers (I2C1 EV/ER, USART1, DMA2_Stream2)
- `FATFS/App/fatfs.c` — FatFS init; globals `USERFatFS`, `USERFile`, `USERPath`
- `ParafoilDataLogger.ioc` — CubeMX project file, regenerates all of the above

### User driver files (safe from CubeMX regeneration)

| File | Purpose |
|---|---|
| `Core/Inc/mpu6050.h` / `Core/Src/mpu6050.c` | MPU6050 driver — init (wake, 100 Hz, DLPF 44 Hz, +-2g, +-250 deg/s) and burst-read accel/gyro/temp |
| `Core/Inc/bmp280.h` / `Core/Src/bmp280.c` | BMP280 driver — calibration read, compensated temp/pressure (Bosch integer formulas), altitude via hypsometric formula. `SEA_LEVEL_PA` constant (101325 Pa) can be adjusted to local QNH |
| `Core/Inc/gps.h` / `Core/Src/gps.c` | NMEA parser — processes DMA circular buffer, parses $GPRMC (position/speed/time) and $GPGGA (satellites/altitude), validates checksum |
| `Core/Inc/sd_card.h` / `Core/Src/sd_card.c` | SPI SD card driver — CMD0/CMD8/ACMD41/CMD58 init, supports SDv1/SDv2/SDHC, single-block read/write, sector count from CSD |
| `FATFS/Target/user_diskio.c` | FATFS disk I/O layer — wired to sd_card.c via `SD_Handle` using SPI2 and PB12 CS |

### Main loop logic (in `Core/Src/main.c` USER CODE blocks)

1. `DataLogger_Init()` — initializes MPU6050, BMP280, GPS DMA, mounts SD, creates `LOG_xxx.CSV`
2. Main while loop: `GPS_Process()` every iteration, sensor reads + CSV write every 100 ms, `f_sync()` every 2 s
3. `DataLogger_LogEntry()` — formats one CSV row via snprintf into 256-byte buffer

### CSV output

Files: `LOG_000.CSV` through `LOG_999.CSV` (auto-incremented, never overwrites).

```
time_ms,ax,ay,az,gx,gy,gz,imu_temp,pressure_pa,bmp_temp,bmp_alt,lat,lon,gps_speed_kn,gps_alt,gps_sats,gps_fix
```

## Key Constraints

- All user code **must** go inside `/* USER CODE BEGIN */` / `/* USER CODE END */` blocks in CubeMX-managed files. Code outside these markers is overwritten on regeneration.
- No RTC on board — FATFS configured with `_FS_NORTC=1`.
- FATFS uses LFN with dynamic buffer on stack (`_USE_LFN=2`, `_MAX_LFN=255`), which is why the stack was increased to 4 KB.
- GPS streams NMEA over DMA circular buffer (512 bytes) — parsed in main loop, not ISR.
- SD card SPI prescaler is /128 for init (~390 kHz). Speed is not increased post-init yet — this is a potential optimization.
- `bmp280.c` uses `powf()` from `<math.h>` — requires linking against libm (already handled by CubeIDE default settings).

## Reference Files

- `WIRING.md` — complete wiring diagram, pin connections, I2C pull-up guidance, SD card preparation, CSV format documentation, pre-flight checklist, troubleshooting table.

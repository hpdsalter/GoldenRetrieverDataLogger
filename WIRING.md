# Parafoil Datalogger — Hardware & Operations Guide

## STM32F411 Black Pill Pinout

```
                    USB-C
                 ┌────┴────┐
           B12 ──┤1      40├── B13
           B13 ──┤2      39├── B14  (not active)
           B14 ──┤3      38├── B15
           B15 ──┤4      37├── A8
            A8 ──┤5      36├── A9
            A9 ──┤6      35├── A10
           A10 ──┤7      34├── A11
           A11 ──┤8      33├── A12
           A12 ──┤9      32├── A15
           A15 ──┤10     31├── B3
            B3 ──┤11     30├── B4
            B4 ──┤12     29├── B5
            B5 ──┤13     28├── B6
            B6 ──┤14     27├── B7
            B7 ──┤15     26├── B8
           B10 ──┤16     25├── B9
           3V3 ──┤17     24├── 5V
           GND ──┤18     23├── GND
            A0 ──┤19     22├── B1
            A1 ──┤20     21├── B0
                 └─────────┘
```

## MPU6050 (IMU)

| MPU6050 Pin | Black Pill Pin | Notes |
|-------------|----------------|-------|
| VCC         | 3V3            |       |
| GND         | GND            |       |
| SCL         | PB6            | I2C1 clock |
| SDA         | PB7            | I2C1 data |
| AD0         | GND            | Sets address to 0x68 |
| INT         | —              | Not used |

## BMP280 (Barometer)

| BMP280 Pin | Black Pill Pin | Notes |
|------------|----------------|-------|
| VCC        | 3V3            |       |
| GND        | GND            |       |
| SCL        | PB6            | Shared I2C1 bus with MPU6050 |
| SDA        | PB7            | Shared I2C1 bus with MPU6050 |
| CSB        | 3V3            | Pull high to select I2C mode |
| SDO        | GND            | Sets address to 0x76 |

## uBlox NEO-6M (GPS)

| NEO-6M Pin | Black Pill Pin | Notes |
|------------|----------------|-------|
| VCC        | 5V             | Module has onboard 3.3V regulator |
| GND        | GND            |       |
| TX         | PA10           | GPS TX → STM32 RX (USART1_RX) |
| RX         | PA9            | GPS RX ← STM32 TX (USART1_TX) |

## SD Card Module (SPI)

| SD Module Pin | Black Pill Pin | Notes |
|---------------|----------------|-------|
| VCC           | 3V3            | 3.3V module — no onboard regulator |
| GND           | GND            |       |
| CS            | PB12           | Chip select (active low) |
| SCK           | PB10           | SPI2 clock |
| MOSI          | PB15           | SPI2 data out |
| MISO          | PB14           | SPI2 data in |

## I2C Pull-Up Resistors

The I2C bus (PB6/PB7) needs external pull-up resistors if the breakout
boards do not already have them. Most MPU6050 and BMP280 modules include
onboard pull-ups. If using bare chips or if the bus is unreliable:

- Connect a **4.7 kOhm** resistor from **PB6 (SCL)** to **3V3**
- Connect a **4.7 kOhm** resistor from **PB7 (SDA)** to **3V3**

Do **not** add extra pull-ups if both modules already have them — stacking
too many pull-ups lowers the effective resistance and can cause issues.

## Power Notes

- The Black Pill 3V3 regulator can source ~300 mA. The 3.3V rail loads are:
  - STM32F411 @ 100 MHz: ~35 mA
  - MPU6050: ~3.6 mA
  - BMP280: ~0.7 mA
  - SD card module (3.3V, no onboard regulator): ~80–100 mA peak during writes
  - **Total: ~140 mA peak**, within the 300 mA limit.
- The NEO-6M draws ~50 mA peak and should be powered from the **5V** pin
  (USB rail) since its breakout board has an onboard regulator.
- If running from a battery instead of USB, supply 5V to the Black Pill
  5V pin directly.

---

## SD Card Preparation

- Format the SD card as **FAT32** before first use. Cards 32 GB and under
  can be formatted with the standard Windows/macOS formatter. Cards larger
  than 32 GB need a tool like **SD Card Formatter** or `mkfs.fat` on Linux.
- Use a **Class 10 / U1** or faster card. Slow cards can cause write
  stalls that stretch beyond the 100 ms log interval.
- The firmware does not partition or format the card itself. If the card
  is not FAT32, mounting will fail silently and no data will be logged.

## Data Storage Format

On each power-up the firmware mounts the SD card and creates a new
sequentially numbered CSV file:

```
LOG_000.CSV
LOG_001.CSV
LOG_002.CSV
...
```

If `LOG_000.CSV` already exists, it tries `LOG_001.CSV`, and so on up to
`LOG_999.CSV`. This means previous logs are never overwritten.

### CSV Columns

Each row is written at **10 Hz** (every 100 ms). The header line is:

```
time_ms,ax,ay,az,gx,gy,gz,imu_temp,pressure_pa,bmp_temp,bmp_alt,lat,lon,gps_speed_kn,gps_alt,gps_sats,gps_fix
```

| Column | Unit | Source | Description |
|--------|------|--------|-------------|
| `time_ms` | ms | SysTick | Milliseconds since power-on |
| `ax`, `ay`, `az` | g | MPU6050 | Accelerometer (+-2 g range) |
| `gx`, `gy`, `gz` | deg/s | MPU6050 | Gyroscope (+-250 deg/s range) |
| `imu_temp` | C | MPU6050 | IMU die temperature (approximate) |
| `pressure_pa` | Pa | BMP280 | Barometric pressure |
| `bmp_temp` | C | BMP280 | Barometer temperature |
| `bmp_alt` | m | BMP280 | Altitude estimate (assumes 101325 Pa sea level) |
| `lat` | decimal deg | NEO-6M | Latitude (+ = North, - = South) |
| `lon` | decimal deg | NEO-6M | Longitude (+ = East, - = West) |
| `gps_speed_kn` | knots | NEO-6M | Ground speed |
| `gps_alt` | m | NEO-6M | GPS altitude (from $GPGGA) |
| `gps_sats` | count | NEO-6M | Number of satellites in use |
| `gps_fix` | 0 or 1 | NEO-6M | 1 = valid fix, 0 = no fix |

### Example Rows

```csv
time_ms,ax,ay,az,gx,gy,gz,imu_temp,pressure_pa,bmp_temp,bmp_alt,lat,lon,gps_speed_kn,gps_alt,gps_sats,gps_fix
1023,0.012,-0.034,0.987,0.45,-0.12,0.08,26.3,99872.5,25.14,122.4,12.971598,77.594566,2.3,120.8,7,1
1123,0.015,-0.029,0.991,0.51,-0.08,0.11,26.3,99878.1,25.15,121.9,12.971598,77.594566,2.3,120.8,7,1
```

### Data Timing Notes

- **IMU and barometer** are read fresh every 100 ms row.
- **GPS** updates at 1 Hz from the NEO-6M. Between GPS updates the same
  lat/lon/speed/alt values repeat in the CSV. Check `gps_fix` to know
  if the GPS has a valid position.
- The GPS takes **30–60 seconds** after power-on to get a first fix
  (cold start). During this period `gps_fix` will be 0 and position
  fields will be 0.000000.
- Data is flushed (`f_sync`) to the SD card every **2 seconds**. If power
  is lost, at most the last 2 seconds of data may be missing.

## Startup Behaviour

1. Peripherals are initialized (I2C, SPI, UART, DMA, FATFS).
2. The MPU6050 is woken up and configured.
3. The BMP280 calibration data is read and normal-mode measurement starts.
4. GPS DMA reception begins (circular buffer on USART1).
5. The SD card is mounted and a new log file is created.
6. If **any step fails** (sensor not responding, SD card missing or not
   FAT32), logging does not start. The MCU stays running but writes
   nothing — it will not hang or crash.
7. If everything succeeds, logging begins immediately at 10 Hz.

## Pre-Flight Checklist

1. **SD card inserted** and formatted FAT32.
2. **GPS antenna** has a clear view of the sky. Wait for the GPS module's
   LED to start blinking (indicates fix acquired) before launch if
   possible.
3. **Power** is stable. If using a battery, ensure at least 5V at the
   Black Pill 5V pin under load.
4. **Check the log** — power cycle, wait 5 seconds, then remove the SD
   card and verify a `LOG_xxx.CSV` file was created with valid-looking
   rows.

## Post-Flight Data Retrieval

1. Power off the board.
2. Remove the SD card and insert it into a PC.
3. Open the latest `LOG_xxx.CSV` in any spreadsheet or analysis tool.
4. The `bmp_alt` column gives barometric altitude relative to
   **standard sea-level pressure (101325 Pa)**. For true altitude above
   ground, subtract the ground-level reading from the first row, or
   adjust the `SEA_LEVEL_PA` constant in `bmp280.c` to local QNH before
   the flight.
5. GPS altitude (`gps_alt`) is WGS84 ellipsoid height — it will differ
   from barometric altitude and from altitude above ground level.

## Troubleshooting

| Symptom | Likely Cause | Fix |
|---------|-------------|-----|
| No log file created | SD card not FAT32 or bad contact | Reformat card, reseat it |
| Log file has 0 bytes | Sensor init failed before SD mount | Check I2C wiring, verify 3V3 present on MPU6050/BMP280 |
| `gps_fix` stays 0 | No satellite visibility or cold start | Move antenna outdoors, wait up to 60 s |
| `ax/ay/az` all read 0.000 | MPU6050 not responding | Check I2C address (AD0 pin), check pull-ups |
| `pressure_pa` reads 0 | BMP280 not found or wrong address | Verify SDO pin is tied to GND (0x76) and CSB to 3V3 |
| Data has gaps or missed rows | SD card too slow | Use a faster (Class 10+) card |
| `bmp_alt` is way off | Local pressure differs from 101325 Pa | Update `SEA_LEVEL_PA` in `bmp280.c` to current QNH |

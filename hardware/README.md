# Hardware — ESP32-S3 Dev Board + Module Wiring

Schematic / wiring diagram of the **two-node** system: an **ESP32-S3 44-pin dev board**
(voice, network, OLED, buttons) and an **STM32F103C8T6 node** (motor, LED), linked over a
CAN bus through two TJA1050 transceivers.

> This export is the **V2** drawing (2026-12-04) with the divider on the CAN RXD line. The
> `epro2` archive and `netlist.txt` in this folder are still the V1 single-board version —
> the V2 LCEDA project has not been committed yet.

The dev-board symbol follows the **physical header order** of the board
(left row top→bottom = pins 1–22, right row top→bottom = pins 23–44).

## Files

| File | Description |
|---|---|
| `schematic.png` | V2 schematic export, 2026-12-04 (two nodes + CAN divider) |
| `chat_assistant_devboard.epro2` | **LCEDA Pro project archive** — open with 嘉立创EDA专业版 (File → Open / Import) |
| `netlist.txt` | Netlist exported from LCEDA (`.enet` JSON format) |
| `devboard_wiring.kicad_sch` | KiCad 7 source (auto-generated baseline; the LCEDA project is the editable/authoritative one) |

## Development board pin order

```
left  (1–22): 3V3 3V3 RST 4 5 6 7 15 16 17 18 8 3 46 9 10 11 12 13 14 5V GND
right (23–44): GND TX RX 1 2 42 41 40 39 38 37 36 35 0 45 48 47 21 20 19 GND GND
```

## Pin assignment

| Board pin | Silkscreen (GPIO) | Connected to | Net |
|---|---|---|---|
| 1, 2 | 3V3 | INMP441 VDD, SSD1306 VCC, TB6612 VCC/STBY, debug 3V3, LED resistor | `+3V3` |
| 3 | RST | not connected (on-board reset key) | — |
| 4 | IO4 | MAX98357A SD (enable) | `AMP_SD` |
| 5 | IO5 | MAX98357A DIN (I2S data) | `AMP_DIN` |
| 8 | IO15 | TJA1050 #1 TXD (ESP32 → transceiver) | `CAN_TX` |
| 9 | IO16 | TJA1050 #1 RXD, through the 1k/2k divider | `CAN_RX` |
| 17 | IO11 | Button EXIT | `KEY_EXIT` |
| 18 | IO12 | Button OK | `KEY_OK` |
| 19 | IO13 | Button DOWN | `KEY_DOWN` |
| 20 | IO14 | Button UP | `KEY_UP` |
| 21 | 5V | MAX98357A VIN (5 V = louder) | `+5V` |
| 22, 23, 43, 44 | GND | ground | `GND` |
| 24 | TX | debug UART header J6 TX (UART0 TX) | `U0TXD` |
| 25 | RX | debug UART header J6 RX (UART0 RX) | `U0RXD` |
| 27 | IO2 | INMP441 SD (I2S data) | `MIC_SD` |
| 28 | IO42 | INMP441 WS, MAX98357A LRC | `I2S_LRCK` |
| 29 | IO41 | INMP441 SCK, MAX98357A BCLK | `I2S_BCLK` |
| 40 | IO21 | SSD1306 SDA | `I2C_SDA` |
| 41 | IO20 | SSD1306 SCL | `I2C_SCL` |
| — | VM | battery J5 → TB6612 VM (motor supply) | `VM` |

Unused board pins: 6 (IO6), 7 (IO7), 10 (IO17), 11 (IO18), 12 (IO8), 13 (IO3), 14 (IO46),
15 (IO9), 16 (IO10), 26 (IO1), 30–35, 36 (IO0), 37–39 (IO45/48/47), 42 (IO19).

## STM32F103C8T6 node

| Pin | Function | Net |
|---|---|---|
| PA4 / PA5 | TB6612 AIN1 / AIN2 (direction) | `MOTOR_AIN1` / `MOTOR_AIN2` |
| PA2 | TB6612 PWMA — TIM2_CH3, 20 kHz | `MOTOR_PWMA` |
| PB11 | LED through 1 kΩ (anode side, cathode to GND) | `LEDA` / `LED_K` |
| PA12 | TJA1050 #2 TXD | `CAN_TX` |
| PA11 | TJA1050 #2 RXD (3.3 V logic, no divider needed) | `CAN_RX` |

TB6612: `VCC` and `STBY` tied to 3V3 (STBY must be high for the bridge to run), `VM` from the
motor battery (J5), grounds common with both boards.

## CAN link

| Item | Value |
|---|---|
| Bitrate | 500 kbit/s (both nodes), bring-up in the firmware can drop to 125 kbit/s |
| Bus lines | `CANH`–`CANH`, `CANL`–`CANL` between the two TJA1050s |
| Transceiver supply | +5 V (both), common ground with the MCUs |
| RXD level shift (ESP32 side) | R3 = 1 kΩ in series, R2 = 2 kΩ to GND → 3.33 V (measured 3.13 V under load) |
| RXD level shift (STM32 side) | none — PA11 is 5 V tolerant |

> **Open items before turning this into a PCB**: the `S` (pin 8) of both TJA1050s is left
> floating in this export — tie it to **GND** (LOW = normal mode, HIGH = silent); and no
> **120 Ω** termination is drawn — one resistor at each bus end, i.e. one per node.

## Notes / caveats

1. **GPIO20/21 vs native USB**: ESP32-S3 native USB uses GPIO19/GPIO20. This project uses
   **GPIO20 as I2C SCL**, so native USB is unavailable — flash/log through the board's
   **UART (TX/RX, pins 24/25)**. The firmware console is on UART0 (`sdkconfig`).
2. **MAX98357A** is powered from **5 V** (pin 21) for more output power; **GAIN floating = 9 dB**
   (GND = 3 dB, VDD = 15 dB).
3. **INMP441 L/R must be tied to GND** — floating selects nothing and the mic outputs no data.
4. **Motor VM needs its own battery** (the dev board 5 V cannot drive the motor). Battery
   negative, TB6612 GND and dev-board GND **must be common**.
5. RST / BOOT keys are on the dev board itself (not duplicated here).

## Re-import / edit

- Open `chat_assistant_devboard.epro2` in **嘉立创EDA专业版**, or import
  `devboard_wiring.kicad_sch` via `File → Import → KiCad` (**must be zipped** for the KiCad importer).
- The LCEDA project currently has no footprints bound to the components yet; bind LCSC parts
  before converting to PCB.

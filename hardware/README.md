# Hardware — ESP32-S3 Dev Board + Module Wiring

Schematic / wiring diagram of the **two-node** system: an **ESP32-S3 44-pin dev board**
(voice, network, OLED, buttons) and an **STM32F103C8T6 node** (motor, LED), linked over a
CAN bus through two TJA1050 transceivers.

> This export is the **V2** drawing (2026-12-04): two nodes, CAN with the RXD divider, and the
> LED on the STM32 side. `chat_assistant_devboard_v2.eprj2` is the authoritative LCEDA Pro
> project; the `.epro2`, netlist and KiCad files in this folder are the **V1** single-board
> version, kept only for reference.

The dev-board symbol follows the **physical header order** of the board
(left row top→bottom = pins 1–22, right row top→bottom = pins 23–44).

## Files

| File | Description |
|---|---|
| `schematic.png` | V2 schematic export, 2026-12-04 (two nodes + CAN divider) |
| `chat_assistant_devboard_v2.eprj2` | **V2 LCEDA Pro project** (authoritative) — open with 嘉立创EDA专业版 |
| `chat_assistant_devboard.epro2` | V1 LCEDA Pro archive (superseded) |
| `netlist.txt`, `netlist_kicad.txt` | V1 netlist exports |
| `devboard_wiring.kicad_sch` | V1 KiCad 7 baseline |

## Development board pin order

```
left  (1–22): 3V3 3V3 RST 4 5 6 7 15 16 17 18 8 3 46 9 10 11 12 13 14 5V GND
right (23–44): GND TX RX 1 2 42 41 40 39 38 37 36 35 0 45 48 47 21 20 19 GND GND
```

## Pin assignment

| Board pin | Silkscreen (GPIO) | Connected to | Net |
|---|---|---|---|
| 1, 2 | 3V3 | INMP441 VDD, SSD1306 VCC, MAX98357A VIN, debug 3V3 | `+3V3` |
| 3 | RST | not connected (on-board reset key) | — |
| 4 | IO4 | MAX98357A SD (enable) | `AMP_SD` |
| 5 | IO5 | MAX98357A DIN (I2S data) | `AMP_DIN` |
| 8 | IO15 | TJA1050 #1 TXD (ESP32 → transceiver) | `CAN_TX` |
| 9 | IO16 | TJA1050 #1 RXD, through the 1k/2k divider | `CAN_RX` |
| 17 | IO11 | Button EXIT | `KEY_EXIT` |
| 18 | IO12 | Button OK | `KEY_OK` |
| 19 | IO13 | Button DOWN | `KEY_DOWN` |
| 20 | IO14 | Button UP | `KEY_UP` |
| 21 | 5V | TJA1050 #1/#2 VCC (the transceivers run on 5 V) | `+5V` |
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
| PB11 | LED, **active low**: 3V3 → 1 kΩ → anode, cathode → PB11 | `LEDA` / `LED_K` |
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

> **The transceivers are modules, not bare chips.** Their `S` pin is tied low inside the
> module (floating in the drawing because it is not brought out) and each module carries its
> own **120 Ω** terminator, so neither is drawn here. With both modules on the bus the
> meter should read **≈ 60 Ω** between CANH and CANL (two 120 Ω in parallel) — verify once,
> power off. If a bare TJA1050 is used on a future PCB, tie `S` to GND and fit one 120 Ω per
> bus end.

## Notes / caveats

1. **GPIO20/21 vs native USB**: ESP32-S3 native USB uses GPIO19/GPIO20. This project uses
   **GPIO20 as I2C SCL**, so native USB is unavailable — flash/log through the board's
   **UART (TX/RX, pins 24/25)**. The firmware console is on UART0 (`sdkconfig`).
2. **MAX98357A is powered from 3V3** (not 5 V), so the maximum output power is lower than the
   datasheet figure at 5 V — acceptable for a desk speaker and it keeps the rail simple.
   **GAIN floating = 9 dB** (GND = 3 dB, VDD = 15 dB).
3. **INMP441 L/R must be tied to GND** — floating selects nothing and the mic outputs no data.
4. **Motor VM needs its own battery** (the dev board 5 V cannot drive the motor). Battery
   negative, TB6612 GND and dev-board GND **must be common**.
5. RST / BOOT keys are on the dev board itself (not duplicated here).

## Re-import / edit

- Open `chat_assistant_devboard_v2.eprj2` in **嘉立创EDA专业版** (Project → Open). The V1
  `chat_assistant_devboard.epro2` can also be imported, and `devboard_wiring.kicad_sch` via
  `File → Import → KiCad` (**must be zipped** for the KiCad importer).
- The LCEDA project currently has no footprints bound to the components yet; bind LCSC parts
  before converting to PCB.

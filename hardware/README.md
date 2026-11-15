# Hardware — ESP32-S3 Dev Board + Module Wiring

Schematic / wiring diagram for the voice assistant: an **ESP32-S3 44-pin dev board** plus the
peripheral modules (INMP441, MAX98357A, SSD1306, TB6612, buttons, LED, motor battery).

The dev-board symbol follows the **physical header order** of the board
(left row top→bottom = pins 1–22, right row top→bottom = pins 23–44).

## Files

| File | Description |
|---|---|
| `schematic.png` / `schematic.svg` | High-resolution schematic export (2400 px wide PNG) |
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
| 7 | IO7 | LED cathode (active low) | `LED_K` |
| 12 | IO8 | TB6612 AIN1 | `MOTOR_AIN1` |
| 15 | IO9 | TB6612 AIN2 | `MOTOR_AIN2` |
| 16 | IO10 | TB6612 PWMA | `MOTOR_PWMA` |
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

Unused board pins: 6 (IO6), 8–11 (IO15–IO18), 13 (IO3), 14 (IO46), 26 (IO1), 30–35, 36 (IO0),
37–39 (IO45/48/47), 42 (IO19).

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

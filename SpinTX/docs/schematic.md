# SpinTX wiring

Board: Seeed XIAO nRF52840 Sense Plus. Pins match
[targets/nrf52840/boards/xiao_ble.overlay](../targets/nrf52840/boards/xiao_ble.overlay).
Every external part runs from **3V3_SW**, a 3.3 V rail the firmware switches off before
deep sleep, so the sensors don't drain the battery while the bike is parked.

KiCad 9 schematic: [hardware/spintx.kicad_pro](../hardware/spintx.kicad_pro)
(PDF: [hardware/spintx.pdf](../hardware/spintx.pdf)). The drawings below are a quick
reference; the KiCad sheet is the reference when they differ.

## Overview

```
                        +-----------------------------+
   wheel A3144 OUT ---- | D0                      5V  |  (USB 5 V, not used)
   crank A3144 OUT ---- | D1                     GND  | ---- GND (common)
   button ------------- | D2                     3V3 | ---- Q1 source (3V3_SW switch)
   W25Q128 /CS -------- | D3                 D10 MOSI| ---- W25Q128 DI
   I2C SDA ------------ | D4 SDA             D9 MISO | ---- W25Q128 DO
   I2C SCL ------------ | D5 SCL             D8 SCK  | ---- W25Q128 CLK
   GPS RX <------------ | D6 TX              D7 RX   | <--- GPS TX
                        |   XIAO nRF52840 Sense Plus  |
                        |  D11 (Plus pad) ------------| ---- Q1 gate
                        |  BAT+ / BAT- (back) --------| ---- battery, BQ25570 VBAT
                        +-----------------------------+
```

## 3V3_SW switch

A P-MOSFET between the XIAO 3V3 and the sensor rail. D11 low = on. The pull-up keeps it
off while the nRF is in deep sleep (its pins float in System OFF).

```
  XIAO 3V3 ----+---------------+
               |               | S
             [100k]        Q1  |  AO3401A (P-MOSFET, SOT-23, Vgs(th) ~ -0.9 V)
               |            G  |
  XIAO D11 ----+--------------||
                               | D
                               +----+---------> 3V3_SW (all external VCC)
                                    |
                                  [22uF] (10-47 uF)
                                    |
                                   GND
```

- Total 3V3_SW load is about 30-50 mA while the GPS acquires: well inside the
  XIAO's 3.3 V regulator and the AO3401A.
- The firmware waits 100 ms after switching it on before talking to the sensors.
- Without a Plus board (no D11): connect every VCC to 3V3 directly. Deep sleep still
  works but the sensors keep drawing current (the GPS alone several mA).

## I2C bus (D4 SDA, D5 SCL, 400 kHz)

```
  3V3_SW --+----------+-----------+-----------+
           |          |           |           |
        [4.7k]     [4.7k]         |           |
           |          |           |           |
  D4 SDA --+----------|---- SDA   SDA         SDA
  D5 SCL -------------+---- SCL   SCL         SCL
                          |       |           |
                   GEP-M10-DQ   AHT20+BMP280  TOF050C (VL6180X)
                   DPS310 0x76  AHT20 0x38    0x29
                   QMC5883L 0x0D BMP280 0x77
```

- Most breakout boards already have pull-ups. Keep the total above about 2 kΩ (no more
  than three 10k sets in parallel with the 4.7k ones); remove the extra 4.7k if the
  modules already pull up.
- DPS310 and BMP280 must not share an address. The firmware uses the DPS310 at 0x76
  and falls back to the BMP280 at 0x77. If your BMP280 board answers at 0x76
  (SDO to GND), change its SDO jumper to VCC.
- TOF050C: tie SHUT (VL6180X GPIO0/CE) to 3V3_SW; INT (GPIO1) is not used. The pin
  order differs between boards: check the silkscreen.

## GPS (GEP-M10-DQ)

```
  GEP-M10-DQ         XIAO
  VCC  ------------- 3V3_SW
  GND  ------------- GND
  TX   ------------> D7 (RX)
  RX   <------------ D6 (TX)
  SDA  ------------- D4   (DPS310 + QMC5883L on the module)
  SCL  ------------- D5
```

- Factory setting 115200 baud, 10 Hz. The firmware finds the baud rate (115200, 9600,
  38400) and sets 1 Hz with GGA + RMC, in RAM only.
- Mount it flat, antenna up, with its X axis (marked on the board) pointing forward;
  otherwise set `HEADING_OFFSET_DEG`. Keep it away from the hall magnets and steel.

## W25Q128FV (SPI flash)

```
  W25Q128FV (SOIC-8)             XIAO
  1 /CS  ----------------------- D3
  2 DO   ----------------------- D9 (MISO)
  3 /WP  ---- [10k] ---- 3V3_SW
  4 GND  ----------------------- GND
  5 DI   ----------------------- D10 (MOSI)
  6 CLK  ----------------------- D8 (SCK)
  7 /HOLD ---- (same 10k as /WP)
  8 VCC  ---- 3V3_SW ---[100nF]--- GND (at the chip)
```

- Not found at boot: the ride is recorded to the XIAO's on-board 2 MB flash instead.
- A new chip is formatted on first use (LittleFS).

## Hall sensors (A3144)

```
  A3144 (flat face to you)        XIAO
  1 VCC  ---- 3V3_SW
  2 GND  ----------------------- GND
  3 OUT  ---------+------------- D0 (wheel)  /  D1 (crank)
                  |
               [100nF] (optional, against noise on long wires)
                  |
                 GND
```

- OUT is open collector: the XIAO's internal pull-up is enough (add 10k to 3V3_SW
  for wires over 1 m).
- The A3144 is specified for 4.5-24 V. At 3.3 V most work, some don't, and each draws
  about 4 mA. Pin-compatible 3 V parts: DRV5032FB, AH180, SI7201 (µA current).
- Wheel: magnet on a spoke, sensor on the fork or chainstay, gap under about 5 mm,
  south pole facing the sensor's marked face.
- Crank sensor is needed only without the VL6180X.

## VL6180X (TOF050C) for cadence

Mount it on the chainstay or frame, facing the path of the crank arm:

- The arm must pass within about 80 mm of the sensor (`ARM_NEAR_MM`), and the
  sensor must see over 110 mm (`ARM_FAR_MM`) or nothing the rest of the turn.
  Thresholds are in [core/tasks/task_speed_cadence.c](../core/tasks/task_speed_cadence.c).
- Keep the window clean; mud gives false pulses.

## BQ25570 solar charger

The BQ25570 charges the battery directly. Connect it to the **battery**, not to USB-C
or the XIAO 5V pin: its output (VBAT) is a battery-level voltage, and the XIAO's own
charger (BQ25101) already handles USB-C. Both chargers can be connected to the battery
at the same time.

```
  Solar panel +  --------------- VIN_DC ---[4.7uF]--- GND
  Solar panel -  --------------- VSS (GND)
  LBOOST --[22uH]--------------- VIN_DC

  VOC_SAMP --------------------- VSTOR         (MPPT at 80% of the panel Voc)
  VREF_SAMP ---[10nF]----------- GND
  VSTOR ---[4.7uF]---[100nF]---- GND
  EN (active low) -------------- GND           (always on)
  VBAT ------------------------- battery +  ==  XIAO BAT+
  VSS, NC pins, PowerPAD ------- battery -  ==  XIAO BAT-

  Battery overvoltage (stop charging at 4.18 V), TI's values:
  VRDIV ---[ROV2 7.32M]---+--- VBAT_OV
                          |
                     [ROV1 5.62M]
                          |
                         GND
  VBAT_OV = 1.5 x 1.21 V x (1 + 7.32/5.62) = 4.18 V
  VBAT_UV (discharge limit) is set inside the chip: no divider.

  Buck: off. VOUT_EN ----------- GND
    LBUCK --[10uH]-- VOUT ---[22uF]--- GND, VOUT not connected to anything else
    VRDIV ---[ROUT2 4.22M]--- VOUT_SET ---[ROUT1 8.66M]--- GND
    (parts as in TI's typical application, so no pin is left undefined)

  OK_HYST, OK_PROG ------------- GND           (not used)
  VBAT_OK ---------------------- not connected
```

- Panel Voc must be below 5.1 V (the input limit). A 5 V "6 V" panel is too much; use
  a 4-5 V Voc panel (e.g. a 3-4 cell small panel).
- The LiPo counts as the 100 µF minimum on VBAT; no extra capacitor is needed.
- Use a protected LiPo (with a PCM board): the BQ25570's discharge limit only covers
  its own output, and the XIAO draws from the battery directly.
- Most BQ25570 breakout boards (e.g. the ones sold as "BQ25570 module") already have
  the inductor, caps and divider; check the divider values give about 4.2 V.
- The XIAO's charge LED and the firmware's charging state show USB charging only; solar
  charging shows as a slower battery drop or a rise.

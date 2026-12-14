# eSensorDual32 hardware

![Schematic](schematic.svg)

An ESP32 with two DS18B20 temperature sensors on one 1-Wire bus.

| Part | Value | Connection |
|---|---|---|
| ESP32 DevKit (ESP32-WROOM-32, 4 MB flash) | | Powered over USB, 5 V |
| U1, U2: DS18B20 (Sensor 0 and Sensor 1) | | VDD to 3V3, DQ to GPIO5, GND to GND, both in parallel |
| R1 | 4.7 kΩ | Pull-up from DQ (GPIO5) to 3V3 |
| C1 (optional) | 100 nF | 3V3 to GND, close to the sensors |

## Wiring

| DS18B20 pin | Waterproof probe wire | ESP32 pin |
|---|---|---|
| VDD | red | 3V3 |
| DQ | yellow (sometimes white) | GPIO5 (`ONE_WIRE_BUS` in the sketch) |
| GND | black | GND |

## Notes

- Normal power, not parasite power: VDD of both sensors goes to 3V3.
- The firmware finds the two sensors by their 1-Wire address at startup and reads them at 12-bit resolution.
  Which probe is Sensor 0 and which is Sensor 1 depends on the address order; "Swap sensors" in Setup swaps them.
- For long cables (more than about 5 m) use 2.2 kΩ for R1.

## Files

- `schematic.svg`: the schematic.
- `schematic.png`: the same as a picture.
- `make_schematic.py`: draws `schematic.svg` again (`python3 make_schematic.py`).

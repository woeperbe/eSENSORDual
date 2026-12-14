# eSENSOR Dual (eSensorDual32)

ESP32 firmware for a temperature sensor with two DS18B20 probes, made by WOEPER.

- Web pages: both temperatures as red 7-segment displays, minimum and maximum per sensor, a chart of the last 24 hours,
  status, setup, backup and restore. Values update in place every 10 seconds.
- Logging of the readings to a MySQL database, settings backup to FTP.
- Updates over the air (automatic from an update server, or ArduinoOTA), and a one-time change of the partition
  table to bigger update slots without USB (`/partition`).
- Chart history in LittleFS, with export and import of all LittleFS files (`/fs`).
- Telnet and serial log, with a `/log` page.

## Hardware

See [hardware/](hardware/): an ESP32 DevKit, two DS18B20 on GPIO5 and a 4.7 kΩ pull-up.

![Schematic](hardware/schematic.svg)

## Build

1. Arduino-ESP32 core (tested with ESP-IDF v5.5.5), board ESP32 Dev Module, partition scheme
   **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)**.
2. Libraries: WiFiManager, ArduinoJson, TimeLib, TelnetSpy, OneWire, DallasTemperature, ArduinoFTPClient,
   MySQL Connector Arduino (MySQL_Connection, MySQL_Cursor).
3. Copy `eSensorDual32Claude/secrets.example.h` to `eSensorDual32Claude/secrets.h` and fill in your own passwords.
   `secrets.h` is in `.gitignore` and must never be committed.
4. Open `eSensorDual32Claude/eSensorDual32Claude.ino` and build.

On first start the sensor opens the Wi-Fi access point `eSENDUAL-SETUP` to choose the network.

## Files

| File | What it does |
|---|---|
| `eSensorDual32Claude.ino` | Main sketch: Wi-Fi, sensors, settings, SQL, FTP, updates, web routes |
| `UiTheme.h` | Shared look and feel of the web pages, page script |
| `InfoPages.h` | Main page, temperatures, status, maintenance and result pages, `/live` |
| `SetupPage.h` | Setup page |
| `History.h` | 24-hour chart history and its chart script |
| `LedSegments.h` | 7-segment picture of both temperatures (`ledSeg`), for the pages and add-ons |
| `FsBackup.h` | Export and import of all LittleFS files |
| `Partitions.h` | One-time change of the partition table to the large update slots |
| `secrets.example.h` | Template for `secrets.h` |

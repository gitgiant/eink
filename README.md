# eink

Firmware for an Elecrow CrowPanel 5.79" e-paper board (ESP32-S3, 792 x 272, black and white),
used as a small terminal: a host describes menus and values over a serial link, and the board
shows them and sends back what the dial and buttons do. It knows nothing about any one host.

- `src/`: the code shared by the apps, as an Arduino library (`--library .` with arduino-cli).
- `apps/terminal/`: the terminal firmware.
- `apps/poc/`: the first timing test (full refresh 4.2 s, partial update about 0.47 s).
- `tools/eink_host.py`: the host's end of the link for a computer: a demo menu, key presses and
  screenshots (`python tools/eink_host.py PORT demo`).

Needs the `GxEPD2` and `ArduinoJson` libraries and the `esp32:esp32` core.

    arduino-cli compile --fqbn esp32:esp32:esp32s3:FlashSize=8M,PartitionScheme=default_8MB,UploadSpeed=230400 \
        --library . --build-path build apps/terminal

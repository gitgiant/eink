# eink

Firmware for an Elecrow CrowPanel 5.79" e-paper board (ESP32-S3, 792 x 272, black and white),
used as a small terminal: a host describes menus and values over a serial link, and the board
shows them and sends back what the dial and buttons do. It knows nothing about any one host.

- `src/`: the code shared by the apps, as an Arduino library (`--library .` with arduino-cli).
- `apps/terminal/`: the terminal firmware.
- `apps/poc/`: the first timing test (full refresh 4.2 s, partial update about 0.47 s).
- `src/files/`: the microSD card as a file service for the host (link channel 1: list, read,
  write, make folders, delete, rename; see `files.h`). The terminal does not know what the files
  are for. The card's power is switched by GPIO 42, which must be high.
- `tools/eink_host.py`: the host's end of the link for a computer: a demo menu, key presses and
  screenshots (`python tools/eink_host.py PORT demo`), and the card
  (`python tools/eink_host.py PORT card ls /`, `card put FILE PATH`, `card get PATH FILE`).
  Over USB the card moves about 18 KB/s: copy a sample library in a card reader instead.

Needs the `GxEPD2` and `ArduinoJson` libraries and the `esp32:esp32` core.

    arduino-cli compile --fqbn esp32:esp32:esp32s3:FlashSize=8M,PartitionScheme=default_8MB,UploadSpeed=230400 \
        --library . --build-path build apps/terminal

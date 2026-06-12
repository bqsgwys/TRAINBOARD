# TRAINBOARD

PlatformIO firmware for an ESP32-S3 train-board media player.

## Hardware Interfaces

| Interface | Net names | ESP32-S3 GPIO |
| --- | --- | --- |
| HUB75 P1 | R1/G1/B1/R2/G2/B2/E/A/B/C/D/CLK/LAT/OE | 4/5/6/7/15/16/17/18/8/9/10/11/12/13 |
| DS3231 RTC | SDA/SCL | 2/1 |
| NS4168 I2S amp | SDATA/BCLK/LRCLK | 14/21/47 |
| TF card SDMMC | D0/D1/D2/D3/CMD/CLK | 38/48/42/41/40/39 |
| Buttons | BOOT/ANABTN | 0/3 |
| CH340C UART | RXD/TXD | RXD0/TXD0, GPIO44/GPIO43 |

## Runtime Features

- Drives a 128x32 HUB75 RGB matrix through DMA.
- Reads media from SD_MMC with 1-bit or 4-bit mode fallback and optional boot benchmark.
- Shows image playlists from immediate subdirectories of `/images`:
  - `.png`, `.jpg`, `.jpeg`, `.565`, `.rgb565`, and first-frame `.tbv`.
  - Preloads the next image into PSRAM.
  - Supports vertical transition animation.
- Plays audio through I2S:
  - MP3 or WAV source from SD card.
  - PSRAM audio ring buffer.
  - Beep feedback for button actions.
- Reads analog buttons:
  - Mode switch.
  - Previous / next item.
  - Single Pause pauses or resumes image audio and slideshow advancement.
  - Double Pause toggles automatic/manual slideshow mode.
  - Long pause toggles audio output.
  - Long mode switches image subdirectories and shows the directory's first letter.
- Mirrors logs to USB CDC and hardware serial when USB CDC is enabled.

## Architecture Target

The firmware is organized into three layers.

`core`

- Owns the application lifecycle.
- Registers modules.
- Calls each module once for setup.
- Starts each module task.
- Provides shared runtime services and callbacks.
- Modules expose `Setup`, `Start`, `Stop`, `Control`, `Set`, and `Get`.

`module`

- A task-capable feature unit with a unified class interface.
- Each module exposes `setup`, `start`, `run`, and `stop`.
- Current modules:
  - `AudioPlayer`
  - `ImageSlider`
  - `Clock`
  - `Logger`
  - `Button`

`lib`

- Shared class abstractions used by modules.
- Current libs:
  - `PSBuffer`
  - `SDStorage`
  - `Codec`
  - `Hub75Display`
  - `WiFiNetwork`
  - `NtpClient`
- `PSBuffer` is a normal class instance because it owns separable ring/buffer state.
- `SDStorage`, `Codec`, `Hub75Display`, `WiFiNetwork`, and `NtpClient` are static classes because they wrap shared hardware/library singletons.

## Build

The PlatformIO environment builds with GNU C++17 and `-O2`.

## SD Card Layout

```text
/images
  A
    image.png
    image.mp3
  B
    image.jpg
    frame.565
/music
  alarm.mp3
/wifi.conf
```

Each immediate subdirectory is a separate image playlist. Long-press Mode while viewing images to switch playlists; the status icon shows the selected directory's first letter.
Image files placed directly in `/images` are ignored.
When switching directories, the player first looks for an image with the same base filename as the current image. Its matching MP3 is played normally; if no matching image exists, playback starts from the first image.
Images without audio remain visible for 10 seconds. Holding Mode freezes automatic slideshow advancement; after a directory switch, matching audio starts without a transition delay.
Enabling audio while an image is already visible immediately starts that image's matching MP3.
Image subdirectories follow `/images/list.txt`, one directory name per line. Missing directories are removed from the list; unlisted directories are sorted by name and appended to the end.

`/images/<subdirectory>/<same-name>.mp3` is optional image-specific audio. In automatic mode, the slideshow waits 3 seconds after the MP3 finishes, then advances.

`/music/*.mp3` is used by music alarm mode while the display shows the current time. Audio output is still toggled by long-pressing Pause.

`/wifi.conf` uses two lines:

```text
ssid
password
```

If `/wifi.conf` is missing, firmware creates it with `2424` and `24242424`.

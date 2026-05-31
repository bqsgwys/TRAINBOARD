# TRAINBOARD Media Format

TRAINBOARD runtime scans the SD card root folders:

```text
/
  example.mp3
  videos/
    video.mjpg
  images/
    image_001.jpg
    image_002.png
```

## Images

Image mode supports:

```text
/images/*.jpg
/images/*.jpeg
/images/*.png
/images/*.565
/images/*.rgb565
/images/*.tbv
```

JPG and PNG files must already be `128x32`. Raw image files are RGB565 little-endian:

```text
128 * 32 * 2 = 8192 bytes
left-to-right, top-to-bottom
```

For `.tbv` in image mode, only the first frame is shown.

## Videos

Video mode supports:

```text
/videos/*.mjpg
/videos/*.mjpeg
/videos/*.tbv
```

MJPG is the default format. It stores each frame as one JPEG image. This keeps SD bandwidth much lower than raw RGB565 while still being simple to decode on ESP32-S3.

### MJPG Layout

Header, 32 bytes:

| Offset | Size | Name | Value |
| --- | ---: | --- | --- |
| 0 | 4 | magic | `MJPG` |
| 4 | 2 | width | `128`, little-endian |
| 6 | 2 | height | `32`, little-endian |
| 8 | 2 | fps | `50`, little-endian |
| 10 | 2 | format | `0 = JPEG frame stream` |
| 12 | 4 | frame_count | little-endian |
| 16 | 16 | reserved | zero |

Frame payload repeats:

```text
uint32_le jpeg_size
uint8[jpeg_size] jpeg_data
```

### TBV Layout

TBV is still supported as raw RGB565 video:

| Offset | Size | Name | Value |
| --- | ---: | --- | --- |
| 0 | 4 | magic | `TBV1` |
| 4 | 2 | width | `128`, little-endian |
| 6 | 2 | height | `32`, little-endian |
| 8 | 2 | fps | `50`, little-endian |
| 10 | 2 | format | `0 = RGB565_LE` |
| 12 | 4 | frame_count | little-endian |
| 16 | 16 | reserved | zero |

Each frame is:

```text
128 * 32 * 2 = 8192 bytes
RGB565 little-endian
```

At 50 FPS raw TBV needs:

```text
8192 * 50 = 409600 B/s
```

## FFmpeg Conversion

Default MJPG video plus MP3 audio:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -VideoOut .\example_sd\videos\video.mjpg -AudioOut .\example_sd\example.mp3
```

Higher JPEG quality uses a smaller `-JpegQuality` value:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -VideoOut .\example_sd\videos\video.mjpg -JpegQuality 4
```

Generate legacy raw TBV:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -Format tbv -VideoOut .\example_sd\videos\video.tbv
```

Generate an image:

```powershell
ffmpeg -y -i input.png -vf "scale=128:32:flags=lanczos" .\example_sd\images\image_001.jpg
```

# TRAINBOARD 128x32 Video Format

Use a simple raw frame stream first. It is easier to decode than GIF/MP4 and it keeps the ESP32-S3 workload predictable while audio is playing.

## File Layout

Extension: `.tbv`

Header, 32 bytes:

| Offset | Size | Name | Value |
| --- | ---: | --- | --- |
| 0 | 4 | magic | `TBV1` |
| 4 | 2 | width | `128`, little-endian |
| 6 | 2 | height | `32`, little-endian |
| 8 | 2 | fps | `50`, little-endian |
| 10 | 2 | format | `0 = RGB565_LE` |
| 12 | 4 | frame_count | little-endian, `0` means stream until EOF |
| 16 | 16 | reserved | zero |

Frame payload:

```text
frame_size = 128 * 32 * 2 = 8192 bytes
byte order = RGB565 little-endian
frame order = left-to-right, top-to-bottom
```

At 50 FPS this is:

```text
8192 * 50 = 409600 B/s
```

Your 4-bit SD read test is already several MB/s, so this is realistic if frames are read in large chunks and copied to the matrix at a fixed cadence.

## Suggested SD Files

```text
/video.tbv
/example.mp3
```

Keep audio and video as separate files at first. Sync by frame time, not by blocking on either decoder.

## FFmpeg Conversion

Raw RGB565 frames:

```powershell
ffmpeg -i input.mp4 -vf "scale=128:32:flags=lanczos,fps=50" -pix_fmt rgb565le -f rawvideo video.raw
```

Then prepend the 32-byte `TBV1` header and save as `video.tbv`.

## Runtime Strategy

Use two buffers in PSRAM:

```text
audio ring: 1 MB PCM ring
video ring: 8 to 32 frames, 64 KB to 256 KB
```

Read video from SD in chunks of whole frames, for example 64 KB = 8 frames. The display loop should only consume the next already-loaded frame every 20 ms. It should not block on SD reads.

## Later Compression Option

If raw TBV is too large, add frame types:

```text
0 = full RGB565 frame
1 = RLE RGB565 frame
2 = skip/repeat previous frame
```

Do not start with compression while audio timing is still being validated.

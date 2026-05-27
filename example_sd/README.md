# TRAINBOARD SD Card Example

Copy the contents of this folder to the SD card root.

Expected SD card layout:

```text
/
  example.mp3
  videos/
    video.tbv
  images/
    image_001.565
    image_002.rgb565
```

Runtime behavior:

```text
/videos/*.tbv              video mode playlist
/images/*.565              image mode playlist
/images/*.rgb565           image mode playlist
/images/*.tbv              image mode uses the first frame
/example.mp3               background audio
```

Generate `video.tbv` and `example.mp3`:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -VideoOut .\example_sd\videos\video.tbv -AudioOut .\example_sd\example.mp3
```

Generate only video:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -VideoOut .\example_sd\videos\video.tbv -NoAudio
```

Raw image format:

```text
128 x 32
RGB565 little-endian
8192 bytes per file
left-to-right, top-to-bottom
```

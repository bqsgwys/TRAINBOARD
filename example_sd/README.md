# TRAINBOARD SD Card Example

Copy the contents of this folder to the SD card root.

Expected SD card layout:

```text
/
  example.mp3
  videos/
    video.mjpg
  images/
    image_001.jpg
    image_002.png
```

Runtime behavior:

```text
/videos/*.mjpg            video mode MJPG playlist
/videos/*.mjpeg           video mode MJPG playlist
/videos/*.tbv             video mode raw RGB565 playlist
/images/*.jpg             image mode playlist
/images/*.jpeg            image mode playlist
/images/*.png             image mode playlist
/images/*.565             image mode raw RGB565 playlist
/images/*.rgb565          image mode raw RGB565 playlist
/images/*.tbv             image mode uses the first frame
/example.mp3              background audio and button beep output
```

Generate default `video.mjpg` and `example.mp3`:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -VideoOut .\example_sd\videos\video.mjpg -AudioOut .\example_sd\example.mp3
```

Generate only video:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -VideoOut .\example_sd\videos\video.mjpg -NoAudio
```

Generate legacy raw `video.tbv`:

```powershell
.\utils\make_tbv.ps1 -Input .\input.mp4 -Format tbv -VideoOut .\example_sd\videos\video.tbv
```

Image files should be `128x32`. JPG/PNG can be generated with:

```powershell
ffmpeg -y -i input.png -vf "scale=128:32:flags=lanczos" .\example_sd\images\image_001.jpg
```

Raw image format:

```text
128 x 32
RGB565 little-endian
8192 bytes per file
left-to-right, top-to-bottom
```

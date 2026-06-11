# TRAINBOARD SD Card Example

Copy the contents of this folder to the SD card root.

Expected SD card layout:

```text
/
  videos/
    video.mjpg
  images/
    image_001.jpg
    image_001.mp3
    image_002.png
  music/
    alarm_001.mp3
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
/images/<same-name>.mp3   optional image narration/audio, starts when that image is shown
/music/*.mp3              music alarm mode playlist
```

Generate `video.mjpg` and an optional MP3 track:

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

Add image-specific audio by placing an MP3 with the same base name next to the image:

```text
images/
  station.jpg
  station.mp3
```

When slideshow mode reaches `station.jpg`, `station.mp3` plays if audio output is enabled. After the MP3 finishes, the firmware waits 3 seconds before moving to the next image.

Add music alarm tracks under `music/`:

```text
music/
  wake_001.mp3
  wake_002.mp3
```

Music alarm mode displays the current time and plays `/music/*.mp3`. Long-press Pause still toggles audio output.

Raw image format:

```text
128 x 32
RGB565 little-endian
8192 bytes per file
left-to-right, top-to-bottom
```

# TRAINBOARD SD Card Example

Copy the contents of this folder to the SD card root.

Expected SD card layout:

```text
/
  images/
    A/
      image_001.jpg
      image_001.mp3
    B/
      image_002.png
  music/
    alarm_001.mp3
```

Runtime behavior:

```text
/images/<dir>/*.jpg             image mode playlist
/images/<dir>/*.jpeg            image mode playlist
/images/<dir>/*.png             image mode playlist
/images/<dir>/*.565             image mode raw RGB565 playlist
/images/<dir>/*.rgb565          image mode raw RGB565 playlist
/images/<dir>/*.tbv             image mode uses the first frame
/images/<dir>/<same-name>.mp3   optional image narration/audio
/music/*.mp3              music alarm mode playlist
```

Long-press Mode while viewing images to switch subdirectories. The display briefly shows the selected directory's first letter.
Image files placed directly in `/images` are ignored.
Directory switching prefers an image with the same base filename as the current image, including its same-name MP3 when present.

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

When slideshow mode reaches `station.jpg`, `station.mp3` plays if audio output is enabled. In automatic mode, the next image appears 3 seconds after the MP3 finishes.

Subdirectory order is stored in `/images/list.txt`, one directory per line. Missing names are removed, while unlisted directories are sorted and appended automatically.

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

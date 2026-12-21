# MyConvert

Android Kotlin batch media converter starter.

## Target ABIs
- `armeabi-v7a` (ARM 32-bit)
- `arm64-v8a` (ARM 64-bit)

## Included
- Source/output folder picker via Android Storage Access Framework.
- Batch processing filtered by extension or broad media set.
- MP4, MKV, MP3, WAV, AAC, GIF and compression profiles.
- Video CRF, resolution, audio bitrate.
- Sequential conversion; source files preserved.
- GitHub Actions build and ABI listing check.

## Build
Workflow: `.github/workflows/android.yml`
Local: `gradle assembleDebug`

FFmpeg dependency: `io.github.jamaismagic.ffmpeg:ffmpeg-kit-lts-16kb:6.1.7`

This starter is not device-QA tested yet. CI verifies native ABI entries in the resulting APK; test on a 32-bit and a 64-bit device before treating compatibility as confirmed. Retain FFmpegKit LGPL notices and comply with bundled licenses.

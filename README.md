# My Convert

Android Kotlin app for offline batch media conversion with FFmpegKit maintained Android fork.

## Features in this starter
- Select source folder and output folder using Android Storage Access Framework.
- Batch filter by extension or process supported media files in source folder.
- MP4/MKV video encoding, MP3/WAV/AAC audio output, GIF, CRF compression, resolution and audio bitrate controls.
- Sequential batch jobs; original inputs are preserved.
- GitHub Actions workflow at `.github/workflows/android.yml` builds debug APK and uploads it as an artifact.

## Build
Open with Android Studio or run:
```bash
gradle assembleDebug
```
GitHub Actions workflow uses Gradle installed on runner.

Dependency: `dev.ffmpegkit-maintained:ffmpeg-kit-full:8.1.9` (community maintained FFmpegKit continuation; see project license before distributing).

## Important
- This is a starter project, not yet fully QA-tested on physical Android devices.
- SAF source folder scans only immediate child files (not recursive subfolders).
- Android processing requires sufficient cache space for copied inputs and outputs.
- A conversion profile's codec availability depends on the bundled FFmpeg build.

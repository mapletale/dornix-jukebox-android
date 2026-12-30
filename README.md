# Dornix Jukebox for Android

A fifties jukebox for the music you own, on a tablet. This is the [desktop jukebox](https://github.com/mapletale/dj) brought to Android: the same C++20 code, Qt 6 and libmpv, and the same picture, with a touch screen instead of a mouse. It lies on its side only and does not turn upright.

![Records on the shelf](docs/pictures/shelf.jpg)

![A record is playing](docs/pictures/playing.jpg)

## Install

Android 9 or later. Take the APK for your processor from [Releases](https://github.com/mapletale/dornix-jukebox-android/releases), or from the last run of "Build" on the Actions tab:

| File | For |
| --- | --- |
| `dornix-jukebox-arm64-v8a.apk` | almost every tablet |
| `dornix-jukebox-armeabi-v7a.apk` | old and very cheap ones |
| `dornix-jukebox-x86_64.apk` | emulators and Chromebooks |

1. Open the file and allow the installation from this source.
2. Start the jukebox and touch "Choose folder".
3. Android opens a page called "All files access". Switch it on and go back.
4. Choose the folder with your albums. Android does not let programs take the whole memory or `Download`, so pick a folder like `Music`.

Why all files: the decoders open files by their paths, and Android does not count CUE sheets, DSD, APE and pictures of covers as music. The jukebox only reads, and it does not go online.

## Controls

| What | How |
| --- | --- |
| Flip through the records | swipe the shelf, or the scale with the letters |
| Play a record | touch it, or the button |
| Stop and go back | the Stop button, or Back |
| Another song | touch it in the list or on its groove, or swipe the record sideways |
| Seek | touch the scale |
| Pause | touch the label of the record |
| Volume | the buttons of the tablet |
| Settings | the lock at the bottom right |
| Leave | Back on the shelf goes to the home screen, swiping the program away closes it |

The music goes on when the screen is off or another program is open. The lock screen, the notification and the buttons of headphones control it. It pauses for a telephone call and when the headphones are pulled out. A keyboard works as on a computer: arrows, space, typing the name of an artist.

The jukebox speaks English. Behind the service door it can be switched to Russian. The names of records and songs may be in any language.

**[How to arrange your music in folders](docs/music.md)**

Formats: FLAC, ALAC, APE, WavPack, TTA, TAK, WAV, AIFF, DSD, WMA, MP3, AAC, Vorbis, Opus, Musepack, AC3, DTS and everything else FFmpeg can read. Files with copy protection do not play.

## Build

The "Build" workflow does everything on GitHub: it runs the tests, builds a package for each processor and drives it on emulators of tablets with Android 9, 14 and 16. By hand:

```sh
pipx install aqtinstall
aqt install-qt linux desktop 6.10 linux_gcc_64 -O ~/Qt
aqt install-qt all_os android 6.10 android_arm64_v8a -O ~/Qt -m qtimageformats
sdkmanager "ndk;27.2.12479018" "platforms;android-36" "build-tools;36.0.0"

~/Qt/6.10.*/android_arm64_v8a/bin/qt-cmake -B build-android -G Ninja \
  -DQT_HOST_PATH="$(echo ~/Qt/6.10.*/gcc_64)" \
  -DANDROID_SDK_ROOT="$ANDROID_HOME" -DANDROID_NDK_ROOT="$ANDROID_HOME/ndk/27.2.12479018"
cmake --build build-android --target apk
```

JDK 17 is needed. CMake downloads libmpv with FFmpeg from Maven Central and checks its sum.

**Signature.** Android installs an update only if it has the same signature as the version before. Put a key of your own into the secrets of the repository, `ANDROID_KEYSTORE_BASE64` and `ANDROID_KEYSTORE_PASSWORD`. Without them every build is signed with a new key, and the old version has to be removed first.

**A new release.** Change the version in `CMakeLists.txt`. On the Actions tab open "Build", press Run workflow and tick "Publish a release", or create a tag such as `v1.0.1`.

## How it works

| Folder | What is inside |
| --- | --- |
| `src/audio` | the player, the meter for the lights and the mechanical sounds |
| `src/library` | from folders to records: tags, CUE sheets, covers, the librarian |
| `src/system` | settings, log, crashes, the bridge to Java |
| `src/ui` | the jukebox: `machine` is in charge, the other files draw their parts |
| `android` | the manifest and the Java side: the window, the services, the permission |
| `tests` | checks that need no screen, and a script that drives the program on an emulator |

What differs from the computer:

- **Only on its side.** The manifest asks for `userLandscape`. Android keeps to that as long as the program targets an API below 36. For API 36, which Google Play demands for new programs since August 2026, it needs the property that is already in the manifest. For API 37 Android turns every program on a tablet, except games, and the upright layout of the desktop version would show.
- **The librarian**, who reads tags and covers, is an Android service in a process of its own. A damaged file can only bring down the librarian, which then starts again and goes around that file.
- **The guard** is gone, since Android does not let a program start itself. After a crash the next start puts the needle back where it was.
- **The lights** follow a meter of our own, because libmpv for Android comes without the filter that measures loudness.
- **PlaybackService** keeps the music going out of sight and talks to the lock screen, the headphones and other programs that want to be heard.

## Tests

On Linux, without Android: install `qt6-base-dev libqt6opengl6-dev qt6-image-formats-plugins libmpv-dev libavformat-dev libavcodec-dev`, then

```sh
cmake -B build -G Ninja && cmake --build build && ctest --test-dir build -j4
JUKEBOX_PICTURES=/tmp/pictures ./build/machine-test   # to see what it sees
```

On an emulator or a rooted tablet: `tests/emulator/music.sh music && tests/emulator/drive.sh the.apk music results`.

The log is `files/jukebox.log` in the folder of the program. `adb shell setprop debug.jukebox.render raster` (or `gl`) chooses how to draw.

## Licence

GNU General Public License, version 3 or any later one, see `LICENSE`. Third-party components are listed in `THIRD-PARTY.txt`.

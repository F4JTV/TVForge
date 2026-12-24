# TVForge

DVB-T / DVB-T2 / DVB-S / DVB-S2 and analogue TV (PAL B/G, SECAM L / L') test
transmitter for the HackRF, written in C++17 with a Qt 6 / QML interface, for
Linux, Windows and Android. TVForge was called DVBGen up to version 1.4: its
settings are imported automatically on the first start.

TVForge takes a picture source (webcam, video file, test pattern or network stream),
encodes it into a standard DVB service and transmits it as a DVB-T, DVB-T2, DVB-S or
DVB-S2 signal through a HackRF. It can also replay an existing MPEG-TS file unchanged,
or transmit the source as an analogue PAL or SECAM channel with NICAM stereo,
teletext and WSS, or as amateur FM-ATV. It is meant for testing terrestrial and
satellite receivers, set-top boxes, TV sets and amateur DATV/ATV receivers
**through a coaxial cable**.

![TVForge on air](docs/screenshot.png)

## Features

**Sources**
- Camera and microphone: V4L2 + PulseAudio/PipeWire on Linux, DirectShow on
  Windows, the phone or tablet cameras and microphone on Android
- Video file (MP4, MKV, MOV, AVI, TS, ...) with looping
- MPEG-TS file sent as is (all services and tables kept), re-timed on its PCR,
  padded to the channel bitrate, looped seamlessly (PCR, PTS/DTS and continuity
  counters stay continuous)
- Test pattern: EBU colour bars, grey scale, clock, motion bar, and a 1 kHz beep
  synchronised with a white flash to check lip sync
- Network stream: UDP (unicast/multicast) or SRT, for example from OBS

**Encoding and multiplex**
- Video: MPEG-2, H.264/AVC, H.265/HEVC (FFmpeg, libx264, libx265)
- Audio: MPEG-1 Layer II, AAC-LC, AC-3, E-AC-3 (32 to 640 kbit/s depending on
  the codec)
- 720x576 (4:3 or 16:9), 1280x720 25/50p, 1920x1080 25/50p
- Constant-bitrate MPEG-TS at exactly the useful bitrate of the channel
- PSI/SI: PAT, PMT, SDT, NIT (terrestrial, T2 or satellite delivery system
  descriptor, logical channel number), EIT now/next, TDT and TOT. Receivers
  find the service with an ordinary channel scan.

**Modulation**
- DVB-T (EN 300 744): 2K/8K, QPSK/16-QAM/64-QAM, code rates 1/2 to 7/8,
  guard intervals 1/32 to 1/4, optional cell ID in the TPS
- DVB-T2 (EN 302 755), single PLP, SISO: FFT 1K to 32K, normal or extended
  carriers, QPSK to 256-QAM, rotated constellations, code rates 1/2 to 5/6,
  normal or short FEC frames, PP1 to PP8, all guard intervals, NM or HEM input,
  L1 in BPSK to 64-QAM. The T2 frame layout (data symbols, FEC blocks,
  time-interleaving blocks) is computed automatically or set by hand.
- Channel bandwidths 5, 6, 7 and 8 MHz (plus 1.7 and 10 MHz in DVB-T2), and
  1, 2, 3 and 4 MHz DVB-T for amateur DATV
- Optional 2x oversampling with a half-band filter for a cleaner spectrum
- DVB-S (EN 300 421): QPSK, code rates 1/2 to 7/8, roll-off 0.35
- DVB-S2 (EN 302 307-1, broadcast profile, one transport stream): QPSK, 8PSK,
  16APSK and 32APSK, all 28 MODCODs (code rates 1/4 to 9/10), normal or short
  FEC frames, pilots, roll-off 0.35, 0.25 or 0.20, PL scrambling code
- Satellite symbol rates from 25 kS/s (DATV) to 10 MS/s, root-raised-cosine
  pulse shaping
- Presets for common broadcast configurations, and a *DATV / ATV* menu of
  complete amateur television presets (see below)

**Analogue TV** (625 lines, 25 frames/s)
- PAL B/G (negative modulation, FM sound at +5.5 MHz with 50 us pre-emphasis)
- SECAM L (positive modulation, AM sound at +6.5 MHz), and SECAM L' for French
  VHF Band I (inverted spectrum, sound carrier below the vision carrier)
- Colour can be switched off (monochrome)
- NICAM 728 digital stereo at +5.85 MHz (EN 300 163), in both systems
- Teletext (level 1): an index page, a test page with colours, mosaics and
  double height, a technical page with the channel parameters, and subtitles
  on page 888; the service name is shown in the page header
- Widescreen signalling on line 23 (EN 300 294), 4:3 or 16:9 anamorphic
- Vestigial sideband filtering, RF levels and carrier ratios of
  ITU-R BT.1701
- FM-ATV (amateur television): PAL video frequency-modulated with the
  CCIR 405-1 pre-emphasis, 4 to 12 MHz/V (8 MHz/V as in ITU-R F.276), FM sound
  subcarrier at 5.5, 6.0 or 6.5 MHz, teletext and WSS, at 20 Msps

**RF**
- European VHF Band III (channels 5 to 12, 7 MHz) and UHF (21 to 69, 8 MHz)
  channel plans, or any frequency the HackRF can tune, with a fine offset
- Analogue channel plans: CCIR VHF Band I (E2 to E4), Band III (E5 to E12) and
  UHF for PAL B/G; French L2 to L4 (L'), L5 to L10 and UHF for SECAM L
- Satellite modes: any frequency, typically in the 950-2150 MHz IF band of a
  satellite receiver, with the LNB local oscillator used for the NIT
- TX gain, RF amplifier and digital back-off adjustable while on air
- Live spectrum, buffer levels, modulator load, underflow and clipping counters
- Alternative output to an 8-bit IQ file for `hackrf_transfer` or analysis

## Requirements

- Linux: Ubuntu 24.04 or later, Debian 12 or later and their derivatives
  (x86-64 or arm64) for the native build and the .deb package; Ubuntu 22.04
  or later (x86-64) for the AppImage
- Windows 10 or 11, 64-bit
- Android 9 or later (64-bit ARM), with USB OTG (host) support
- A HackRF One (or compatible) with recent firmware
- A multi-core CPU. The modulator alone runs at least twice as fast as real
  time in every mode on a 2-core 2.1 GHz CPU; the video encoder needs the
  rest (HEVC in particular needs a fast CPU for real time). On a phone, prefer
  H.264, 576i pictures and the narrower modes.

## Build and packages

| Platform | Script | Result |
|---|---|---|
| Linux (Ubuntu 24.04+, Debian 12+) | `./build.sh` | `build/tvforge` |
| Linux, Debian package | `./make_deb.sh` | `tvforge_1.5.0~ubuntu24.04_amd64.deb` (named after the distribution it was built on) |
| Linux, AppImage (Ubuntu 22.04+) | `./make_appimage.sh` | `TVForge-1.5.0-x86_64.AppImage` |
| Windows (Visual Studio 2022 or 2026) | `build_windows.bat` | `dist\TVForge-1.5.0-win64-setup.exe` and `dist\TVForge-1.5.0-win64-portable.zip` |
| Android | `./build_android.sh` | `TVForge-1.5.0-arm64-v8a.apk` |

### Linux

```bash
./build.sh --install-deps   # installs the build dependencies with apt, then builds
./build.sh                  # later builds
```

The binaries are `build/tvforge` (application) and `build/tvforge-tsmod`
(offline modulator).

### Debian package

```bash
./make_deb.sh [--install-deps]
sudo apt install ./tvforge_1.5.0~ubuntu24.04_amd64.deb
```

The distribution (`ID` and `VERSION_ID` of `/etc/os-release`) is part of the
package version and file name, for example `tvforge_1.5.0~debian12_arm64.deb`:
each package depends on the Qt and FFmpeg libraries of the distribution it
was made on (computed with `dpkg-shlibdeps`), so build it on each
distribution you need. The package installs `tvforge`, `tvforge-tsmod`, a
desktop entry and the icon, and replaces the old `dvbgen` package.

### AppImage (Ubuntu 22.04 and later)

Ubuntu 22.04 has FFmpeg 4.4 and Qt 6.2, too old for TVForge, so the AppImage
carries its own FFmpeg 7.1 (built from source with x264, x265, SRT, dav1d) and
Qt 6.8 (downloaded with aqtinstall). Build it on Ubuntu 22.04, the oldest
system it has to run on, or in a container:

```bash
./make_appimage.sh --install-deps   # on Ubuntu 22.04
./make_appimage.sh --docker         # on any Linux machine with Docker
chmod +x TVForge-1.5.0-x86_64.AppImage && ./TVForge-1.5.0-x86_64.AppImage
```

`--system-qt` uses the Qt packages of the build machine instead of
downloading Qt (Qt 6.4 or later, so not on Ubuntu 22.04). If the AppImage does
not start, install `libfuse2` or run it with `--appimage-extract-and-run`.
The HackRF udev rules still come from the system (`sudo apt install hackrf`).

### Windows

Install Visual Studio 2022 or 2026, or its Build Tools (workload "Desktop
development with C++", which includes CMake, Ninja and vcpkg), Qt 6.5 or later
for MSVC 2022 64-bit (Qt online installer) and, for the installer, Inno Setup
6.3 or later. Then, in the **x64 Native Tools Command Prompt for VS**:

```bat
build_windows.bat C:\Qt\6.8.3\msvc2022_64
```

vcpkg builds FFmpeg (with x264, x265, SRT, dav1d), FFTW, libusb and pthreads
from `vcpkg.json`: the first build is long and needs an Internet connection,
the next ones take the libraries from the vcpkg cache. The `builtin-baseline`
of `vcpkg.json` is the vcpkg release the library versions come from
(2026.10.16: FFmpeg 9.0.2); the vcpkg shipped with Visual Studio refuses a
manifest without it. The script deploys Qt with `windeployqt` and writes in
`dist\`:

- `TVForge\`: the program, ready to run
- `TVForge-1.5.0-win64-setup.exe`: installer (Start menu entry, uninstaller)
- `TVForge-1.5.0-win64-portable.zip`: portable version. Because of the
  `portable.txt` file next to `tvforge.exe`, it keeps its settings in
  `TVForge.ini` and its data in `data\` beside the program and writes nothing
  to the registry, so it can run from a USB stick.

Cameras and microphones are DirectShow devices. libhackrf is built into the
program (`src/third_party/libhackrf`).

If a source file does not compile, the script still builds all the others and
writes every error to `build-win\errors.log`.

### Android

Needs Qt 6.8 or later for Android with the Qt Multimedia library and the
desktop Linux kit of the same version, the Android SDK and NDK, and a JDK. For
Qt 6.11: JDK 21, NDK 27.2.12479018, SDK platform android-36 and build-tools
36.0.0 (`sdkmanager "platforms;android-36" "build-tools;36.0.0" "ndk;27.2.12479018"`).
Qt Creator's Android setup (Preferences > Devices > Android) installs all of
them. On Linux:

```bash
./build_android.sh --detect      # shows the Qt, SDK, NDK and JDK it found
./build_android.sh               # arm64-v8a (phones); --abi x86_64 for the emulator
adb install -r TVForge-1.5.0-arm64-v8a.apk
```

The script finds everything by itself: the newest Qt with an Android kit
(registered in Qt Creator, or in `~/Qt`, `/opt/Qt`...), the SDK and JDK set in
Qt Creator or in the usual places (`~/Android/Sdk`, `/usr/lib/jvm`, Android
Studio's JBR), the NDK that this Qt version was built with, and the CMake and
Ninja of the Qt installer when none are installed. `QT_ROOT`,
`ANDROID_SDK_ROOT`, `ANDROID_NDK_ROOT` and `JAVA_HOME` force a choice. When
something is missing it prints the `sdkmanager` command that installs it.

The first run builds libusb, x264, x265, FFmpeg 7.1 and FFTW with the same NDK
(`packaging/android/build_deps.sh`, into `packaging/android/deps/`; they are
rebuilt automatically if the NDK changes). Without
signing variables the APK is signed with the Android debug key, which is fine
for your own devices; set `QT_ANDROID_KEYSTORE_PATH`,
`QT_ANDROID_KEYSTORE_ALIAS`, `QT_ANDROID_KEYSTORE_STORE_PASS` (and
`QT_ANDROID_KEYSTORE_KEY_PASS`) to sign with your own key.

![TVForge on a phone](docs/screenshot-mobile.png)

On the phone:

- Plug the HackRF in with a USB OTG adapter (or a USB-C to micro-USB OTG
  cable). Android offers to open TVForge; accept, and tick "always" so that
  the permission is not asked again. Otherwise TVForge asks for it on the
  first **Transmit**: allow it and press **Transmit** again.
- The HackRF draws up to about 500 mA from the phone; with the RF amplifier
  on, prefer a powered OTG hub.
- TVForge opens in full screen: swipe from the top or bottom edge to show the
  Android bars for a moment. The controls are sized for fingers (48 pixels or
  more), drop-down lists open at the bottom of the screen, and the TX gain and
  back-off have - and + keys. Held upright, the forms use one column.
- The interface is laid out in pages (Source, Encoding, Mode, RF, Signal)
  with the frequency and the **Transmit** button always visible. The screen
  stays on while transmitting.
- **Show the camera** on the Source page displays the camera without
  transmitting. The picture follows the orientation of the screen: hold the
  phone sideways, with automatic rotation on, for a 16:9 picture.
- Camera and microphone: the phone cameras (back, front, external USB);
  Android asks for the permissions the first time. Files are chosen with the
  system file picker (local storage, SD card, cloud drives). IQ recordings
  go by default to `Android/data/org.tvforge.app/files/Movies`, reachable from a PC
  over USB.
- Network sources: UDP, TCP, RTMP and HTTP (no SRT on Android).

### HackRF access

- **Linux**: the `libhackrf0`/`hackrf` package installs udev rules that give
  the `plugdev` group access to the HackRF. If TVForge reports that no HackRF
  is found:

  ```bash
  sudo usermod -aG plugdev $USER   # then log out and back in
  hackrf_info                      # must list the device
  ```

- **Windows**: recent HackRF firmware makes Windows load the WinUSB driver by
  itself. If TVForge finds no HackRF (or another driver was installed for it,
  for example by SDR software using a different driver), install WinUSB for
  "HackRF One" with [Zadig](https://zadig.akeo.ie/).
- **Android**: see above (USB OTG and the USB permission).

## Usage

1. Choose a **source**. For the webcam, pick the camera, capture size and
   microphone. For a file, browse to it. For the network, enter the URL
   (see below).
2. Set the **encoding**: codec, picture format and audio. *Auto* picks a
   video bitrate suited to the codec and picture size, limited to what the
   channel can carry.
3. Set the **service** names and identifiers if needed (they appear in the
   receiver after the scan; the LCN sets the channel number).
4. Choose **DVB-T**, **DVB-T2**, **DVB-S**, **DVB-S2** or **Analogue** and the
   parameters, or load a preset. The useful bitrate (or, in analogue, the
   carrier frequencies), sample rate, occupied bandwidth and frame layout are
   shown below. Invalid combinations are reported in red.
5. Choose the **channel** (or a custom frequency; for the satellite modes, the
   IF frequency, see below), then press **Start transmission**.
6. Raise the **TX gain** slowly while watching the receiver's signal level.

### Settings

All settings are saved automatically: in `~/.config/TVForge/TVForge.conf` on
Linux, in the registry (`HKEY_CURRENT_USER\Software\TVForge`) on Windows,
in `TVForge.ini` next to the program for the portable Windows version, and in
the app data on Android. The settings of DVBGen 1.x are imported on the first
start.

### Levels and safety

TVForge is designed for cabled tests only. Transmitting in the broadcast bands
over the air is not allowed without a licence.

- Always put fixed attenuators between the HackRF and the receiver (for
  example 30 to 40 dB), and start with TX gain 0 dB and the RF amplifier off.
- Typical DVB-T/T2 tuners work between about -75 dBm and -25 dBm at their
  input; more can overload or damage them.
- *Digital back-off* sets the average level of the signal against the 8-bit
  DAC full scale. 12 dB is a good compromise; if the clipping counter rises,
  increase it.

### Satellite receivers (DVB-S / DVB-S2)

A satellite receiver expects the signal of an LNB: the satellite transponder
converted to the 950-2150 MHz IF band. TVForge transmits directly on that IF.

- **Put a DC block between the receiver and the HackRF.** Satellite receivers
  feed 13 or 18 V to the LNB through the cable, which can destroy the HackRF.
  If the receiver allows it, also switch the LNB power off. Keep the
  attenuators as for the terrestrial tests (satellite tuners typically work
  between about -65 and -25 dBm).
- Set *Frequency* to the IF, for example 1250 MHz, and *LNB LO* to the local
  oscillator the receiver will use (9750 MHz for a universal LNB, low band,
  no 22 kHz tone). The receiver must then be tuned to IF + LO, here
  11000 MHz; this is also the frequency announced in the NIT. With *LNB LO*
  at 0, the NIT announces the IF itself (receivers with a direct IF input or
  an LO of 0).
- Turn the 22 kHz tone and DiSEqC off in the receiver, or make sure they
  select the LO entered in TVForge.
- Polarisation and orbital position only go in the NIT (some receivers check
  them during a network scan); the 13/18 V polarisation voltage is ignored.
- Most consumer receivers accept symbol rates from about 1 to 2 MS/s
  upwards. Lower rates are amateur DATV territory and need a DATV receiver.
- *PL scrambling* is the DVB-S2 Gold code number n of EN 302 307-1 (0 by
  default, which is what receivers expect unless told otherwise).
- With the HackRF limited to 20 Msps and at least 2 samples per symbol, the
  symbol rate goes up to 10 MS/s (about 15 MHz occupied with roll-off 0.35).
- Below about 1 MS/s the multiplex is small: use a low audio bitrate (the
  satellite DATV presets lower it automatically) and H.264 or HEVC. The
  encoding panel warns when too little is left for the video. On multiplexes
  under 2 Mbit/s, the PAT/PMT, NIT and EIT are repeated at the slower
  TR 101 290 rates (0.4 s, 5 s and 1.5 s) to save bitrate.

### Analogue TV (PAL B/G, SECAM L / L')

![Analogue PAL B/G with NICAM, teletext and WSS](docs/screenshot-analog.png)

Select the *Analogue* tab, then the system, band and channel. The HackRF is
tuned to the vision carrier and runs at 16 Msps (64 us lines of 1024 samples);
the picture is scaled to 576 active lines of 832 samples, 4:3 or 16:9
anamorphic, and the sound is resampled to 32 kHz. The encoding settings are
not used, and the *TS* source is not available. (FM-ATV, described in the
next section, runs at 20 Msps with 1039 x 576 pictures.)

| System | Band | Channels | Vision carrier | Sound |
|---|---|---|---|---|
| PAL B | VHF I | E2 to E4 | 48.25 to 62.25 MHz (7 MHz steps) | FM +5.5 MHz |
| PAL B | VHF III | E5 to E12 | 175.25 to 224.25 MHz (7 MHz steps) | FM +5.5 MHz |
| PAL G | UHF | 21 to 69 | 471.25 to 855.25 MHz (8 MHz steps) | FM +5.5 MHz |
| SECAM L' | VHF I | L2, L3, L4 | 55.75, 60.50, 63.75 MHz | AM -6.5 MHz |
| SECAM L | VHF III | L5 to L10 | 176.00 to 216.00 MHz (8 MHz steps) | AM +6.5 MHz |
| SECAM L | UHF | 21 to 69 | 471.25 to 855.25 MHz (8 MHz steps) | AM +6.5 MHz |

With NICAM, the digital carrier is 5.85 MHz from the vision carrier (below it
in L'). A custom vision carrier frequency can also be entered (with the L'
option for SECAM).

- **Receivers.** SECAM L uses positive vision modulation and AM sound: the TV
  or tuner must support System L (sold in France); a B/G-only set shows a
  negative, rolling picture and no sound. For colour, the set must decode
  PAL or SECAM accordingly; NICAM and teletext need a set that supports them.
- **Levels** (% of the peak carrier, ITU-R BT.1701): PAL B/G sync 100,
  blanking 76, peak white 12.5 (colours brighter than white are clipped at a
  3 % residual carrier, like a transmitter's white clipper); SECAM L sync 5,
  blanking 30, peak white 100. Sound carrier: B/G 13 dB below the peak vision
  (20:1); L 10 dB (10:1) without NICAM, 16 dB (40:1) with NICAM. NICAM: 20 dB
  (100:1) in B/G, 27 dB (500:1) in L (EN 300 163). In SECAM L without NICAM
  the vision carrier is 1.3 dB lower than with NICAM, to leave room for the
  stronger sound carrier.
- **Audio levels.** A full-scale (0 dBFS) sine gives +/-50 kHz FM deviation or
  100 % AM modulation, so a -18 dBFS (EBU alignment level) tone gives
  +/-6.3 kHz or 12.6 %. NICAM carries the samples with J.17 pre-emphasis, as
  the standard requires (the receiver de-emphasises them).
- **Analogue back-off** is counted from the signal peak: at 0 dB the highest
  peaks (vision carrier plus the sound and NICAM carriers) reach the DAC full
  scale. Very saturated colours in SECAM can go slightly beyond: if the
  clipping counter rises, add 1 dB.
- **Teletext pages:** 100 (index), 101 (test page: colours, mosaics, double
  height, flashing), 102 (technical information: system, channel, carrier
  frequencies, options), 888 (subtitles, in a box). The page header shows the
  first 8 characters of the service name, the date and the time.
- **WSS** signals "4:3 full format" or "16:9 full format (anamorphic)"
  according to the picture setting, so a widescreen set switches by itself.

### Amateur DATV and ATV

The *DATV / ATV* menu in the Modulation panel loads a complete configuration:
standard and parameters, frequency, picture and sound encoding (H.264 or HEVC
at 720x576 16:9 with AAC). The service name and the rest stay as they are: put
your callsign in *Service name*, as DATV operators do.

| Preset | Mode | Frequency |
|---|---|---|
| QO-100 beacon | DVB-S2 QPSK 4/5, 1.5 MS/s | 10491.50 MHz (IF 741.50 MHz, LO 9750 MHz) |
| QO-100 wide | DVB-S2 QPSK 2/3, 1 MS/s | 10494.75 MHz (IF 744.75 MHz) |
| QO-100 narrow (nets) | DVB-S2 QPSK 2/3, 333 kS/s | 10499.25 MHz (IF 749.25 MHz) |
| QO-100 very narrow | DVB-S2 QPSK 3/4, 125 kS/s | 10497.00 MHz (IF 747.00 MHz) |
| QO-100 uplink | DVB-S2 QPSK 2/3, 333 kS/s | 2409.75 MHz |
| 70 cm DATV | DVB-S2 QPSK 2/3, 333 kS/s | 437.00 MHz |
| 23 cm DATV | DVB-S2 QPSK 2/3, 1 MS/s | 1255.00 MHz |
| 23 cm DATV | DVB-S QPSK 3/4, 2 MS/s | 1280.00 MHz |
| 13 cm DATV | DVB-S2 QPSK 3/4, 2 MS/s | 2380.00 MHz |
| 70 cm DATV | DVB-T 1 MHz QPSK 1/2, 2K, GI 1/32 | 437.00 MHz |
| 23 cm DATV | DVB-T 2 MHz QPSK 2/3, 2K, GI 1/32 | 1255.00 MHz |
| 70 cm DATV | DVB-T2 1.7 MHz QPSK 1/2, 8K, GI 1/8, PP2 | 437.00 MHz |
| 70 cm AM-ATV | PAL B/G, FM sound 5.5 MHz | vision 434.25 MHz |
| 23 cm FM-ATV | PAL, 8 MHz/V, sound subcarrier 6.5 MHz | 1280.00 MHz |
| 13 cm FM-ATV | PAL, 8 MHz/V, sound subcarrier 6.5 MHz | 2380.00 MHz |

- **Frequencies.** QO-100: wideband transponder bandplan (BATC / AMSAT-DL,
  version 3); the QO-100 receive presets transmit the downlink as it comes out
  of an LNB with a 9750 MHz LO, for receivers such as the MiniTiouner, Ryde or
  Winterhill. Terrestrial: IARU Region 1 segments (70 cm DATV centred on
  437 MHz, AM-ATV vision carrier in 434.0-434.5 MHz; 23 cm (D)ATV in
  1243.25-1260 and 1272-1291 MHz; 13 cm ATV in 2370-2392 MHz). National band
  plans and licence conditions take precedence: check yours.
- **DVB-S2** presets use normal frames without pilots (what most DATV
  transmitters use), roll-off 0.35.
- **DVB-T 1 and 2 MHz** are DVB-T scaled down (sample rate 8/7 of the
  bandwidth, with 2x oversampling to stay above the HackRF minimum of 2 Msps).
  Receivers must support these bandwidths (amateur DATV receivers do; TV
  tuners do not). The NIT announces 5 MHz, the smallest value it can carry.
- **FM-ATV**: the video deviation is given for 1 V (sync tip to peak white)
  at the 1.5 MHz cross-over frequency of the CCIR 405-1 pre-emphasis; low
  frequencies (sync, flat areas) deviate 3.5 times less, so 8 MHz/V gives
  +/-1.1 MHz for the sync and white levels and about 14 MHz of occupied
  bandwidth (99 % of the power). The sound subcarrier (FM, +/-50 kHz, 50 us)
  deviates the main carrier by 0.2 times its frequency (first sidebands 20 dB
  below the carrier). Receivers need the CCIR 405-1 de-emphasis (satellite
  and FM-ATV receivers have it).
- **On the air**: the presets are also usable with a filter and an amplifier
  by a licensed radio amateur, within the licence conditions. The HackRF
  output has harmonics and spurious signals: always filter it before an
  amplifier and an antenna.

### Streaming from OBS

In OBS: *Settings > Output > Output Mode: Advanced > Recording > Type: Custom
Output (FFmpeg)*, *FFmpeg Output Type: Output to URL*, container `mpegts`, and
for example:

- UDP: `udp://<TVForge PC>:1234?pkt_size=1316`, with `udp://@:1234` in TVForge
- SRT: `srt://<TVForge PC>:9000`, with `srt://:9000?mode=listener` in TVForge

TVForge decodes the stream and re-encodes it for the channel, so any bitrate
and codec accepted by FFmpeg can be used. Use a short keyframe interval
(1 to 2 s) in OBS so that TVForge starts quickly.

### Replaying a transport stream

The *TS* source sends a recorded multiplex without re-encoding. The useful
bitrate of the selected modulation must be higher than the bitrate of the
file; TVForge warns when it is not. Null packets of the file are removed and
the stream is padded again for the channel. In a multiplex with several
programmes, each programme keeps its own clock (PCR).

Off-air captures usually start in the middle of a group of pictures: when
the file loops, receivers show a short glitch until the next key frame.

Test streams that can be used:

- DVB-T test streams by Ron Economos, one per DVB-T mode, with a TS bitrate
  that fills the channel exactly (GI 1/32), listed in
  <https://github.com/drmpeg/dtv-utils>.
- Off-air captures of whole multiplexes (France, Poland, Italy, UK,
  Australia...) in the TSDuck streams repository: <https://tsduck.io/streams>.

### Recording IQ instead of transmitting

Set *Output* to *IQ file*. The file holds signed 8-bit interleaved I/Q
samples at the displayed sample rate (about 1.1 GB per minute for an 8 MHz
channel). It can be played later with:

```bash
hackrf_transfer -t tvforge.cs8 -f 474000000 -s 9142857 -x 0
```

In the satellite modes the sample rate is a whole number of samples per
symbol (for example 20 Msps for 5 MS/s). In analogue the sample rate is
16 Msps (about 1.9 GB per minute; 20 Msps in FM-ATV) and the file is centred
on the vision carrier. `tools/ana_rx.py` (Python, numpy and scipy) decodes such a recording
and checks it: sync structure, levels, colour bars of the test pattern, WSS,
teletext, FM/AM sound and NICAM, for example
`python3 tools/ana_rx.py rec.cs8 pal --nicam --teletext --wss "4:3 full format"`
(or `fm --fm-deviation 8e6 --subcarrier 6.5e6` for FM-ATV).

### Offline modulator

`tvforge-tsmod` turns a TS file into complex float IQ without a HackRF:

```bash
tvforge-tsmod --in mux.ts --out mux.cf32 --std t2 --fft 5 --ext 1 --gi 0 --pp 6 \
             --cons 3 --rate 2 --l1 3 --blocks 20
```

or, for DVB-S2 8PSK 2/3 with pilots at 5 MS/s:

```bash
tvforge-tsmod --in mux.ts --out mux.cf32 --std s2 --sr 5000000 --cons 1 --rate 5 \
             --pilots 1 --blocks 50
```

Run it without arguments to list the options.

## Technical notes

- The DVB-T and DVB-T2 transmitter chains are the gr-dtv blocks of
  GNU Radio, compiled with a small compatibility layer instead of the GNU
  Radio runtime (`src/third_party/gr-dtv`). Their output was checked sample
  by sample against GNU Radio 3.10 for 6 DVB-T and 6 DVB-T2 configurations
  covering all constellations, code rates and FFT sizes (difference at the
  float rounding level). The hot blocks (energy dispersal, Reed-Solomon,
  inner coder, bit interleaver) use lookup tables that give the same output.
- The DVB-S chain is made of the same gr-dtv blocks as GNU Radio's
  `dvbs_tx` example (energy dispersal, RS(204,188), convolutional interleaver,
  punctured convolutional code, QPSK mapping) and the DVB-S2 chain of the
  gr-dtv DVB-S2 blocks (BB header and scrambler, BCH, LDPC, bit interleaver,
  mapping, PL framing with pilots and scrambling). Both were checked symbol
  by symbol against GNU Radio 3.10: 5 DVB-S code rates and 7 DVB-S2
  configurations covering every constellation, both frame sizes, pilots and
  Gold codes.
- The RF output of the satellite modes was also checked with independent
  receivers:
  - a receiver written from the standards (matched RRC filter, symbol timing,
    then for DVB-S the GNU Radio receiver blocks: Viterbi, deinterleaver,
    Reed-Solomon, descrambler; for DVB-S2, PL header decoding and pilot
    descrambling). The MER of the 8-bit output is 36 to 45 dB;
  - leandvb from leansdr (a separate DVB-S/S2 implementation, with its own
    LDPC and BCH decoders): the 8-bit IQ files of the application decode
    back to exactly the transmitted TS for every DVB-S code rate and every
    DVB-S2 MODCOD (normal frames with pilots, short frames without), at
    125 kS/s to 10 MS/s. The one exception, QPSK 2/5 in short frames, is a
    leansdr defect: its own LDPC encoder does not follow EN 302 307 for that
    code, while the TVForge codewords satisfy the standard's parity checks.
  - To try leandvb on a recording, use its matched filter, for example
    `leandvb --standard DVB-S2 --sampler rrc --rrc-rej 30 --roll-off 0.35
    -f 4e6 --sr 1e6 --ldpc-bf 100 < iq.u8 > out.ts` (8-bit unsigned input:
    flip the sign bit of the `.cs8` samples).
- Satellite pulse shaping: root-raised-cosine filter spanning 20 symbols,
  with 2 to 4 samples per symbol (more at low symbol rates, to stay above the
  HackRF minimum of 2 Msps), applied in the IQ conversion thread.
- The analogue TV engine is hacktv by Philip Heron (GPL-3.0-or-later,
  `src/third_party/hacktv`), used as a library: one instance renders the
  picture lines (raster, colour, teletext, WSS), a second one the sound
  carriers (FM or AM, NICAM). The vestigial sideband filter is TVForge's
  (129-tap Kaiser-windowed complex FIR, AVX2 when the CPU has it). Picture
  rendering, VSB filtering and sound + summing run in three threads (FM-ATV:
  rendering, then FM modulation, in two threads). hacktv's integer filters
  also get an AVX2 version, chosen at run time (identical output). Changes
  to hacktv, marked "TVForge" in the code:
  - RF levels and carrier ratios of ITU-R BT.1701 and EN 300 163 (hacktv
    uses the System I peak white of 20 % for B/G, no residual carrier for L,
    and lower sound and NICAM carriers);
  - 257-tap FM pre-emphasis filters (hacktv's 65-tap ones lost up to 1.2 dB
    below 500 Hz);
  - a heap overflow in the SECAM colour tables and an out-of-bounds read in
    the block FIR filter (which made the SECAM output differ from run to
    run) are fixed; the block FIR is rewritten in direct form, with
    identical results;
  - the teletext header shows the service name instead of "hacktv".
- The analogue output was checked with an independent receiver written from
  the standards (synchronous detection with a Nyquist slope, PAL and SECAM
  decoders with the SECAM de-emphasis, WSS and teletext decoders, FM/AM
  demodulators, and a NICAM 728 decoder: DQPSK, frame alignment, PRBS,
  de-interleaving, scale factors from the parity bits, 10 to 14-bit
  expansion). On PAL B/G, SECAM L and SECAM L' recordings of the application:
  the 625-line sync structure (all 1250 half lines), 64 us lines and 4.7 us
  syncs; the EBU 75 % colour bars decode within 0.03 (PAL burst at
  +/-45 degrees, SECAM rest frequencies 4.250 / 4.406 MHz); the RF levels and
  carrier ratios above within 0.5 dB; WSS and the teletext pages decode with
  no Hamming or parity error; FM and AM sound demodulate the test tones; and
  NICAM decodes with no parity error, left and right on their own channels
  (more than 60 dB apart) at the expected J.17 levels, with noise at the
  14-bit quantisation floor.
- FM-ATV is rendered by one hacktv instance (from its satellite PAL-FM
  configuration: CCIR 405-1 pre-emphasis filter for 20 MHz, sound subcarrier
  added before the FM, hacktv's FM modulator run in a second thread), with
  the deviation, subcarrier and injection set by TVForge. The independent receiver (discriminator, CCIR
  405-1 de-emphasis written from the formula of ITU-R F.405-1) finds the
  625-line sync structure, the colour bars within 0.02 (which also checks the
  pre-emphasis at the colour subcarrier frequency), the deviation (8 MHz/V
  within 1 %), blanking at 30 % and a centred carrier, WSS and teletext, the
  subcarrier injection and the sound tone at the expected deviation.
- The DATV presets were checked end to end in the application: the RF output
  of every DVB-S and DVB-S2 preset decodes with leandvb, and the 1 MHz and
  2 MHz DVB-T presets with GNU Radio's DVB-T receiver, back to exactly the
  transmitted transport stream.
- The IFFTs use FFTW3 when it is available at build time.
- The transmit chain is a pipeline of threads, so that it uses several CPU
  cores: modulator front end (FEC; DVB-T2 FEC blocks spread over all cores),
  modulator back end (OFDM), IQ conversion (oversampling, 8-bit conversion,
  spectrum). The "Modulator load" shown is the busiest of these stages.
- The modulator threads and the HackRF USB thread run at normal priority;
  source capture, decoding, scaling and encoding run at a lower priority
  (nice +10).
- Before transmission starts every buffer of the chain is filled (TS FIFO,
  modulator, IQ ring), so the transmission starts with the full margin.
- Real-time guard: if the video encoder cannot keep up once on air (picture
  too large or encoder speed too slow for the CPU), the video encoder is
  restarted without look-ahead and only part of the frames are encoded (shown
  as "Skipped frames"). The receiver shows each picture a little longer; the
  transport stream stays continuous, with no TS underflow.
- Live sources (camera, network) and video files are only scaled for the
  frames the encoder actually uses.
- The whole chain is clocked by the HackRF: the modulator pulls TS packets
  from a bounded FIFO, and the encoder blocks when the FIFO is full. Live
  sources are sampled (frames repeated or dropped, audio padded or trimmed),
  so there is no drift between the source clock and the transmitter.
- The T2 L1 signalling uses T2_system_id 0x8001 and cell ID 0; the NIT
  T2 delivery system descriptor carries the same values.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| *No HackRF found* | Check the USB cable, `hackrf_info`, and the `plugdev` group (Linux), the WinUSB driver (Windows, Zadig), the OTG adapter and the USB permission (Android). |
| Android: "Allow TVForge to use the HackRF" | Accept the Android USB dialog, then press **Transmit** again. |
| Android: camera stays on "No signal" | Allow the camera in Android settings > Apps > TVForge > Permissions. If the permission is given, the reason is written under the preview; `adb logcat -d \| grep TVForge:` shows the camera mode and the first picture. |
| Windows: camera not listed or "Camera: ..." error | Close other programs using the camera; choose another capture size or the MJPEG pixel format. |
| Ubuntu 22.04: `./build.sh` says FFmpeg 5.1 is needed | Use the AppImage (`./make_appimage.sh`). |
| USB underruns increase | USB bandwidth or CPU too low: disable 2x oversampling, use another USB port, close other programs. |
| TS underflows increase | The source does not deliver data fast enough (network stream interrupted, CPU fully used by other programs). |
| Skipped frames increase | The encoder is too slow for real time on this CPU: choose a faster encoder speed, a smaller picture or H.264 instead of HEVC. The transmission itself is not affected. |
| Modulator load above 100 % | The CPU cannot keep up even with the modulator split over several cores: close other programs, disable 2x oversampling, or choose a lower bitrate modulation. |
| Receiver finds no channel | Check the frequency and bandwidth, raise the gain, and make sure the receiver supports the chosen standard (many older boxes are DVB-T only). |
| Satellite receiver finds nothing | Check the DC block, that the receiver is tuned to IF + LNB LO with the same LO as in TVForge and no 22 kHz tone, and that the symbol rate is within its range (often 1 or 2 MS/s minimum). Use a manual transponder scan with the exact symbol rate. |
| "Not enough bitrate left for the video" | The multiplex is too small for the audio bitrate: lower the audio bitrate, or raise the symbol rate or code rate. |
| Picture freezes with the TS source | The file bitrate is above the channel capacity; choose a more efficient modulation. |
| Analogue: negative or rolling picture, no sound | The set is in the wrong system: SECAM L needs a System L (French) tuner, PAL B/G a B/G one. |
| Analogue: black and white picture | The set does not decode this colour system (PAL or SECAM), or *Colour* is off. |
| FM-ATV: picture too bright/dark or noisy | The receiver expects another deviation: try 4, 6 or 12 MHz/V. Satellite receivers used as FM-ATV receivers expect about 13 to 16 MHz/V and a 27 MHz IF bandwidth. |
| DATV receiver does not lock | Check the symbol rate and frequency (for QO-100 presets, the receiver's LNB offset must be 9750 MHz), and that it supports the mode (DVB-T 1/2 MHz and DVB-T2 need a receiver that handles them). |
| Analogue: "Repeated pictures" or "Sound gaps" increase | The source does not deliver frames or sound in time (CPU busy, network stream interrupted); the picture is repeated and silence inserted. |

## Licence

TVForge is free software under the GNU General Public License version 3 or
later (see `LICENSE`). It includes code from GNU Radio's gr-dtv module
(Copyright Free Software Foundation, Inc., and Ron Economos), also GPL-3.0,
and from hacktv (Copyright Philip Heron), GPL-3.0-or-later. The Windows and
Android builds include libhackrf (Great Scott Gadgets, BSD 3-clause), libusb
(LGPL-2.1), FFmpeg built with x264 and x265 (GPL), and FFTW (GPL).

Author: TVForge Contributors.

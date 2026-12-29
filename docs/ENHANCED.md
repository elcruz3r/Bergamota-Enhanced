# Bergamota Enhanced (Poco F1, iOS 18.7.8)

An unofficial, modified copy of [ry-diffusion/Bergamota](https://github.com/ry-diffusion/Bergamota), based on commit `11bca72`.
The port itself is the work of the Bergamota and [ios-sweet](https://github.com/dipa-studio/ios-sweet) authors. This copy adds a
few changes, tested on **one** Poco F1. Report problems with these changes here, not to the original project.

> [!WARNING]
> Experimental. Installing erases Android's user data. Back up your partitions first, never write the modem, EFS or persist
> partitions, and watch the temperature: this phone reached 50 C.

## What is different

State on 29 December 2026. "In use" means it is installed on the test phone.

### Boot screens (Enxerto)

| Change | Where | State |
|---|---|---|
| Dark theme for boot, fastboot and charging | `enxerto/bootui.c`, `fbui.c`, `artdraw.c` | in use |
| The 18 fills until iOS draws, then the picture fades into the lock screen | `enxerto/numfill.h`, kernel 1164 | in use |
| Halftone transition between screens (about 0.7 s) | `enxerto/trans.h`, host test `trans_test.c` | in use |
| Charging screen: battery, CPU and fastboot cards | `enxerto/charge*.c` | in use; the battery sensor may read about 5 C low |
| Charging screen is reachable from a PC (fastboot, Windows driver by itself) | `enxerto/msos.h`, `usb_dwc3.c` | in use |
| Menu with Volume Down without a cable, power off after 2 minutes without a cable | `enxerto/charge_mode.c` | in use, not tested by hand |

### Kernel (`xnu/patches-11215`)

| Patch | What it does | State |
|---|---|---|
| 1158 | Windows recognises the phone over USB | in use |
| 1159 | Right storage size; services that ask for it work again | in use |
| 1160 | Safari's JIT code rewritten once per place; video playback no longer kills `mediaplaybackd` | in use |
| 1161 | L3 cache clock follows the CPU | in use; a gain was not shown |
| 1162 | Video pictures are not reused before they were shown | in use |
| 1163 | Vibration, brightness, display and backlight really off | in use; needs the boot-args below |
| 1164 | Boot picture fades into iOS | in use |
| 1165 | A GPU recovery no longer ends in a kernel panic | in use; a recovery from a real hang was not seen yet |

Boot-args of the installed image, on top of the usual ones: `bergamotawlan=5 bergamota80211=3 bergamotawlandelay=30` (Wi-Fi; also needs
`tools/adt-wlan.py`), `bergamotahaptic=1 bergamotabl=1 bergamotasensors=3`, and `bergamotaddrmax=1` in place of 2 (memory at full speed).

`xnu/experimental/venus-bringup.patch` starts the hardware video codec's firmware. It decodes nothing and is not in the build.

### iOS side

| Change | Where | State |
|---|---|---|
| Services that hang or restart forever are off | `tools/renegade/launchd_quiet.py` | in use; Notes, App Store and Safari open because of it |
| Apps get their data folders back, or Safari crashes at launch | `tools/bergamotanet/lswadah.m` | in use |
| Brightness slider (and the sensors, once they are on) | `tools/bergamotanet/bergamota-bridge.c`, linked into `backboardd` | in use |
| Multi-threaded H.264 decoder | `gpu/cpu-video-decoder` (fetches FFmpeg, LGPL) | in use |
| Faster video colour conversion in Crimson | `gpu/crimson-yuv` | in use; the patch scripts only fit one libcrimson build |
| Volume grown to the whole `userdata`, 64 and 128 GB phones | `tools/bergamotanet/bergamotagrowroot.c` | in use |
| Settings icons and Metal wallpapers drawn by Crimson | `iconservicesagent`, PosterBoard and six posters linked with Crimson's inject | in use; no files here, they are Apple's programs |

## Known problems

- **The iOS volume can get damaged.** On 29 December 2026 the test phone stopped opening apps: launchd answered "spawn failed, error 111"
  because `/Applications` could not be listed. Two catalog nodes were empty and one was half old, half new, so some writes never reached
  the storage. The kernel had logged `hfs_mark_inconsistent` for hours before. Not known: the cause (storage driver, restarts, kernel
  panics, or a kernel under test). On a copy of the metadata the catalog could be rebuilt; the phone itself is not repaired yet.
  Watch the kernel log for that line, and stop using the volume when it appears.
- The GPU hung once in testing for an unknown reason. Crimson leaks about 12 MB of GPU memory each time an app is opened.
- The first lock screen after a boot may not react to touch until the touch driver starts. An earlier start is being tested.
- `networkserviceproxy` keeps about a third of one CPU core busy.
- No sound, camera, Bluetooth, calls, mobile data or GPS. A passcode cannot be set. Screen recording fails. Files shows nothing.
- Setup is skipped, and "Erase All Content and Settings" is untested: do not use it.

## Build

This repository holds source only. There are no ready images: a boot image contains Apple's device tree and Qualcomm firmware,
and the root image is Apple's iOS. Follow [Getting started](../README.md#getting-started) with your own files. The kernel patches and
the bootloader changes are picked up by the normal build.

To turn off the services listed above, patch the root image before flashing it (same size, in place):

```sh
python3 tools/renegade/hfsx.py ROOT.simg get /System/Library/xpc/launchd.plist launchd.orig
python3 tools/renegade/launchd_quiet.py launchd.orig launchd.new
python3 tools/renegade/simg_putfile.py ROOT.simg /System/Library/xpc/launchd.plist launchd.new
```

Add `--crimson-springboard` only when Crimson and `/usr/local/bin/sblaunch` are already installed and
`/private/var/tmp/crimson.app.com.apple.springboard` exists; otherwise SpringBoard does not start.

The iOS programs need the iPhoneOS SDK, clang and `ldid`, also on Linux:

```sh
clang -target arm64-apple-ios16.0 -isysroot $SDK -O2 -fobjc-arc -fuse-ld=lld -framework Foundation -framework Security \
  -framework CoreFoundation -lobjc tools/bergamotanet/lswadah.m -o lswadah && ldid -Stools/bergamotanet/lsplug.ents lswadah
cd gpu/cpu-video-decoder && ./unduh-ffmpeg.sh && SDK=$SDK ./bangun-ffmpeg.sh ios && SDK=$SDK ./bangun.sh
```

The decoder goes to `/System/Library/VideoDecoders/ExampleIPB.videodecoder`, an unused slot; delete that file to undo.

Start a new boot image from RAM first (`fastboot boot IMAGE`), and write it to `boot` only when it works.
To undo: put `launchd.orig` back the same way, and flash your previous boot image.

## License

MIT, with the exceptions in [NOTICE](../NOTICE). Not affiliated with Apple, Xiaomi, Qualcomm or the original authors.

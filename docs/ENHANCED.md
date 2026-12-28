# Bergamota Enhanced (Poco F1, iOS 18.7.8)

An unofficial, modified copy of [ry-diffusion/Bergamota](https://github.com/ry-diffusion/Bergamota), based on commit `11bca72`.
The port itself is the work of the Bergamota and [ios-sweet](https://github.com/dipa-studio/ios-sweet) authors. This copy adds a
few changes, tested on **one** Poco F1. Report problems with these changes here, not to the original project.

> [!WARNING]
> Experimental. Installing erases Android's user data. Back up your partitions first, never write the modem, EFS or persist
> partitions, and watch the temperature: this phone reached 50 C.

## What is different

| Change | Where | State |
|---|---|---|
| Windows recognises the phone over USB (missing zero-length packet) | `xnu/patches-11215/1158-…` | in daily use |
| Charging screen: battery, CPU and fastboot cards, coloured by temperature | `enxerto/charge*.c` | in use; the battery sensor may read about 5 C low |
| Charging screen is reachable from a PC (fastboot, Windows driver by itself) | `enxerto/msos.h`, `usb_dwc3.c` | in use |
| Restart into the phone's own fastboot without buttons | `enxerto/pmic.c`, `bergamota.c` | in use |
| Less load and heat after boot: `linkd` and `siriactionsd` off | `tools/renegade/launchd_quiet.py` | in use; Shortcuts and Siri suggestions stop working |
| SpringBoard drawn on the GPU (Crimson) from boot | `launchd_quiet.py --crimson-springboard` | in use; no measured fps gain |

Swiping the home screen measured about 28 to 44 fps, depending on heat and background load.

## Known problems

- Notes, Messages, FaceTime, App Store and TV stay on a blank screen, and Safari crashes. The cause is being looked for.
- No phone calls or mobile data. Bluetooth is off. Wi-Fi is not enabled in this set.
- Setup is skipped, and "Erase All Content and Settings" is untested: do not use it.

## Build

This repository holds source only. There are no ready images: a boot image contains Apple's device tree and Qualcomm firmware,
and the root image is Apple's iOS. Follow [Getting started](../README.md#getting-started) with your own files. The kernel patch and
the bootloader changes are picked up by the normal build.

For the lower background load, patch the root image before flashing it (same size, in place):

```sh
python3 tools/renegade/hfsx.py ROOT.simg get /System/Library/xpc/launchd.plist launchd.orig
python3 tools/renegade/launchd_quiet.py launchd.orig launchd.new
python3 tools/renegade/simg_putfile.py ROOT.simg /System/Library/xpc/launchd.plist launchd.new
```

Add `--crimson-springboard` only when Crimson and `/usr/local/bin/sblaunch` are already installed and
`/private/var/tmp/crimson.app.com.apple.springboard` exists; otherwise SpringBoard does not start.

Start a new boot image from RAM first (`fastboot boot IMAGE`), and write it to `boot` only when it works.
To undo: put `launchd.orig` back the same way, and flash your previous boot image.

## License

MIT, with the exceptions in [NOTICE](../NOTICE). Not affiliated with Apple, Xiaomi, Qualcomm or the original authors.

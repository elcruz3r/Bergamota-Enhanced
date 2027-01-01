# Bergamota Enhanced (Poco F1, iOS 18.7.8)

An unofficial, modified copy of [ry-diffusion/Bergamota](https://github.com/ry-diffusion/Bergamota), based on commit `11bca72`.
The port itself is the work of the Bergamota and [ios-sweet](https://github.com/dipa-studio/ios-sweet) authors. This copy adds a
few changes, tested on **one** Poco F1. Report problems with these changes here, not to the original project.

> [!WARNING]
> Experimental. Installing erases Android's user data. Back up your partitions first, never write the modem, EFS or persist
> partitions, and watch the temperature: this phone reached 50 C.

## What is different

State on 1 January 2027. "In use" means it is installed on the one test phone. "Not proven" means it is installed, but the case it is for has
not come up since, or was only imitated on a PC.

### Boot screens (Enxerto)

| Change | Where | State |
|---|---|---|
| Dark theme for boot, fastboot and charging | `enxerto/bootui.c`, `fbui.c`, `artdraw.c` | in use |
| The 18 fills until iOS draws, then the picture fades into the lock screen | `enxerto/numfill.h`, kernel 1164 | in use |
| Three looks for every screen of the bootloader (Newton, Bersih, Klasik) in three colours; in Bersih the whole screen fills | `enxerto/tema.c`, `huruf*.h`, kernel 1196 | in use; not every pair of look and colour was seen on the phone |
| The choice is kept: 4 KiB in one of the last two blocks of `boot`, by turns, with a checksum | `enxerto/simpan.h`, built with `STORE=1` | in use; four writes on the phone changed only those two blocks |
| Halftone transition between screens (about 0.7 s) | `enxerto/trans.h`, host test `trans_test.c` | in use |
| Charging screen: battery, CPU and fastboot cards | `enxerto/charge*.c` | in use; the battery sensor may read about 5 C low |
| Charging screen is reachable from a PC (fastboot, Windows driver by itself) | `enxerto/msos.h`, `usb_dwc3.c` | in use |
| Menu with Volume Down without a cable, power off after 2 minutes without a cable | `enxerto/charge_mode.c` | in use, not tested by hand |
| The charging screen really goes dark: the backlight driver is switched off too | `enxerto/pmic.c`, `charge_mode.c` | in use |
| Info page (in the menu; in Klasik with Volume Up on the charging screen): installed version, how iOS ended last time, battery; the end of the kernel log after a panic or a hang | `enxerto/charge.c`, `bergamota.c` | in use; the keys were not tried by hand |
| Boot menu (Volume Up on the charging screen in Newton and Bersih, or held at the POCO logo): start iOS, info, fastboot, look, colour, power off. Only a chosen look or colour is written; iOS starts after 30 s without a key, or the charging screen comes back | `enxerto/menu.c` | in use from the charging screen; from the logo **not tried by hand**. In Klasik the charging screen does not open it: use the logo, or `oem tema:newton` |
| A card with what goes over the cable: direction, name, MB, percent, speed | `enxerto/proses.h` | in use |
| A PC can read `boot` and `userdata`, the temperatures and the battery: `oem read`, `oem telemetri`, `oem status` | `enxerto/fastboot.c`, `storage.c`, `proses.h` | in use, read only |
| Fast storage check: many pieces in one command, as fingerprints or contents (`oem daftar`), and where the time goes (`oem waktu`) | `enxerto/daftar.h`, `ukur.h` | in use; see below |

The storage check reads the metadata of the iOS volume from outside. Through this bootloader it took 59 and 45 s; one command per piece took 312 s, and
the recovery OrangeFox 101 s. The copies were the same byte for byte. Only the phone's side is here; the script on the PC is not published, `daftar.h` describes
the format. The new bootloader does not make the start longer: 0.03 s more on average, two starts each, which is less than the difference between two
starts. Its newer texts are in Indonesian ("Nyalakan iOS" = start iOS, "Matikan HP" = power off), because these are the installed files. Holding
Power and Volume Down for the stock fastboot, and the change from the 18 to iOS, were not checked again with this version.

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
| 1165 | A GPU recovery no longer ends in a kernel panic | in use; one real hang was recovered |
| 1166 | The storage's write cache is emptied at power-off, unmount and sync | in use; files written right before a shutdown survived, twice |
| 1167 | `networkserviceproxy` no longer keeps 38 % of a core busy (Apple's network agents from xnu-12377) | in use |
| 1168 | Bluetooth beside Wi-Fi, faster modem start | in use, AirPods play |
| 1169 | Wi-Fi scan stores the channel the access point announces | in use |
| 1170 | Factory CPU limits: no more half clock above about 70 C (1.3 to 2.4-2.6 GHz, four cores busy) | in use, A75 cores capped at 75 % |
| 1171 | GPU memory shared with an IOSurface is left alone; a hang waited for in pieces is noticed | in use |
| 1172 | Network entitlement for WebKit and others: News articles load | in use |
| 1173 | Motion sensors stop while the screen is off | in use |
| 1174 | 24 MHz timebase as on an iPhone: audio and video run together (from HakiOS) | in use |
| 1175 | No more short black flashes when an app opens | in use |
| 1176 | GPU sleep after 2 s idle, can be switched while running | in use, about 0.11 W less with the screen off |
| 1177 | iOS is told there is no passcode; the Passwords app opens | in use; **no lock and no encryption** |
| 1178 | Volume and power keys no longer press themselves | in use |
| 1179 | No panic when the clock is set late, and no wrong byte from the PMIC's clock | in use |
| 1180 | Rare crashes at address 0 in many apps (libobjc needs an atomic load these cores lack) | in use, not proven |
| 1181 | iOS gets the battery's measured temperature instead of a fixed 25 C | in use |
| 1182 | Hot battery: less charging from 42 C, almost none from 48 C, a dimmer screen from 48 C | in use; every step was seen on the phone |
| 1183 | A modem that crashes right after its start is started once more | in use; tried with a crash made on purpose |
| 1184 | A finished power request is no longer taken for a timeout (it cost Wi-Fi and Bluetooth until a restart) | in use, not proven |
| 1185 | Raw reads and writes of `/dev/rufsroot0` are refused; a read stopped the kernel | in use; files still copy correctly, the refusal itself was not tried on the phone |
| 1186 | Full means full: no more 100 % at about 80 % when hot; iOS is told when the battery is empty | in use; the first part was seen on the phone, the shutdown was not tried |
| 1187 | The charge current comes back after a hot battery has cooled down, also when the charger refused writes before | in use, not proven (found in a simulation) |
| 1188 | 200 ms instead of 20 ms before the modem's memory is handed over; up to two more starts after a crash | in use; tried with two crashes made on purpose |
| 1189 | Leaving a network no longer crashes the modem; Wi-Fi off in Settings disconnects and stays off | in use, tried on the phone |
| 1190 | Wi-Fi joins again after an attempt the router left unanswered; a weak 5 GHz network no longer wins over a better 2.4 GHz one | in use; tried with failures made on purpose |
| 1191 | Threads that draw the interface use the fast cores first, while the screen is lit | in use; swiping went from 20.9 to 19.2 ms a picture; **power use not measured**, standing aside when the chip slows down from heat not proven |
| 1192 | One lock for everybody on the power chip's bus; the key driver read it without one | in use; failed key reads went from 42 in 3 minutes to none in 28; a long charge was not tried |
| 1193 | Charging control gives up after six refused writes in a row, not six since the start | in use, not proven (tried on a PC) |
| 1194 | The rear LEDs as a torch, off by itself after 300 s, when hot, on a fault and at shutdown | in use, needs `bergamotatorch=3`; the stops for heat and for a fault were not seen on the phone |
| 1195 | Wi-Fi power save while the screen is dark | in use; 0.17 W less with a dark screen, out of about 1.3 W (on USB power, three pairs in turns); a whole night on the battery was not measured |
| 1196 | The boot fill in the chosen colour, or over the whole screen | in use; needs `bergamotafb_isi=0 bergamotafb_warna=0xd7e98a` |

The patches come from the files the installed kernel was built from. Two parts of that kernel are not here: an unfinished GPS test, which is off, and a
shorter USB descriptor that 1158 makes unnecessary. The combination published here was compiled file by file, but never linked or started as such. 1186 to 1190 were applied to the files
of the kernel installed before them and gave exactly the files of the next one. For 1191 to 1194 the six files they touch were made with every patch here that
touches them, from the first to 1194; they are exactly the files the installed kernel was built from. The two files of 1196 were checked the same way; only a comment differs. 1195 adds the same lines as in the installed kernel, but the file around them is not the same: the GPS test is missing here. That file was compiled, but never ran in this form.

Boot-args of the installed image, on top of the usual ones:

- Wi-Fi and Bluetooth: `bergamotawlan=5 bergamota80211=3 bergamotawlandelay=30 bergamotabt=1 bergamotabtfast=1 bergamotabtibs=1 bergamotamsspace=0`; they also need `tools/adt-wlan.py`,
  `tools/adt-bluetooth.py` and Qualcomm's firmware from your own phone.
- Sensors, brightness, vibration, touch: `bergamotasensors=3 bergamotaslpisee=1 bergamotaslpikeep=1 bergamotabl=1 bergamotahaptic=1 bergamotatouchdelay=20`
- CPU, GPU, time: `bergamotacores=0xff bergamotalmh=1 bergamotacpufreq_big_max=75 bergamotagpuidle=2000 bergamotatb24=1`, and `bergamotaddrmax=1` in place of 2
- Torch: `bergamotatorch=3`; it also needs `tools/adt-torch.py`. `kern.bergamota_inti1=0` turns 1191 off while iOS runs.
- Looks: `bergamotafb_isi=0 bergamotafb_warna=0xd7e98a`. `kern.bergamota_wlan_ps=0` turns 1195 off while iOS runs.
- `serial=1` in place of 3: with 3 a kernel thread kept one core busy all the time.

`xnu/experimental/venus-bringup.patch` starts the hardware video codec's firmware. It decodes nothing and is not in the build.

### iOS side

| Change | Where | State |
|---|---|---|
| Services that hang or restart forever are off | `tools/renegade/launchd_quiet.py` | in use; Notes, App Store and Safari open because of it |
| Apps get their data folders back, or Safari crashes at launch | `tools/bergamotanet/lswadah.m` | in use |
| Brightness slider, sensors, Auto-Brightness, crash at start fixed | `tools/bergamotanet/bergamota-bridge.c`, linked into `backboardd`; `mg-ambient-light.py` makes Settings show the switch | in use; Auto-Brightness tried with simulated light only |
| No black bands in the picture an app opens with | `tools/bergamotanet/snapshot-wait.c`, part of the bridge | in use |
| Multi-threaded H.264 decoder | `gpu/cpu-video-decoder` (fetches FFmpeg, LGPL) | in use |
| Screen recording: H.264 encoder on the CPU, and BGRA pictures for `replayd` | `gpu/cpu-video-encoder` (fetches OpenH264, BSD) | in use; 61 s at 32.6 frames a second |
| Faster video colour conversion in Crimson | `gpu/crimson-yuv` | in use; the patch scripts only fit one libcrimson build |
| Apps with a GPU open much faster (SpringBoard's GPU start 5.8 to 0.4 s, Freeform 2.8 to 0.25 s, Maps 2.4 to 0.08 s) | `gpu/crimson-patches/turnip-startup.py` | in use |
| Out of GPU memory, or a lost GPU: the program starts again instead of a broken screen | `gpu/crimson-patches/turnip-oom*.py`, `turnip-device-lost.py` | in use, not proven |
| Real crash reports from `backboardd`; an app closed quickly keeps its GPU | `gpu/crimson-patches/inject-*.py` | in use; tried with Photos and Notes |
| GPU for Maps, Freeform, Photos and its editor, Notes, screenshots, wallpaper blur | see [Apps with a GPU](#apps-with-a-gpu) | in use; home screen swipe went from 44 to 57-60 frames a second |
| The Auto button in Photos | `gpu/crimson-patches/photos-auto.py` | in use |
| Sound route to Bluetooth headphones | `tools/bergamotanet/audio-route.sh` (builds HakiOS's plug-in) | in use with AirPods |
| The Torch button in Control Center | `tools/bergamotanet/torch.m`, linked into `cameracaptured`; see [Torch](#torch) | in use; on, off, brightness, off after 5 minutes, and off when `cameracaptured` or SpringBoard dies were tried on the phone |
| Settings survives connected AirPods | `tools/bergamotanet/settings-icons.m`, linked into Settings | in use |
| HFS+ journal on the root volume | `tools/bergamotanet/bergamotajournal.c` | in use since 30 December |
| Install your own apps | `tools/sideload` | the original was used for a test app of ours; this English copy passed its PC test only |
| Volume grown to the whole `userdata`, 64 and 128 GB phones | `tools/bergamotanet/bergamotagrowroot.c` | in use |
| Settings icons and Metal wallpapers drawn by Crimson | `iconservicesagent`, PosterBoard and six posters linked with Crimson's inject | in use; no files here, they are Apple's programs |

## Known problems

- **Your data is at risk.** The iOS volume of the test phone was damaged on 29 December 2026: `/Applications` could not be listed, because parts of the
  catalog never reached the storage. It was repaired from a PC. The metadata was damaged twice more after a forced power-off or a panic. Since then
  power-off empties the write cache (1166) and the volume has a journal, which was replayed once after a panic and left the volume clean. The journal
  protects the file system, **not the contents of files**. Watch the kernel log for `hfs_mark_inconsistent` and stop using the volume when it appears.
- **Nothing is protected.** No passcode, no encryption; saved passwords can be read by anyone with the phone. The bootloader gives the iOS volume
  to any PC on the cable (`oem read`), as a recovery system on an unlocked phone does.
- **The battery drains with the screen off**, about 13 % per hour (measured once, 100 to 19 % in about six hours, mostly screen off). That is about 1.6
  to 2 W. The cause is not known. Screen off only turns the light and panel off; the CPU never sleeps deeply.
- **Wi-Fi was sometimes missing after a start**, in 3 of roughly 40. Two causes were found: the modem's firmware crashed while it started (now started
  again up to two times, 1183 and 1188), and a finished power request was taken for a timeout (1184). The phone recovers from such a crash now; that
  the crash itself is gone is not shown. If Wi-Fi is missing, restart the phone.
- Wi-Fi came back after every disconnect tried with the present kernel (1189, 1190). A router that drops the phone while data is on its way was not seen
  since, so that case is not proven.
- The GPU hung four times so far; the cause is not known. The screen can stay broken until a restart; the automatic recovery is not proven.
- Turning the phone works, but the animation is torn and shows only 4 to 6 pictures. It has also run out of GPU memory twice (screen frozen for seconds).
- **The phone gets hot**, 43 to 49 C at the battery in normal use. iOS's own thermal control does nothing here. The kernel now charges less and dims the
  screen when the battery is hot (1182), but it does not slow the CPU or GPU, and it only works while iOS runs: in OrangeFox the battery reached 52 C
  while charging.
- **When hot, charging stops at about 80 %.** Above 45 C the charger chip lowers its own voltage limit; this protects the battery and is left alone. iOS
  shows the real percentage then (1186).
- **An empty battery**: iOS is now told in time to shut down in good order (1186), but this was never tried on the phone. Charge it in time.
- **Torch**: a new brightness shows slightly late, and levels 3 and 4 look alike (the driver has six steps). Installing iOS again removes the button; run the
  installer again.
- **1191 and the battery**: whether the fast cores cost more power was not measured. `kern.bergamota_inti1=0` is the old behaviour, until the next start.
- A photo once opened black in Photos; it did not happen again.
- 41 of 42 of Apple's apps tried opened without a crash of their own (Measure crashes), but the main function of 17 is blocked, for example App Store
  ("Cannot Connect"), Weather and Shortcuts. Some background services and widgets crash.

Not working:

- Camera, calls, SMS, mobile data, hotspot, the main speaker, the phone's microphone and the headphone jack. The speakers were only tried in test images.
  The microphone of AirPods was not tried.
- GPS: the engine answers in tests, iOS gets nothing. Vibration: the motor works, iOS does not use it yet.
- The hardware video decoder decoded H.264 correctly in test images; no app uses it yet.
- Passcode, push notifications, iMessage, FaceTime, App Store, AirDrop, Siri suggestions. From reading the code, Apple's services refuse a device that
  is not a real iPhone. Signing in with an Apple ID was not tested.
- Files shows nothing. Setup is skipped, and "Erase All Content and Settings" is untested: do not use it.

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

### Bridge and small programs

`ld` is the one from [Theos](https://theos.dev)' Linux toolchain; `RENEGADE_LDID` may point at your own `ldid`.

```sh
cd tools/bergamotanet
clang -target arm64e-apple-ios16.0 -isysroot $SDK -O2 -c bergamota-bridge.c -o bridge.o
ld -arch arm64e -platform_version ios 16.0 16.5 -syslibroot $SDK -fixup_chains -lSystem -dylib -lobjc -framework CoreFoundation -framework IOKit \
  -install_name /usr/local/lib/bergamota-sensorbridge.dylib bridge.o -o bergamota-sensorbridge.dylib
ldid -S bergamota-sensorbridge.dylib && python3 ../renegade/pacstrip.py --sign bergamota-sensorbridge.dylib   # link it as docs/SENSORS.md says
clang -target arm64-apple-ios16.0 -isysroot $SDK -O2 -fobjc-arc -fuse-ld=lld -dynamiclib -framework Foundation -lobjc \
  -install_name /usr/local/lib/settings-icons.dylib settings-icons.m -o settings-icons.dylib && ldid -S settings-icons.dylib
```

Auto-Brightness also needs the file `/private/var/tmp/bergamota-bl.auto`. `mg-ambient-light.py` changes one answer in the phone's own `com.apple.MobileGestalt.plist`; keep a copy of that file.

### Journal

```sh
clang -target arm64-apple-ios16.0 -Os -ffreestanding -fno-stack-protector -fno-builtin -c bergamotajournal.c -o journal.o
ld -static -arch arm64 -platform_version ios 16.0 16.0 -e __start -o bergamotajournal journal.o
ldid -Sentitlements.plist bergamotajournal      # needs platform-application and com.apple.private.security.no-sandbox
```

On the phone, as root: `bergamotajournal lihat` shows the state, `nyala` turns the journal on, `mati` off. **Have a backup.** The kernel refuses with
errno 22 when the catalog is not a whole number of nodes, and `tools/renegade-rs` can write such a catalog (it rounds to blocks). On the test phone the
catalog was shortened offline by a tool that is not published, because it was made for that one volume.

### Screen recording

```sh
cd gpu/cpu-video-encoder && ./unduh-openh264.sh && SDK=$SDK ./bangun.sh ios
python3 ../../tools/renegade/root_tweaks18.py --link-dylib replayd /usr/local/lib/replay-bgra.dylib replayd.new     # replayd: from your own root
```

`enkoder-cpu.dylib` goes to `/System/Library/VideoEncoders/ExampleIPB.videoencoder` (an unused slot), `replay-bgra.dylib` to `/usr/local/lib/`, and
`ReplayKit.plist` replaces the one in `/System/Library/FeatureFlags/Domain/` (it only turns HEVC recording off). Keep the two originals.
Cisco's patent licence for H.264 covers the library Cisco distributes, not one you build.

### Apps with a GPU

`gpu/crimson-patches/build.sh` patches your own Crimson build and makes `poster.dylib`. An app gets a Metal device when its program is linked with it and
its switch file exists. The programs are Apple's: take them from your own root, keep the originals, and do not share the results.

```sh
gpu/crimson-patches/build.sh CRIMSON_OUT OUT                          # libturnip, crimson-inject and poster to /usr/local/lib/crimson/
python3 tools/renegade/root_tweaks18.py --link-dylib Freeform /usr/local/lib/crimson/poster.dylib Freeform.new
touch /private/var/tmp/crimson.app.com.apple.freeform                 # on the phone; delete it to undo
```

Used this way: Maps, Freeform, Photos (`com.apple.mobileslideshow`), `ScreenshotServicesService`, `SBRendererService`
(`com.apple.springboard.SBRendererService`). Notes and the Markup editor (`MarkupPhotoEditingExtension`) use the same file under
another name, `app.dylib`. After four launches in a row that end within about 4 seconds, an app starts once without a GPU, then with it again.

### Torch

The kernel needs 1194, the boot-arg `bergamotatorch=3` and a device tree with `/product/camera` (`tools/adt-torch.py IN.adt OUT.adt`). Then, with your own
`cameracaptured` from the root of iOS 18.7.8:

```sh
SDK=$SDK tools/bergamotanet/torch-build.sh cameracaptured OUT                        # OUT then holds an Apple program: do not share it
PHONE=root@ADDRESS tools/bergamotanet/torch-install.sh install OUT                   # then restart iOS normally; also: check, remove
tools/bergamotanet/torch-test.sh && tools/bergamotanet/torch-install-test.sh         # on a PC, without a phone
```

It replaces one iOS program and changes one stored answer (is there a flash?); the originals stay on the phone, and `remove` puts them back. When the library
does not start, `install` undoes itself. **Run it again after installing iOS again.** `touch /private/var/tmp/torch.off` and ending `cameracaptured`
switches it off without changing files. The code is the installed one with English names and messages; this copy of the installer passed its PC test only.

### Your own apps

`SDK=$SDK tools/sideload/build.sh`, then `tools/sideload/sideload.sh install App.ipa` and `remove App.app`. It refuses App Store downloads, extensions and
any name or bundle ID that already exists. The older `tools/bergamota-install-ipa.sh` deletes an app of the same name without asking.

Start a new boot image from RAM first (`fastboot boot IMAGE`), and write it to `boot` only when it works.
To undo: put `launchd.orig` back the same way, and flash your previous boot image.

## License

MIT, with the exceptions in [NOTICE](../NOTICE). Not affiliated with Apple, Xiaomi, Qualcomm or the original authors.

<p align="center">
  <img src="tools/identity/icon-512.png" width="168" alt="Bergamota">
</p>

<h1 align="center">Bergamota Enhanced</h1>

<p align="center">
  <b>Apple's iOS 18 on a Poco F1</b><br>
  Xiaomi <code>beryllium</code> · Qualcomm Snapdragon 845 · iOS 18.7.8 (22H352)
</p>

<p align="center">
  <img alt="iOS 18.7.8" src="https://img.shields.io/badge/iOS-18.7.8-1a5933?style=flat-square">
  <img alt="SpringBoard" src="https://img.shields.io/badge/SpringBoard-GPU%20(Crimson)-d7e98a?style=flat-square">
  <img alt="Kernel" src="https://img.shields.io/badge/kernel-Heartwood-161616?style=flat-square">
  <img alt="Host" src="https://img.shields.io/badge/host-macOS%20%7C%20Windows%20%2B%20WSL-555?style=flat-square">
</p>

<p align="center"><sub>The face of the project is Isaac Newton, after Godfrey Kneller's 1689 portrait (public domain), printed as a halftone. Identity: <a href="tools/identity/IDENTITY.md"><code>tools/identity/IDENTITY.md</code></a>.</sub></p>

> [!NOTE]
> **This is an unofficial enhanced copy** of [ry-diffusion/Bergamota](https://github.com/ry-diffusion/Bergamota) with extra changes for Windows, charging, heat and GPU use. What differs, what works and what does not: [docs/ENHANCED.md](docs/ENHANCED.md).

---

The Poco F1 boots the **unmodified iOS 18.7.8 userland of the iPhone XR** (`iPhone11,8`) to SpringBoard. It runs from its own UFS storage and is driven over USB from a Mac, or from a Windows PC with WSL. Four parts make that work, each named after a piece of the bergamot tree:

| | Part | What it does | Where |
| --- | --- | --- | --- |
| 🍋 | **Bergamota** | The macOS control plane. It shows phone status and the live kernel log, builds boot images, and runs the boot and flash queue. A second-screen Control Plane view also handles sideloading and media upload. | [`apps/Bergamota`](apps/Bergamota) |
| 🌿 | **Enxerto** | The bootloader ("graft"). Qualcomm ABL starts it from the `boot` partition. It inflates the kernel with the MMU on, hands it a device tree and boots it. It also has its own fastboot and an off-mode charging screen with battery and CPU temperature, which a PC can reach over fastboot without pressing buttons. | [`enxerto/`](enxerto) |
| 🪵 | **Heartwood** | The kernel: Apple's open-source XNU (xnu-11215, the iOS 18 generation) plus the patches for the Snapdragon 845 hardware, and this copy's own from 1158 on (USB on Windows, Bluetooth, CPU limits, a 24 MHz clock, battery heat protection, safe power-off, video, brightness, GPU recovery). It is built by GitHub Actions. | [`xnu/patches-11215`](xnu/patches-11215) |
| 🏴 | **Renegade** | The patcher. It rewrites every arm64e Mach-O and the whole dyld shared cache so they run on a CPU without pointer authentication. It then builds the flashable iOS root image. | [`tools/renegade`](tools/renegade) |

> [!WARNING]
> This is an experimental bring-up, not a usable phone OS. It installs into `userdata` and **erases Android's user data**. Apple's security model is mostly switched off, so do not put anything personal on it.
>
> Before you try it on your own phone:
> - **Tested on one phone only**, with the Tianma screen and the Novatek touch chip. Other Poco F1 screens (EBBG) are not proven to work.
> - **Android's data cannot be brought back** once `userdata` is written, only from your own copy. Going back to Android means installing a ROM again.
> - Back up `persist`, `modemst1`, `modemst2`, `fsg` and `boot` first and keep the copies private: they hold your IMEI and calibration. Nothing here writes the first four. Restoring such a copy was not tried.
> - There is no installer yet. It takes a command line, about 30 GB of free space and some patience.

## The boot chain

```
Qualcomm ABL (stock, unlocked)
  └─ Enxerto            boot partition · logo + progress bar · Bergamota fastboot · charging screen
      └─ Heartwood      XNU + Apple Device Tree (@3x iPhone XR identity) + boot-args
          └─ HFS+ root  userdata · iOS 18.7.8, rewritten by Renegade
              └─ dyld → launchd → daemons → backboardd → SpringBoard
```

<p align="center">
  <img src="docs/assets/enxerto-dark-boot.png" width="200" alt="Dark boot screen, the 18 fills up while iOS starts">&nbsp;
  <img src="docs/assets/enxerto-dark-fastboot.png" width="200" alt="Bergamota fastboot, dark">&nbsp;
  <img src="docs/assets/enxerto-dark-charge.png" width="200" alt="Off-mode charging with temperature and fastboot cards, dark">&nbsp;
  <img src="docs/assets/enxerto-transition.gif" width="200" alt="Halftone transition between the screens">
</p>
<p align="center"><sub>This copy's dark screens, rendered by Enxerto's host test: boot (the 18 fills until iOS draws, then fades into the lock screen), fastboot, charging, and the halftone transition between them.</sub></p>

## Status

State of this copy, tested on **one** Poco F1, 1 January 2027:

> [!CAUTION]
> **Anything you store in this iOS can be lost, and anyone with the phone can read it.** The iOS volume of the test phone was damaged on 29 December 2026 and twice more after forced power-offs or crashes. Power-off now empties the storage's write cache, and the volume has a journal. That protects the file system, not the contents of files. There is no passcode and no encryption. Details: [docs/ENHANCED.md](docs/ENHANCED.md#known-problems).

| Area | State |
| --- | --- |
| iOS | 18.7.8 (22H352) to the home screen. 41 of 42 of Apple's apps tried open without crashing, but the main function of 17 is blocked (App Store, Messages, FaceTime, Weather, …). Safari, Notes, Freeform, Photos with editing, Maps, News, Passwords and screen recording work. Your own apps can be [installed](docs/ENHANCED.md#your-own-apps) |
| Boot screens | Dark theme, halftone transitions, fade into the lock screen; off-mode charging screen with battery and CPU temperature, an info page and what a PC is doing over the cable. A boot menu, and three looks in three colours that are remembered |
| CPU | All 8 cores, L3 and memory clocks raised, the big cores capped at 75 %. Threads that draw the interface use the fast cores first; what that costs in power was not measured. Instead of pointer authentication, the code is rewritten by Renegade |
| Display | 1080×2246, iOS renders at @3x. Brightness slider works, Auto-Brightness was tried with simulated light only; the panel and backlight are off at sleep. Turning the phone works, but the animation is torn |
| GPU | **Adreno 630 through [Crimson](https://github.com/ry-diffusion/Crimson)** (Metal on Mesa Turnip): system UI, Settings icons, wallpapers, Maps, Photos, Freeform, Notes. The home screen swipes at 57 to 60 frames a second. Hung four times so far, cause unknown |
| Wi-Fi | Works, joins again by itself after a disconnect, and stays off when switched off. The modem's firmware can still crash while it starts; it is started again then. If Wi-Fi is missing, restart |
| Bluetooth | Works with AirPods, including sound; their microphone was not tried |
| Touch / buttons | Work |
| Torch | iOS's Torch button lights the rear LEDs and they go off by themselves after 5 minutes. Brightness reacts slightly late, and levels 3 and 4 look alike. [Installed separately](docs/ENHANCED.md#torch), and again after every iOS restore |
| Vibration | The motor works, iOS does not use it yet |
| Video | H.264 on the CPU, multi-threaded, also for screen recording; the hardware decoder works in test images only |
| Motion, light, proximity, compass | Deliver data to iOS |
| USB | CDC-ECM Ethernet, **also recognised by Windows**: SSH at `root@192.168.7.2`, live kernel log on UDP 5140 |
| Battery / heat | Real fuel gauge and charger state. **About 13 % per hour with the screen off** (measured once), cause unknown. Gets hot; iOS now gets the real battery temperature, and the kernel charges less from 42 °C and dims the screen from 48 °C. When hot, charging stops at about 80 %. The shutdown on an empty battery was not tried |
| **Not working** | Camera, phone calls, SMS, mobile data, hotspot, the phone's own speakers and microphone, headphone jack, GPS, passcode, App Store, push, iMessage, FaceTime, AirDrop, Files |

## Getting started

> [!NOTE]
> **On Windows** this copy was installed and used without a Mac: WSL (Ubuntu) for the root image and Enxerto, `fastboot` for flashing, [usbipd-win](https://github.com/dorssel/usbipd-win) to pass the phone's USB network to WSL for SSH, and GitHub's macOS runners for what needs Xcode. The Bergamota app is macOS only. Build the root image with [`tools/renegade-rs`](tools/renegade-rs) (`renegade-rs root-ipsw IPSW OUT.simg --tools berga-tools.zip --ssh-key KEY.pub`): unlike `renegade root` (3, 3b) it needs no root rights and no HFS+ kernel module, which WSL lacks. It does not install Crimson, so that is added afterwards.

You need a Mac or the Windows setup above, a Poco F1 with an **unlocked bootloader**, and a backup of its partitions (see [`NOTES.md`](NOTES.md)).

```sh
brew install --cask android-platform-tools
brew install aarch64-elf-gcc dtc blacktop/tap/ipsw
```

**0. The stock device tree.** Enxerto boots with your phone's own Qualcomm device tree (DTB). On the Poco F1 the ROM's `boot.img` is header v1. Its 21 DTBs are not in a separate section: they are appended to the gzipped kernel (`Image.gz-dtb`), so generic unpackers only give you `kernel`. `tools/extract-dtb.py` gunzips the kernel, splits off the DTBs and picks the one ABL would use:

```sh
# with the phone in OrangeFox/TWRP (adb root), save the stock boot image and the running device tree
adb pull /dev/block/by-name/boot backup/boot.img
adb pull /sys/firmware/fdt dtb/beryllium/live.dtb
python3 tools/extract-dtb.py backup/boot.img dtb/beryllium --live dtb/beryllium/live.dtb
# -> dtb/beryllium/rom-0..20.dtb and dtb/beryllium/dtb = "Beryllium MP v2.1" (msm-id 0x141 0x20001, board-id 0x45 0)
```

Without `--live`, it lists every blob (model, `qcom,msm-id`, `qcom,board-id`) and you choose with `--pick N`. `dtb/` and `backup/` are git-ignored, because they hold your phone's serial and calibration data. Enxerto's `build.sh` reads `dtb/beryllium/dtb`, or takes the path from `DTB=`.

**1. Heartwood (the kernel).** The `enhanced` branch builds xnu-11215 (`xnu/patches-11215/`) on GitHub's macOS runners. Fork this repository, enable Actions in your fork, and start the build there. The original project's builds do not have this copy's patches (1158 to 1196):

```sh
gh workflow run xnu.yml -R YOUR_NAME/Bergamota-Enhanced -r enhanced
gh run list -R YOUR_NAME/Bergamota-Enhanced -b enhanced -L 1                       # wait for it, ~20 min
gh run download <RUN_ID> -R YOUR_NAME/Bergamota-Enhanced -n xnu-kernel -D xnu/out-develop
```

For a local single-file compile check before spending a CI run, see `tools/xnu-cc.py` and `docs/XNU11215_MIGRATION.md`.

**2. The Apple Device Tree.** Our ADT carries the iPhone identity (`/product`, copied from the real iPhone X device tree) and the Poco F1 hardware:

```sh
python3 tools/remotezip.py IPSW_URL DeviceTree.d22ap.im4p research/ipsw-x/dt      # any iPhone X (iPhone10,3) IPSW
ipsw img4 im4p extract research/ipsw-x/dt/Firmware/all_flash/DeviceTree.d22ap.im4p -o research/ipsw-x/d22ap.adt
python3 tools/mkadt.py enxerto/out/beryllium-hi-3x.adt --board beryllium --highmem --display-scale 3
```

**2b. GPU firmware (needed for GPU rendering).** It goes into the ADT, so nothing is written to the iOS root. It is Qualcomm's, so keep it out of git:

```sh
# a630_gmu.bin + a630_sqe.fw from linux-firmware (qcom/), the zap from sdm845-mainline/firmware-xiaomi-beryllium
python3 tools/zap-split.py a630_zap.mbn research/gpu-fw/zap
python3 tools/adt-gpufw.py enxerto/out/beryllium-hi-3x.adt enxerto/out/beryllium-hi-3x-gpu.adt \
    --fw research/gpu-fw/dl --zap research/gpu-fw/zap
```

**3. Renegade (the iOS root).** Download the iOS 18.7.8 root and build the image. No sudo is needed, but you need about 20 GB free. Renegade bakes everything in: app registration on first boot, the PosterBoard fix, the Bluetooth setup, Procursus + Sileo + TrollStore, the default wallpaper, and the `bglrender` launcher (see `tools/renegade/README.md`):

```sh
tools/renegade/renegade fetch-tools   # berga-tools.zip: the prebuilt on-device tools Renegade installs (below)
tools/renegade/renegade fetch         # root dmg + SystemOS/AppOS cryptexes, decrypted
tools/renegade/renegade root          # -> research/ios18/ios18-root-full.simg
tools/renegade/renegade update research/ios18/ios18-root-full.simg   # later: re-apply the tweaks in place
```

**3b. Renegade on Linux (Debian/Ubuntu).** The root image can be built and updated on Linux without compiling anything: `renegade fetch-tools` downloads the same prebuilt on-device tools as on a Mac. If you skip it, the tools that need Xcode (`bergamotauicache`, `bergamotafp`, the wallpaper tools, `bergamotametrics`, `bergamotaprefs`, the `bglrender` payload) are skipped automatically, with a summary at the end, unless prebuilt copies are in `research/bergamotanet/` or `research/bergamota-gl/`. Everything that is plist or data still happens: launchd edits, preferences (battery %), event timing, Bluetooth environment, the jailbreak userland (Procursus, Sileo, TrollStore) and the dropbear job if its prebuilt binaries exist. It needs **root** (loop device and `mount -t hfsplus`) and the `hfsplus` kernel module:

```sh
sudo apt install python3 curl hfsprogs util-linux zstd dropbear-bin cmake g++ git libfuse3-dev libbz2-dev zlib1g-dev libattr1-dev fuse3
# ipsw: the .deb from https://github.com/blacktop/ipsw/releases ; apfs-fuse (not in the archives): build https://github.com/sgan81/apfs-fuse
tools/renegade/renegade fetch                    # ipsw: root dmg + cryptexes, decrypted
sudo -E tools/renegade/renegade root             # -> research/ios18/ios18-root-full.simg (the ldid signer is downloaded and SHA-256 checked)
sudo -E tools/renegade/renegade update research/ios18/ios18-root-full.simg
RENEGADE_DRY_RUN=1 tools/renegade/renegade root  # prints the mkfs/losetup/mount/apfs-fuse/ldid commands, runs nothing
```

Details, the macOS/Linux matrix and what is not verified yet: `tools/renegade/README.md`, "Platforms".

**3c. berga-tools.zip (the prebuilt on-device binaries).** The small programs Renegade puts into the root (`bergamotauicache`, `bergamotafp.dylib`, `bergamotametrics`, the wallpaper tools, `BergamotaRun.app`, `bergamotareboot`, ...) and the `bglrender` payload (the EAGL shim, Mesa's `libOSMesa`, our `libdrm` stand-in) are compiled for the phone, so most people should not build them. They are published as `berga-tools.zip` on the [releases page](https://github.com/ry-diffusion/Bergamota/releases) (tags `berga-tools-vN`). `renegade fetch-tools` downloads the newest one, checks it and unpacks it into a cache; it needs only Python 3, on macOS and on Linux, no `gh`:

```sh
tools/renegade/renegade fetch-tools                       # newest berga-tools-vN -> ~/.cache/bergamota/berga-tools
tools/renegade/renegade fetch-tools --tag berga-tools-v1  # a specific one
tools/renegade/renegade fetch-tools --zip ~/Downloads/berga-tools.zip   # a zip you downloaded yourself (offline)
tools/renegade/renegade fetch-tools --status              # what is installed and where Renegade will look
```

`renegade root` and `renegade update` use a binary you built yourself (`research/bergamotanet/`, `research/bergamota-gl/`, `$RENEGADE_BERGAMOTANET`, `$RENEGADE_BGL`) first, and the cache only when it is missing. The zip is checked against its SHA-256 (the release's, when it publishes one) and every file in it against the `berga-tools.json` manifest (SHA-256, size, architecture, commit it was built from). A feature whose binary is in neither place is skipped with a message, as before. The zip holds only our own code and the Mesa build, never anything of Apple's or Qualcomm's (`LICENSES/NOTICE.txt` in the zip). The cache is `$RENEGADE_TOOLS_CACHE` if set; `$RENEGADE_BERGA_TOOLS` points at an already unpacked directory.

**Building the tools yourself.** Only needed if you changed the sources in `tools/bergamotanet/` or `gpu/eagl/`, or you do not want to run our binaries. It needs a Mac with **Xcode** (the full app, not only the command line tools: the build uses the iPhone SDK through `xcrun -sdk iphoneos`, plus `codesign`) and Python 3. There is no Linux build and no Docker/VM route.

```sh
xcode-select -p && xcrun -sdk iphoneos --show-sdk-version         # both must work
tools/bergamotanet/build.sh                      # -> research/bergamotanet/ (iOS 16 arm64) and research/bergamotanet/ios18/ (arm64e, then `renegade strip --sign`)
TOOLS="hcitest bergamotareboot" IOS18=0 tools/bergamotanet/build.sh       # a subset; IOS18=0 skips the iOS 18 builds
```

The GL payload (`bglrender`) is built from the `gpu-eagl` branch, not from `develop`: Mesa 25.0.7 is cross-built for iOS (about 1.6 GB of scratch space, `brew install meson bison`), then the shim and the launcher are compiled and signed. `docs/GPU_EAGL.md` on that branch has the details:

```sh
git worktree add ../ios-beryllium-gpu-eagl gpu-eagl && cd ../ios-beryllium-gpu-eagl
export GPU_EAGL_WORK=$HOME/gpu-eagl-work                   # scratch directory
gpu/eagl/mesa/build-mesa.sh                                # Mesa for arm64e (long)
gpu/eagl/make-payload.sh                                   # -> research/bergamota-gl/ (bgl-launch, OpenGLES.framework, libOSMesa, libdrm)
export RENEGADE_BGL=$PWD/research/bergamota-gl             # or copy it into research/bergamota-gl/ of your checkout
```

To make your own `berga-tools.zip` (to share it, or to test what a release would contain):

```sh
tools/berga-tools/package.sh                               # builds tools/bergamotanet, then packages -> research/berga-tools-out/berga-tools.zip (+ .sha256)
BUILD=0 tools/berga-tools/package.sh                       # package the binaries that are already built
tools/renegade/renegade fetch-tools --zip research/berga-tools-out/berga-tools.zip
```

`package.sh` takes only an allowlist of files, refuses anything that looks like firmware, an image or a dump, refuses binaries that link anything but system libraries by path, and reads the finished zip back against its manifest. Publishing is `gh release create berga-tools-vN research/berga-tools-out/berga-tools.zip research/berga-tools-out/berga-tools.zip.sha256 --prerelease` (`BERGA_TOOLS_VERSION=N` when packaging). From berga-tools-v2 the zip also carries the dropbear/dash/toybox SSH binaries of `research/ssh-build/out/` (third-party, built by `tools/ssh/build.sh`, license texts in `LICENSES/`): dash is the image's `/bin/sh`, which the first-boot job (app registration, jailbreak post-install) needs, so a Linux build without them fails `verify`.

**3d. Less background load (optional).** `tools/renegade/launchd_quiet.py` turns off the two services that kept the phone hot, and can start SpringBoard on the GPU. How to use and undo it: [docs/ENHANCED.md](docs/ENHANCED.md#build).

**3e. Crimson (GPU rendering).** It is a separate project with its own build: [ry-diffusion/Crimson](https://github.com/ry-diffusion/Crimson); this copy was tested with commit `2d7455b9`. Without it iOS draws on the CPU.

**4. Enxerto (the boot image).** Pack the kernel, the ADT and the boot-args into an Enxerto boot image. It also takes the Apple logo for the boot screen from your root image, so it is never committed:

```sh
# plain iOS
DTB=dtb/beryllium/dtb tools/renegade/mkboot-full.sh xnu/out-develop/kernel.development.bergamota \
    enxerto/out/beryllium-hi-3x.adt enxerto/out/enxerto-boot-develop.img
# with the GPU firmware; the default boot-args already keep the GPU up (bergamotagpu=8)
DTB=dtb/beryllium/dtb tools/renegade/mkboot-full.sh xnu/out-develop/kernel.development.bergamota \
    enxerto/out/beryllium-hi-3x-gpu.adt enxerto/out/enxerto-boot-develop-gpu.img
```

**5. Flash and boot with Bergamota.** Open `apps/Bergamota/Bergamota.xcodeproj` and run it. Bergamota fastboot (`enxerto/out/bergamota-fastboot.img`, built by `enxerto/build.sh`) can flash `userdata`, `boot` and `logo` itself. It flashes `userdata` as a **delta**: it hashes what is on the phone and sends only the changed blocks:

```sh
fastboot boot enxerto/out/bergamota-fastboot.img                                  # from ABL fastboot (Power + Volume Down)
python3 tools/bergamota-flash.py flash userdata research/ios18/ios18-root-full.simg   # delta, verified
python3 tools/bergamota-flash.py flash boot enxerto/out/enxerto-boot-develop-gpu.img  # optional: make it the cold-boot image
apps/Bergamota/scripts/bergamota enqueue enxerto/out/enxerto-boot-develop-gpu.img     # or just RAM-boot it from the queue
```

The first boot takes a few minutes while the first-boot job registers the apps. Then `ssh root@192.168.7.2`. On iOS with an xnu-11215 kernel, `bergamotareboot fastboot` and `bergamotareboot bergamota` get you back to fastboot without the buttons.

From this copy's charging screen (phone off, cable in) a PC can do the same:

```sh
fastboot devices                                   # the charging screen shows up as bergamota0002
fastboot -s bergamota0002 reboot bootloader        # the phone's own fastboot
fastboot -s bergamota0002 reboot                   # start iOS
```

Without the Bergamota app, the root image can be flashed from the phone's own fastboot. **This erases Android's user data:**

```sh
fastboot -S 512M flash userdata research/ios18/ios18-root-full.simg
fastboot boot enxerto/out/enxerto-boot-develop-gpu.img           # try it from RAM first
fastboot flash boot enxerto/out/enxerto-boot-develop-gpu.img     # only when it works
```

## Troubleshooting

**"I unpacked the boot image but there is no DTB."** The Poco F1 boot.img appends the DTBs to the gzipped kernel, so unpackers don't show them. Pull the latest version and, with the phone in OrangeFox:

```sh
adb pull /dev/block/by-name/boot backup/boot.img
adb pull /sys/firmware/fdt dtb/beryllium/live.dtb
python3 tools/extract-dtb.py backup/boot.img dtb/beryllium --live dtb/beryllium/live.dtb
```

That writes `dtb/beryllium/dtb`, which Enxerto's `build.sh` uses.

**Bergamota shows "REMOTE HOST IDENTIFICATION HAS CHANGED".** Every new iOS root generates a new SSH host key for `192.168.7.2`, so the old entry in `~/.ssh/known_hosts` no longer matches. Remove it with `ssh-keygen -R 192.168.7.2`. If you switch between roots often, keep a separate file instead (`-o UserKnownHostsFile=~/.ssh/known_hosts_ios18`).

## Renegade, briefly

On iOS 18 every system binary is **arm64e**, but the Snapdragon 845 (ARMv8.2) has no pointer authentication. Renegade rewrites the code 4 bytes for 4 bytes, so no offset, branch, unwind table or fixup chain moves:

```
RETAA / RETAB           →  RET
BRAA / BLRAA …          →  BR / BLR
LDRAA / LDRAB           →  LDR
PACIA / AUTIA / XPACI…  →  NOP
PACGA Xd, Xn, Xm        →  EOR Xd, Xn, Xm, ROR #13
```

It does this for every Mach-O in the root and for all of the dyld shared cache. It then re-signs each binary ad hoc (keeping its identifiers and entitlements), recomputes corecrypto's FIPS HMAC and sets the HFS+ owners without root. Heartwood's side of the deal (`bergamotaarm64e=1`) lets arm64e binaries load and emulates FJCVTZS. See [`tools/renegade/README.md`](tools/renegade/README.md) and [`docs/IOS18_PORT.md`](docs/IOS18_PORT.md).

## Repository layout

| Path | What |
| --- | --- |
| `apps/Bergamota/` | Bergamota, the SwiftUI control plane, plus its CLI (`scripts/bergamota`) |
| `enxerto/` | Enxerto, the bare-metal bootloader (C + asm): loader, inflate, UFS, USB/DWC3, fastboot, PMIC, boot UI |
| `xnu/patches-11215/` | Heartwood, the XNU patch series (xnu-11215), applied in order by `.github/workflows/xnu.yml`; `xnu/patches/` is the older xnu-8796 series |
| `tools/renegade/` | Renegade: `pacstrip*`, `fips_rehmac`, root build, HFS+ and sparse-image tools, `dsctools` (shared-cache symbolication) |
| `tools/renegade/launchd_quiet.py` | Turns off heavy background services and starts SpringBoard on Crimson |
| `tools/adt-gpufw.py`, `zap-split.py` | GPU firmware into the ADT (`/bergamota-gpu`); split a squashed `.mbn` into `.mdt` + `.bNN` |
| `tools/bergamota-flash.py` | Delta/full flashing of userdata, boot and logo through Bergamota fastboot |
| `tools/extract-dtb.py` | Extracts the stock DTBs from a boot.img (also the Poco F1's appended Image.gz-dtb) and picks yours |
| `tools/mkadt.py`, `mkpayload.py` | Apple Device Tree generator; kernel + ADT + boot-args payload packer |
| `tools/bergamotanet/` | Small on-device tools (`bergamotaps`, `bergamotaprefs`, `bergamotauicache`, …) |
| `tools/identity/` | The Bergamota identity (Newton halftone, lime ground, Archivo + JetBrains Mono): `mkidentity.py` generates Enxerto's `art.h` and the kernel console's portrait, `mkicon.sh` the app icon |
| `tools/mksplash.py` | The ABL screens of the `logo` partition, from Enxerto's own renders |
| `docs/` | Design notes: iOS 18 port, Bergamota fastboot and charging, GPU research, … |
| `NOTES.md` | The engineering log: every boot, crash and decision |

Not in git: partition backups, device trees, Apple firmware and root images, or anything with serial numbers or calibration data.

## Credits

This is an unofficial copy of [ry-diffusion/Bergamota](https://github.com/ry-diffusion/Bergamota), by Moizes Sousa and the Bergamota contributors; nearly everything here is their work. GPU rendering comes from their [Crimson](https://github.com/ry-diffusion/Crimson).

This started as a fork of [ios-sweet](https://github.com/dipa-studio/ios-sweet) (iOS 16 on the Redmi Note 10 Pro). The iOS 16 days of this port are in [`docs/IOS16_README.md`](docs/IOS16_README.md). It is built on Apple's open-source releases (xnu, IOHIDFamily, libpthread, hfs), [BearSSL](https://bearssl.org), [blacktop/darwin-xnu-build](https://github.com/blacktop/darwin-xnu-build) and [ipsw](https://github.com/blacktop/ipsw), the Linux kernel's SDM845 drivers for the hardware details, and [OrangeFox Recovery](https://orangefox.download). The 24 MHz timebase (kernel patch 1174) and the audio plug-in are from [HakiOS](https://github.com/oosexgang/hakios-xnu-kernel) (APSL 2.0); the plug-in is built from its repository. The sensor plumbing (`/dev/bergamota-sensors`, the backboardd bridge, `docs/SENSORS.md`) is ported from the Galaxy S20 port **Jesvi iOS** / **HakiOS** (kernel part APSL 2.0, userland MIT), which in turn builds on Scion's S9 sensor work. iOS itself is Apple's and is not distributed here.

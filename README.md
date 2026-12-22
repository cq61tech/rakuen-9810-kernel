# Rakuen9810Kernel

Linux `4.9.337` custom kernel for Samsung Exynos 9810 devices, supporting both **One UI** (One UI 7 / 8) and **AOSP-based ROMs** (Android 13 to 17). Packaged as **1 interactive AROMA-Next (ANI) ZIP per device**, bundling all ROM bases and root variants in a single flashable file.

## Supported Devices

| Device | Codename | Bootloader Prefix | AOSP Defconfig | One UI Base Defconfig |
| :--- | :--- | :--- | :--- | :--- |
| Galaxy S9 | `starlte` | `G960*` | `exynos9810-starlte_defconfig` | `starlte_defconfig` |
| Galaxy S9+ | `star2lte` | `G965*` | `exynos9810-star2lte_defconfig` | `star2lte_defconfig` |
| Galaxy Note 9 | `crownlte` | `N960*` | `exynos9810-crownlte_defconfig` | `crownlte_defconfig` |

> **ROM Compatibility:** One UI 7 (Android 15), One UI 8 (Android 16), and AOSP / LineageOS / Pixel-based ROMs (Android 13 to 17).

## Interactive Installer & Bundled Builds

Every release ships **3 device-specific ANI ZIPs**:

```text
Rakuen9810-ANI-<device>-<tag>.zip
```

* `Rakuen9810-ANI-starlte-<tag>.zip` (Galaxy S9)
* `Rakuen9810-ANI-star2lte-<tag>.zip` (Galaxy S9+)
* `Rakuen9810-ANI-crownlte-<tag>.zip` (Galaxy Note 9)

Each ZIP contains **12 kernel builds** (`4 ROM targets x 3 variants`). Before the menu opens, `detect.sh` reads your installed `build.prop` and pre-selects your ROM base and version automatically. Touch GUI is used in recovery with automatic volume key fallback.

### ROM Targets

| ROM Base | Supported Versions | Notes |
| :--- | :--- | :--- |
| **One UI based** | One UI 7 (Android 15), One UI 8 (Android 16) | Based on `duhansysl/exynos9810-kernel` (Apollo), compiled with Google Clang 18 (`LLVM=1`, ThinLTO). Flashing stays minimal without `powerhint.json` or handshake scripts. |
| **AOSP / Pixel** | Android 13, 14 | Lite kernel config. Disables `CONFIG_RAKUEN_MODERN_BPF_SPOOF` so userspace sees real `4.9.337`, and strips `DEBUG_INFO_BTF`, `DEBUG_INFO`, `DEBUG_INFO_DWARF4`, `DEBUG_ATOMIC_SLEEP`, and `DEBUG_LIST`. |
| **AOSP / Pixel** | Android 15, 16, 17 | Enables `CONFIG_RAKUEN_MODERN_BPF_SPOOF` (reports `5.15.178` to `bpfloader`, `netbpfload`, `uprobestatsbpfl`, and `netd`) and keeps BTF/DWARF4 debug info required by newer BPF loaders. |

### Variants

| Variant | Description |
| :--- | :--- |
| **Vanilla** | Pure kernel with no KernelSU or SuSFS. Best for non-root setups or separate root (Magisk, APatch, etc.). |
| **BakaSU** | Built-in ReSukiSU / BakaSU kernel-space root, without SuSFS. |
| **SuSFS** | BakaSU + SuSFS `v2.3.0` inline hooks enabled (uname spoofing ready). |

## Features

- Linux `4.9.337` base for Exynos 9810 with SELinux **Enforcing** by default (optional Permissive flag in One UI CI)
- **AROMA-Next (ANI)** interactive installer (AMOLED theme, JetBrainsMono/Roboto fonts, touch + volume key navigation)
- Automatic ROM base and Android / One UI version detection via `build.prop`
- Strict device/bootloader safety check before touching `BOOT` (prevents cross-device flashing)
- Built-in WireGuard (`wireguard-linux-compat` v1.0.20220627) on AOSP branches
- Boeffla Wakelock Blocker v1.1.0 (disabled by default) on AOSP branches
- Networking extras: BBR, Westwood, FQ qdisc, and `xt_HL` target enabled
- ZRAM memory tuning: adjusted default `page_cluster` and `vfs_cache_pressure`
- AOSP installer extras: patches `EXPENSIVE_RENDERING` in `/vendor/etc/powerhint.json` and installs `99-rakuen-handshake.sh` on BakaSU / SuSFS variants (not executed on One UI selections)
- SuSFS `v2.3.0` variant includes `sus_path`, `sus_mount`, `sus_kstat`, `spoof_uname`, `spoof_cmdline_or_bootconfig`, `open_redirect`, `sus_map`, and KSU/SuSFS symbol hiding

## Rakuen Kernel Manager (RKM)

Companion app: **[Rakuen Kernel Manager](https://github.com/cq61tech/Rakuen-Kernel-Manager)** (`io.github.cq61tech.rkm`, paired with `v0.1.4` for Rakuen9810Kernel `v1.2.4`).

- **Vanilla:** Ships without built-in root, so RKM tuning requires separate root (Magisk, APatch, etc.).
- **BakaSU:** Install RKM after booting and grant root access.
- **SuSFS:** If uname spoofing triggers the unsupported kernel screen, tap **"I'm using SuSFS, continue"** once inside RKM. The choice is saved persistently and can be toggled in Settings.
- **One UI:** RKM detects One UI ROMs automatically and hides Keys Studio and haptic controls where unsupported.

## Installation

1. Download the ANI ZIP matching your device (`starlte`, `star2lte`, or `crownlte`) from the **Releases** tab.
2. Reboot into TWRP or OrangeFox.
3. **Back up your current `BOOT` partition** before flashing.
4. Flash the ZIP, confirm or adjust the auto-detected ROM base and version, pick your variant (`Vanilla`, `BakaSU`, or `SuSFS`), and tap **Flash Kernel**.
5. Reboot. No data or cache wipe is required.

### Notes

- **Switching from Magisk:** If you are moving to `BakaSU` or `SuSFS`, uninstall Magisk first (or restore your ROM's stock `boot.img`) to avoid root/ramdisk conflicts.
- **SuSFS Userspace Module:** For hiding rules on the `SuSFS` variant, use a userspace module/CLI built for SuSFS `v2.3.0`.
- **Auto-Detection Issues:** If `detect.sh` guesses wrong on your ROM, you can select the correct base/version manually right inside the installer menu. Please open an issue with your ROM name and Android/One UI version so detection can be improved.

## Repository Structure

| Branch | Purpose |
| :--- | :--- |
| `main` | GitHub Actions workflows, `installer/` ANI assets (`build_ani_ci.py`, `ani-ak3.zip`, banner, logo), and documentation |
| `rakuen-a17` | AOSP kernel source (`Vanilla`) |
| `rakuen-a17-bakasu` | AOSP + BakaSU integration (`BakaSU`) |
| `rakuen-a17-susfs` | AOSP + BakaSU + SuSFS `v2.3.0` inline hooks (`SuSFS`) |
| `rakuen-oneui7` | One UI 7 kernel source (`Vanilla`) |
| `rakuen-oneui7-bakasu` | One UI 7 + BakaSU (`BakaSU`) |
| `rakuen-oneui7-susfs` | One UI 7 + BakaSU + SuSFS (`SuSFS`) |
| `rakuen-oneui8` | One UI 8 kernel source (`Vanilla`) |
| `rakuen-oneui8-bakasu` | One UI 8 + BakaSU (`BakaSU`) |
| `rakuen-oneui8-susfs` | One UI 8 + BakaSU + SuSFS (`SuSFS`) |

## Building

### Option 1: GitHub Actions (Recommended)

You do not need a Linux PC to build your own ZIPs.

1. Fork this repository (`cq61tech/rakuen-9810-kernel`).
2. Open the **Actions** tab on your fork and enable workflows if prompted.
3. Select **5. Build & Release ANI 3-ZIP** -> **Run workflow**.
4. Configure the inputs:

| Input | Options | Notes |
| :--- | :--- | :--- |
| `release_tag` | Optional (e.g. `v1.2.4`) | Leave empty for Artifacts only; set a tag to publish a GitHub Release with SHA256 hashes |
| `devices` | `All`, `star2lte`, `starlte`, `crownlte` | `All` produces all 3 device ANI ZIPs |
| `variant` | `All`, `Vanilla`, `BakaSU`, `SuSFS` | `All` bundles all three variants |
| `include_aosp` | `true` / `false` | Bundles Android 13-14 and Android 15-17 AOSP builds |
| `include_oneui7` | `true` / `false` | Bundles One UI 7 (Android 15) |
| `include_oneui8` | `true` / `false` | Bundles One UI 8 (Android 16) |
| `selinux` | `Enforcing`, `Permissive` | SELinux mode for One UI builds |
| `compiler` | `clang18`, `clang20` | LLVM Clang toolchain for One UI builds |
| `rkm_version` | Optional (default `v0.1.4`) | RKM version displayed in installer notices |
| `no_welcome_icon` | `true` / `false` | Hides the welcome screen icon |

Running everything with defaults triggers **36 parallel compile jobs** (18 AOSP + 18 One UI; GitHub Free queues beyond 20 concurrent runners automatically) and packages all 3 device ANI ZIPs.

Standalone single-target workflows are also available in `.github/workflows/`:
- **2. Build Rakuen9810Kernel:** Builds standalone unified AnyKernel3 ZIPs for AOSP only.
- **4. Build Rakuen9810 One UI:** Builds standalone per-device AnyKernel3 ZIPs for One UI only.

### Option 2: Local Build (Linux)

#### 1. Install dependencies (Ubuntu / Debian)

```bash
sudo apt-get update
sudo apt-get install -y bc bison build-essential ccache curl flex git \
  libssl-dev libelf-dev libncurses-dev python3 cpio lz4 zstd dwarves zip unzip
```

#### 2. AOSP Kernel Build (Android 13-17)

Built with AOSP Clang `r365631c` and GCC 4.9 (`aarch64` + `arm`).

```bash
mkdir -p toolchain/clang
curl -fSL "[https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/android11-release/clang-r365631c.tar.gz](https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/android11-release/clang-r365631c.tar.gz)" -o clang.tar.gz
tar -xzf clang.tar.gz -C toolchain/clang && rm -f clang.tar.gz

git clone --depth=1 [https://android.googlesource.com/platform/prebuilts/gcc/linux-x86/aarch64/aarch64-linux-android-4.9](https://android.googlesource.com/platform/prebuilts/gcc/linux-x86/aarch64/aarch64-linux-android-4.9) -b android11-release toolchain/gcc64
git clone --depth=1 [https://android.googlesource.com/platform/prebuilts/gcc/linux-x86/arm/arm-linux-androideabi-4.9](https://android.googlesource.com/platform/prebuilts/gcc/linux-x86/arm/arm-linux-androideabi-4.9) -b android11-release toolchain/gcc32

# Replace branch (rakuen-a17 / rakuen-a17-bakasu / rakuen-a17-susfs) and device as needed
git clone --depth=1 --recursive -b rakuen-a17-susfs [https://github.com/cq61tech/rakuen-9810-kernel.git](https://github.com/cq61tech/rakuen-9810-kernel.git) kernel-aosp
cd kernel-aosp

export PATH="$PWD/../toolchain/clang/bin:$PWD/../toolchain/gcc64/bin:$PWD/../toolchain/gcc32/bin:$PATH"
export ARCH=arm64 SUBARCH=arm64
export CROSS_COMPILE=aarch64-linux-android-
export CROSS_COMPILE_ARM32=arm-linux-androideabi-
export CLANG_TRIPLE=aarch64-linux-gnu-
export CC=clang

make O=out ARCH=arm64 CC=clang exynos9810-star2lte_defconfig

# Optional: for Android 13-14 Lite config, run this block before compiling
./scripts/config --file out/.config --disable CONFIG_RAKUEN_MODERN_BPF_SPOOF
./scripts/config --file out/.config --disable CONFIG_DEBUG_INFO_BTF
./scripts/config --file out/.config --disable CONFIG_DEBUG_INFO
./scripts/config --file out/.config --disable CONFIG_DEBUG_INFO_DWARF4
./scripts/config --file out/.config --disable CONFIG_DEBUG_ATOMIC_SLEEP
./scripts/config --file out/.config --disable CONFIG_DEBUG_LIST
make O=out ARCH=arm64 CC=clang olddefconfig

make -j"$(nproc --all)" O=out ARCH=arm64 CC=clang \
  KCFLAGS="-Wno-error -Wno-missing-braces" \
  Image.samsung
```

Outputs: `out/arch/arm64/boot/Image` and `out/arch/arm64/boot/dt.img`.

#### 3. One UI Kernel Build (One UI 7 / 8)

Built with Google Clang 18 (`clang-r522817`, ThinLTO / `LLVM=1`). Replace `rakuen-oneui8` with your target One UI branch and `star2lte` with `starlte` or `crownlte` as needed.

```bash
mkdir -p toolchain-oui/clang
curl -fSL "[https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/llvm-r522817/clang-r522817.tar.gz](https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/llvm-r522817/clang-r522817.tar.gz)" -o clang18.tar.gz
tar -xzf clang18.tar.gz -C toolchain-oui/clang && rm -f clang18.tar.gz

git clone --depth=1 --recursive -b rakuen-oneui8 [https://github.com/cq61tech/rakuen-9810-kernel.git](https://github.com/cq61tech/rakuen-9810-kernel.git) kernel-oneui
cd kernel-oneui

TC_DIR="$PWD/../toolchain-oui/clang"
export PATH="$TC_DIR/bin:$TC_DIR/lib:$PATH"
export CC="$TC_DIR/bin/clang" REAL_CC="$TC_DIR/bin/clang" LD="$TC_DIR/bin/ld.lld"
export AR="$TC_DIR/bin/llvm-ar" NM="$TC_DIR/bin/llvm-nm" OBJCOPY="$TC_DIR/bin/llvm-objcopy"
export OBJDUMP="$TC_DIR/bin/llvm-objdump" READELF="$TC_DIR/bin/llvm-readelf" STRIP="$TC_DIR/bin/llvm-strip"
export LLVM=1 KALLSYMS_EXTRA_PASS=1 ARCH=arm64 SUBARCH=arm64
export ANDROID_MAJOR_VERSION=q PLATFORM_VERSION=13.0.0
export CONFIG_THINLTO=y CONFIG_UNIFIEDLTO=y CONFIG_LLVM_MLGO_REGISTER=y
export CONFIG_LLVM_POLLY=y CONFIG_LLVM_DFA_JUMP_THREAD=y

export CONFIG_MACH_EXYNOS9810_STAR2LTE_EUR_OPEN=y
cat arch/arm64/configs/exynos9810_defconfig \
    arch/arm64/configs/star2lte_defconfig \
    arch/arm64/configs/eur_defconfig \
    arch/arm64/configs/apollo_defconfig > arch/arm64/configs/tmp_defconfig

make ARCH=arm64 CC=clang tmp_defconfig
make ARCH=arm64 CC=clang -j"$(nproc --all)"
```

Outputs: `arch/arm64/boot/Image` and `arch/arm64/boot/dtb.img`. For `BakaSU` and `SuSFS` Kconfig flags and 4.9 SuSFS compatibility patches, check `.github/workflows/5-build-ani-release.yml`.

## Forking & Contributing

- **Branch workflow:** Apply general AOSP patches on `rakuen-a17` first, then cherry-pick or rebase them onto `rakuen-a17-bakasu` and `rakuen-a17-susfs`. Do the same across the `rakuen-oneui7*` and `rakuen-oneui8*` branch families.
- **SuSFS hooks:** On `rakuen-a17-susfs`, keep `CONFIG_KSU_MANUAL_HOOK` disabled. BakaSU compiles `ksu_su_compat_enabled` as a `static_key_true` on 4.9 (`KSU_COMPAT_USE_STATIC_KEY`), so any hook edits in `fs/exec.c`, `fs/open.c`, or `fs/stat.c` must use `static_branch_likely`.
- **Bug reports:** Open an Issue with your device codename, ROM name + Android/One UI version, selected variant, and logs (`dmesg` or `/sys/fs/pstore/console-ramoops*` in case of a kernel panic).
- **Pull requests:** Keep commits focused and test-compile at least one target before opening a PR.

## Credits

- Samsung & Exynos 9810 / LineageOS kernel maintainers
- `duhansysl/exynos9810-kernel` (Apollo) for the One UI kernel baseline
- [osm0sis](https://github.com/osm0sis/AnyKernel3) for AnyKernel3
- AROMA-Next (ANI) interactive installer
- ReSukiSU / BakaSU developers
- simonpunk & wxx9248 for SuSFS and the Linux 4.9 port
- WireGuard team & Lord Boeffla (Boeffla Wakelock Blocker)

## License & Disclaimer

The Linux kernel source is licensed under **GPLv2**. Flashing custom kernels always carries some risk, so keep a backup of your stock `boot.img` handy.

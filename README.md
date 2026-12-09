# Rakuen9810Kernel

Linux `4.9.337` custom kernel for Samsung Exynos 9810 devices running AOSP-based ROMs (Android 13 to 17). Packaged as unified AnyKernel3 ZIPs covering Galaxy S9, S9+, and Note 9 in a single flashable file.

## Supported Devices

| Device | Codename | Bootloader Prefix | Defconfig |
| :--- | :--- | :--- | :--- |
| Galaxy S9 | `starlte` | `G960*` | `exynos9810-starlte_defconfig` |
| Galaxy S9+ | `star2lte` | `G965*` | `exynos9810-star2lte_defconfig` |
| Galaxy Note 9 | `crownlte` | `N960*` | `exynos9810-crownlte_defconfig` |

> **ROM Compatibility:** AOSP, LineageOS, and Pixel-based ROMs only. Stock Samsung / One UI ROMs are not supported.

## Editions & Variants

Every release produces **6 unified ZIPs** (`2 editions x 3 variants`). Pick the edition based on your Android version and the variant based on your root setup.

### Editions

| Edition | Target Android | Key Differences |
| :--- | :--- | :--- |
| **Modern** | Android 15 / 16 / 17 | Enables `CONFIG_RAKUEN_MODERN_BPF_SPOOF` (reports `5.15.178` to `bpfloader`, `netbpfload`, `uprobestatsbpfl`, and `netd`) and keeps BTF/DWARF4 debug info needed by newer BPF loaders. |
| **Legacy** | Android 13 / 14 | Lite profile. Disables the 5.15 BPF uname spoof so older userspace sees real `4.9.337`, and strips `DEBUG_INFO_BTF`, `DEBUG_INFO`, `DEBUG_INFO_DWARF4`, `DEBUG_ATOMIC_SLEEP`, and `DEBUG_LIST`. *(Compile-tested; feedback on A13/14 ROMs is welcome.)* |

### Variants

| Variant | Source Branch | Description |
| :--- | :--- | :--- |
| **Vanilla** | `rakuen-a17` | Clean kernel with no KernelSU or SuSFS. Use this for non-root setups or Magisk. |
| **BakaSU** | `rakuen-a17-bakasu` | ReSukiSU / BakaSU kernel-space root integrated, without SuSFS. |
| **SuSFS** | `rakuen-a17-susfs` | BakaSU + SuSFS `v2.3.0` inline hooks enabled. |

Package naming format:

```text
Rakuen9810Kernel-<Edition>-<Variant>-Unified9810-<YYYYMMDD>.zip
```

## Features

- Linux `4.9.337` base for Exynos 9810 with SELinux **Enforcing**
- Unified AnyKernel3 installer (auto-detects `starlte`, `star2lte`, or `crownlte` via bootloader and device props)
- Single-tree Kconfig toggle (`CONFIG_RAKUEN_MODERN_BPF_SPOOF`) for Modern/Legacy builds without maintaining 6 separate source branches
- Built-in WireGuard (`wireguard-linux-compat` v1.0.20220627)
- Boeffla Wakelock Blocker v1.1.0 (disabled by default)
- Networking extras: BBR, Westwood, FQ qdisc, and `xt_HL` target enabled
- ZRAM memory tuning: adjusted default `page_cluster` and `vfs_cache_pressure`
- SuSFS `v2.3.0` variant includes `sus_path`, `sus_mount`, `sus_kstat`, `spoof_uname`, `spoof_cmdline_or_bootconfig`, `open_redirect`, `sus_map`, and KSU/SuSFS symbol hiding

## Installation

1. Download the ZIP matching your Android version (`Modern` or `Legacy`) and root choice (`Vanilla`, `BakaSU`, or `SuSFS`) from the **Releases** tab.
2. Reboot into TWRP, OrangeFox, or Lineage Recovery.
3. **Back up your current `Boot` partition** before flashing.
4. Flash the ZIP and reboot. No data or cache wipe is required.

### Notes

- **Switching from Magisk:** If you are moving to `BakaSU` or `SuSFS`, uninstall Magisk first (or restore your ROM's stock `boot.img`) to avoid root/ramdisk conflicts.
- **Root Manager & SuSFS Module:** `BakaSU` and `SuSFS` builds require a compatible ReSukiSU / BakaSU manager app. For SuSFS hiding rules, use a userspace module/CLI built for SuSFS `v2.3.0`.
- **Device Check:** Flashing on anything other than an Exynos 9810 device is blocked by `anykernel.sh`.

## Repository Structure

| Branch | Purpose |
| :--- | :--- |
| `main` | GitHub Actions workflows and documentation |
| `rakuen-a17` | Base kernel source (`Vanilla`) |
| `rakuen-a17-bakasu` | Base + BakaSU integration (`BakaSU`) |
| `rakuen-a17-susfs` | Base + BakaSU + SuSFS v2.3.0 inline hooks (`SuSFS`) |

## Building

### Option 1: GitHub Actions (Recommended)

You do not need a Linux PC to build your own ZIPs.

1. Fork this repository (`cq61tech/rakuen-9810-kernel`).
2. Open the **Actions** tab on your fork and enable workflows if prompted.
3. Select **2. Build Rakuen9810Kernel** -> **Run workflow**.
4. Configure the inputs:

| Input | Options | Notes |
| :--- | :--- | :--- |
| `edition` | `All`, `Modern`, `Legacy` | `All` builds both Modern and Legacy |
| `variant` | `All`, `Vanilla`, `BakaSU`, `SuSFS` | `All` builds all three variants |
| `target` | `unified`, `star2lte`, `starlte`, `crownlte` | `unified` packs all 3 devices into one ZIP |
| `release_tag` | Optional (e.g. `v1.0`) | Leave empty for Artifacts only; set a tag to publish a GitHub Release |

Running `All` + `All` + `unified` triggers 18 parallel compile jobs and outputs all 6 unified AnyKernel3 ZIPs.

### Option 2: Local Build (Linux)

#### 1. Install dependencies (Ubuntu / Debian)

```bash
sudo apt-get update
sudo apt-get install -y bc bison build-essential ccache curl flex git \
  libssl-dev libelf-dev libncurses-dev python3 cpio lz4 zstd dwarves zip unzip
```

#### 2. Fetch toolchains

This tree is built with AOSP Clang `r365631c` and GCC 4.9 (`aarch64` + `arm`).

```bash
mkdir -p toolchain/clang
curl -fSL "https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/android11-release/clang-r365631c.tar.gz" -o clang.tar.gz
tar -xzf clang.tar.gz -C toolchain/clang && rm -f clang.tar.gz

git clone --depth=1 https://android.googlesource.com/platform/prebuilts/gcc/linux-x86/aarch64/aarch64-linux-android-4.9 -b android11-release toolchain/gcc64
git clone --depth=1 https://android.googlesource.com/platform/prebuilts/gcc/linux-x86/arm/arm-linux-androideabi-4.9 -b android11-release toolchain/gcc32
```

#### 3. Clone and compile

Replace `rakuen-a17-susfs` with your target branch (`rakuen-a17` or `rakuen-a17-bakasu`) and `star2lte` with `starlte` or `crownlte` as needed.

```bash
git clone --depth=1 --recursive -b rakuen-a17-susfs https://github.com/cq61tech/rakuen-9810-kernel.git kernel
cd kernel

export PATH="$PWD/../toolchain/clang/bin:$PWD/../toolchain/gcc64/bin:$PWD/../toolchain/gcc32/bin:$PATH"
export ARCH=arm64
export SUBARCH=arm64
export CROSS_COMPILE=aarch64-linux-android-
export CROSS_COMPILE_ARM32=arm-linux-androideabi-
export CLANG_TRIPLE=aarch64-linux-gnu-
export CC=clang

# Generate defconfig (starlte / star2lte / crownlte)
make O=out ARCH=arm64 CC=clang exynos9810-star2lte_defconfig

# Optional: apply Legacy Lite flags (skip this block for Modern)
./scripts/config --file out/.config --disable CONFIG_RAKUEN_MODERN_BPF_SPOOF
./scripts/config --file out/.config --disable CONFIG_DEBUG_INFO_BTF
./scripts/config --file out/.config --disable CONFIG_DEBUG_INFO
./scripts/config --file out/.config --disable CONFIG_DEBUG_INFO_DWARF4
./scripts/config --file out/.config --disable CONFIG_DEBUG_ATOMIC_SLEEP
./scripts/config --file out/.config --disable CONFIG_DEBUG_LIST
make O=out ARCH=arm64 CC=clang olddefconfig

# Compile Image + dt.img
make -j"$(nproc --all)" O=out ARCH=arm64 CC=clang \
  KCFLAGS="-Wno-error -Wno-missing-braces" \
  Image.samsung
```

Outputs will be at `out/arch/arm64/boot/Image` and `out/arch/arm64/boot/dt.img`, ready to drop into AnyKernel3.

## Forking & Contributing

- **Branch workflow:** Apply general kernel patches on `rakuen-a17` first, then cherry-pick or rebase them onto `rakuen-a17-bakasu` and `rakuen-a17-susfs` so all three branches stay aligned.
- **SuSFS hooks:** On `rakuen-a17-susfs`, keep `CONFIG_KSU_MANUAL_HOOK` disabled. BakaSU compiles `ksu_su_compat_enabled` as a `static_key_true` on 4.9 (`KSU_COMPAT_USE_STATIC_KEY`), so any hook edits in `fs/exec.c`, `fs/open.c`, or `fs/stat.c` must use `static_branch_likely`.
- **Bug reports:** Open an Issue with your device codename, ROM name + Android version, kernel edition/variant, and logs (`dmesg` or `/sys/fs/pstore/console-ramoops*` in case of a kernel panic).
- **Pull requests:** Keep commits focused and test-compile at least one target before opening a PR.

## Credits

- Samsung & Exynos 9810 / LineageOS kernel maintainers
- [osm0sis](https://github.com/osm0sis/AnyKernel3) for AnyKernel3
- ReSukiSU / BakaSU developers
- simonpunk & wxx9248 for SuSFS and the Linux 4.9 port
- WireGuard team & Lord Boeffla (Boeffla Wakelock Blocker)

## License & Disclaimer

The Linux kernel source is licensed under **GPLv2**. Flashing custom kernels always carries some risk, so keep a backup of your stock `boot.img` handy.
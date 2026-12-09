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

import argparse
import hashlib
import os
import pathlib
import shutil
import subprocess
import tempfile
import zipfile

EXEC_NAMES = {
    "update-binary", "update-binary-installer",
    "aroma_installer-arm64", "aroma_installer-arm32",
    "detect.sh", "anykernel.sh", "ak3-core.sh", "ak3-aroma.sh",
    "busybox", "fec", "httools_static", "lptools_static",
    "magiskboot", "magiskpolicy", "snapshotupdater_static",
}

MODEL_MAP = {
    "starlte": "Galaxy S9",
    "star2lte": "Galaxy S9+",
    "crownlte": "Galaxy Note 9",
}

SLOT_PREFIX_MAP = {
    "raw-aosp-a1314-": "a1314",
    "raw-aosp-a1517-": "a1517",
    "raw-oneui7-": "oneui7",
    "raw-oneui8-": "oneui8",
}

DETECT_SH = r"""#!/sbin/sh
if [ -d /tmp ] && [ -w /tmp ]; then
  OUT=/tmp/rakuen_detect.prop
else
  mkdir -p /dev/tmp 2>/dev/null
  OUT=/dev/tmp/rakuen_detect.prop
fi
um_sr=0
um_s=0
bp=""
op=""
for f in /system_root/system/build.prop /system/system/build.prop /system/build.prop; do
  [ -f "$f" ] && bp="$f" && break
done
if [ -z "$bp" ]; then
  if [ -d /system_root ] && mount -o ro /system_root 2>/dev/null; then
    um_sr=1
  elif [ -d /system ] && mount -o ro /system 2>/dev/null; then
    um_s=1
  fi
  for f in /system_root/system/build.prop /system/system/build.prop /system/build.prop; do
    [ -f "$f" ] && bp="$f" && break
  done
fi
for f in /system_root/system/product/etc/build.prop /system/product/etc/build.prop /product/etc/build.prop; do
  [ -f "$f" ] && op="$f" && break
done
rel=""
sdk=""
oui=""
if [ -n "$bp" ]; then
  rel=$(grep '^ro\.build\.version\.release=' "$bp" 2>/dev/null | head -n 1 | cut -d= -f2 | sed 's/[^0-9.]//g')
  [ -z "$rel" ] && rel=$(grep '^ro\.system\.build\.version\.release=' "$bp" 2>/dev/null | head -n 1 | cut -d= -f2 | sed 's/[^0-9.]//g')
  sdk=$(grep '^ro\.build\.version\.sdk=' "$bp" 2>/dev/null | head -n 1 | cut -d= -f2 | sed 's/[^0-9.]//g')
  [ -z "$sdk" ] && sdk=$(grep '^ro\.system\.build\.version\.sdk=' "$bp" 2>/dev/null | head -n 1 | cut -d= -f2 | sed 's/[^0-9.]//g')
  oui=$(grep '^ro\.build\.version\.oneui=' "$bp" 2>/dev/null | head -n 1 | cut -d= -f2 | sed 's/[^0-9.]//g')
fi
if [ -z "$oui" ] && [ -n "$op" ]; then
  oui=$(grep '^ro\.build\.version\.oneui=' "$op" 2>/dev/null | head -n 1 | cut -d= -f2 | sed 's/[^0-9.]//g')
fi
if [ -z "$rel" ] && [ "$BOOTMODE" = "true" ]; then
  rel=$(getprop ro.build.version.release 2>/dev/null | sed 's/[^0-9.]//g')
  sdk=$(getprop ro.build.version.sdk 2>/dev/null | sed 's/[^0-9.]//g')
  oui=$(getprop ro.build.version.oneui 2>/dev/null | sed 's/[^0-9.]//g')
fi
[ "$um_sr" = 1 ] && umount /system_root 2>/dev/null
[ "$um_s" = 1 ] && umount /system 2>/dev/null
r=$(echo "$rel" | cut -d. -f1)
a=""
case "$r" in
  13|14|15|16|17) a="$r" ;;
esac
if [ -z "$a" ]; then
  case "$sdk" in
    33) a=13 ;;
    34) a=14 ;;
    35) a=15 ;;
    36) a=16 ;;
    37) a=17 ;;
  esac
fi
[ -z "$a" ] && a=16
ov=8
is_o=0
case "$oui" in
  7*) ov=7; is_o=1 ;;
  8*) ov=8; is_o=1 ;;
esac
if [ "$is_o" = 0 ] && [ "$a" = 15 ]; then
  ov=7
fi
printf "aosp_ver=%s\noneui_ver=%s\nis_oneui=%s\n" "$a" "$ov" "$is_o" > "$OUT"
"""

AROMA_CFG_TMPL = r"""ini_set("rom_name", "Rakuen9810Kernel");
ini_set("rom_version", "__VERSION__");
ini_set("rom_author", "cq61tech");
ini_set("rom_device", "__DEVICE__");
ini_set("rom_date", "2026");

fontresload("0", "ttf/JetBrainsMono-Regular.ttf;ttf/Roboto-Regular.ttf;", "11");
fontresload("1", "ttf/JetBrainsMono-Regular.ttf;ttf/Roboto-Regular.ttf;", "14");
theme("amoled");

setvar("aosp_ver", file_getprop("/tmp/rakuen_detect.prop", "aosp_ver"));
setvar("oneui_ver", file_getprop("/tmp/rakuen_detect.prop", "oneui_ver"));
setvar("is_oneui", file_getprop("/tmp/rakuen_detect.prop", "is_oneui"));
if getvar("aosp_ver") == "" then
  setvar("aosp_ver", file_getprop("/dev/tmp/rakuen_detect.prop", "aosp_ver"));
  setvar("oneui_ver", file_getprop("/dev/tmp/rakuen_detect.prop", "oneui_ver"));
  setvar("is_oneui", file_getprop("/dev/tmp/rakuen_detect.prop", "is_oneui"));
endif;
setvar("det_text", "Unknown");
if getvar("aosp_ver") != "" then
  if getvar("is_oneui") == "1" then
    setvar("det_text", "One UI " + getvar("oneui_ver") + " (Android " + getvar("aosp_ver") + ")");
  else
    setvar("det_text", "Android " + getvar("aosp_ver"));
  endif;
endif;

setvar("r_oui", "0");
setvar("r_aosp", "0");
if getvar("is_oneui") == "1" then
  setvar("r_oui", "1");
else
  setvar("r_aosp", "1");
endif;

setvar("d13", "0");
setvar("d14", "0");
setvar("d15", "0");
setvar("d16", "0");
setvar("d17", "0");
if getvar("aosp_ver") == "13" then setvar("d13", "1"); endif;
if getvar("aosp_ver") == "14" then setvar("d14", "1"); endif;
if getvar("aosp_ver") == "15" then setvar("d15", "1"); endif;
if getvar("aosp_ver") == "16" then setvar("d16", "1"); endif;
if getvar("aosp_ver") == "17" then setvar("d17", "1"); endif;
if getvar("aosp_ver") == "" then setvar("d16", "1"); endif;

setvar("o7", "0");
setvar("o8", "0");
if getvar("oneui_ver") == "7" then
  setvar("o7", "1");
else
  setvar("o8", "1");
endif;

ini_set("text_next", "Next");
viewbox(
  "Rakuen9810Kernel",
  "<b>Rakuen9810Kernel __VERSION__</b>\n" +
  "Target: __MODEL__ (__DEVICE__)\n" +
  "Base: Linux 4.9.337 (Exynos 9810)\n" +
  "Detected: " + getvar("det_text") + "\n" +
  "Mode: " + iif(is_volkey() == "1", "Volume Key Mode", "Touch GUI") + "\n\n" +
  "Back up your BOOT partition before flashing.\n" +
  "<#9898A6>Bundled: __BUNDLED__</#>"__WELCOME_ICON__
);

selectbox(
  "ROM Base",
  "Select your installed ROM type (auto-detected pre-selected):",
  "@customize",
  "rom.prop",
  "One UI based", "Stock or ported One UI ROMs", getvar("r_oui"),
  "AOSP / Pixel", "LineageOS, Evolution X, Pixel and other AOSP ROMs", getvar("r_aosp")
);

if prop("rom.prop", "selected.0") == "1" then
  selectbox(
    "One UI Version",
    "Auto-detected option is selected. Change it if needed.",
    "@customize",
    "ver.prop",
    "One UI 7", "Android 15", getvar("o7"),
    "One UI 8", "Android 16", getvar("o8")
  );
else
  selectbox(
    "Android Version",
    "Auto-detected option is selected. Change it if needed.",
    "@customize",
    "ver.prop",
    "Android 13", "", getvar("d13"),
    "Android 14", "", getvar("d14"),
    "Android 15", "", getvar("d15"),
    "Android 16", "", getvar("d16"),
    "Android 17", "", getvar("d17")
  );
endif;

selectbox(
  "Kernel Variant",
  "Choose which build variant to install:",
  "@install",
  "var.prop",
  "Vanilla", "Pure kernel. No built-in root or SuSFS.", 1,
  "BakaSU", "BakaSU root, without SuSFS.", 0,
  "SuSFS", "BakaSU root + SuSFS v2.3.0 (uname spoofing ready).", 0
);

if prop("var.prop", "selected.0") == "1" then
  viewbox(
    "Rakuen Kernel Manager",
    "<#EF5350><b>Rakuen Kernel Manager (RKM) requires root.</b></#>\n\n" +
    "<#EF5350>Vanilla ships without built-in root. Without separate root (Magisk, APatch, etc.), RKM cannot control kernel features, overclocking, thermal or voltage tuning.</#>\n\n" +
    "Install RKM __RKM_VER__ after booting if you plan to root separately.",
    "@confirm"
  );
endif;
if prop("var.prop", "selected.0") == "2" then
  viewbox(
    "Rakuen Kernel Manager",
    "<#EF5350><b>Rakuen Kernel Manager (RKM) is required.</b></#>\n\n" +
    "Install RKM __RKM_VER__ after booting and grant root access for kernel tuning.",
    "@confirm"
  );
endif;
if prop("var.prop", "selected.0") == "3" then
  viewbox(
    "Rakuen Kernel Manager",
    "<b>SuSFS v2.3.0 selected.</b>\n\n" +
    "Install RKM __RKM_VER__ after booting. When uname spoofing is active, tap:\n" +
    "<b>I'm using SuSFS, continue</b> (saved persistently).",
    "@confirm"
  );
endif;

setvar("sel_rom", "AOSP / Pixel");
setvar("sel_ver", "Android 16");
if prop("rom.prop", "selected.0") == "1" then
  setvar("sel_rom", "One UI based");
  if prop("ver.prop", "selected.0") == "1" then
    setvar("sel_ver", "One UI 7 (Android 15)");
  else
    setvar("sel_ver", "One UI 8 (Android 16)");
  endif;
else
  if prop("ver.prop", "selected.0") == "1" then setvar("sel_ver", "Android 13"); endif;
  if prop("ver.prop", "selected.0") == "2" then setvar("sel_ver", "Android 14"); endif;
  if prop("ver.prop", "selected.0") == "3" then setvar("sel_ver", "Android 15"); endif;
  if prop("ver.prop", "selected.0") == "4" then setvar("sel_ver", "Android 16"); endif;
  if prop("ver.prop", "selected.0") == "5" then setvar("sel_ver", "Android 17"); endif;
endif;

setvar("sel_var", "Vanilla (No KSU/SuSFS)");
if prop("var.prop", "selected.0") == "2" then setvar("sel_var", "BakaSU (No SuSFS)"); endif;
if prop("var.prop", "selected.0") == "3" then setvar("sel_var", "SuSFS (BakaSU + SuSFS v2.3.0)"); endif;

ini_set("text_next", "Flash Kernel");
viewbox(
  "Ready to Flash",
  "Detected: <b>" + getvar("det_text") + "</b>\n" +
  "ROM Base: <b>" + getvar("sel_rom") + "</b>\n" +
  "Version: <b>" + getvar("sel_ver") + "</b>\n" +
  "Variant: <b>" + getvar("sel_var") + "</b>\n\n" +
  "Tap <b>Flash Kernel</b> to start.",
  "@confirm"
);

ini_set("text_next", "Next");
install(
  "Flashing Rakuen9810Kernel",
  "Injecting selected kernel into BOOT...",
  "@install",
  "Flash complete. You can inspect the log below."
);

ini_set("text_next", "Finish");
if checkviewbox(
  "Installation Complete",
  "<b>Rakuen9810Kernel __VERSION__</b> has been flashed.\n\n" +
  "Kitty left the boot image intact.",
  "@confirm",
  "Reboot device now",
  "0"
) == "1" then
  reboot("onfinish");
endif;
"""

ANYKERNEL_SH_TMPL = r"""### Rakuen9810Kernel Multi-ROM AnyKernel3 + AROMA-Next Script
properties() { '
kernel.string=Rakuen9810Kernel __VERSION__ (ANI) by cq61tech
do.devicecheck=0
do.modules=0
do.systemless=0
do.cleanup=1
do.cleanuponabort=0
supported.versions=
supported.patchlevels=
'; }

if [ -e /dev/block/platform/11120000.ufs/by-name/BOOT ]; then
  BLOCK=/dev/block/platform/11120000.ufs/by-name/BOOT;
elif [ -e /dev/block/by-name/BOOT ]; then
  BLOCK=/dev/block/by-name/BOOT;
else
  BLOCK=auto;
fi;
IS_SLOT_DEVICE=0;
RAMDISK_COMPRESSION=auto;
PATCH_VBMETA_FLAG=auto;

. tools/ak3-core.sh;
. tools/ak3-aroma.sh;

getp_det() {
  for f in /tmp/rakuen_detect.prop /dev/tmp/rakuen_detect.prop; do
    if [ -f "$f" ]; then
      grep "^$1=" "$f" 2>/dev/null | head -n 1 | cut -d= -f2- | tr -d '\r'
      return 0
    fi
  done
}

BL=$(getprop ro.boot.bootloader);
[ -z "$BL" ] && BL=$(getprop ro.bootloader);
[ -z "$BL" ] && BL=$(grep -o 'androidboot.bootloader=[^ ]*' /proc/cmdline 2>/dev/null | cut -d= -f2);

case "$BL" in
  G960*) TARGET_DEV="starlte"; MODEL_NAME="starlte (Galaxy S9)" ;;
  G965*) TARGET_DEV="star2lte"; MODEL_NAME="star2lte (Galaxy S9+)" ;;
  N960*) TARGET_DEV="crownlte"; MODEL_NAME="crownlte (Galaxy Note 9)" ;;
  *)
    DEV_PROP=$(getprop ro.product.device);
    [ -z "$DEV_PROP" ] && DEV_PROP=$(getprop ro.build.product);
    case "$DEV_PROP" in
      starlte*)  TARGET_DEV="starlte"; MODEL_NAME="starlte (Galaxy S9)" ;;
      star2lte*) TARGET_DEV="star2lte"; MODEL_NAME="star2lte (Galaxy S9+)" ;;
      crownlte*) TARGET_DEV="crownlte"; MODEL_NAME="crownlte (Galaxy Note 9)" ;;
      *) abort " ! Unsupported device (BL: ${BL:-none}, DEV: ${DEV_PROP:-none}). Exynos 9810 only!" ;;
    esac
  ;;
esac;

[ "$TARGET_DEV" = "__DEVICE__" ] || abort " ! This package is for __DEVICE__ (__MODEL__) only (detected: $TARGET_DEV).";

ROM_I="$(ak3_aroma_prop rom.prop selected.0 1)";
VER_I="$(ak3_aroma_prop ver.prop selected.0 2)";
VAR_I="$(ak3_aroma_prop var.prop selected.0 1)";

av="$(getp_det aosp_ver)";
ov="$(getp_det oneui_ver)";
io="$(getp_det is_oneui)";
if [ "$io" = "1" ]; then
  DET_STR="One UI $ov (Android $av)";
elif [ -n "$av" ]; then
  DET_STR="Android $av";
else
  DET_STR="Unknown";
fi;

if [ "$ROM_I" = "1" ]; then
  ROM_LABEL="One UI based";
  case "$VER_I" in
    1) VER_LABEL="One UI 7 (Android 15)"; PSLUG="oneui7" ;;
    2) VER_LABEL="One UI 8 (Android 16)"; PSLUG="oneui8" ;;
    *) abort " ! Invalid One UI version selection: $VER_I" ;;
  esac;
elif [ "$ROM_I" = "2" ]; then
  ROM_LABEL="AOSP / Pixel";
  case "$VER_I" in
    1) VER_LABEL="Android 13"; PSLUG="a1314" ;;
    2) VER_LABEL="Android 14"; PSLUG="a1314" ;;
    3) VER_LABEL="Android 15"; PSLUG="a1517" ;;
    4) VER_LABEL="Android 16"; PSLUG="a1517" ;;
    5) VER_LABEL="Android 17"; PSLUG="a1517" ;;
    *) abort " ! Invalid Android version selection: $VER_I" ;;
  esac;
else
  abort " ! Invalid ROM Base selection: $ROM_I";
fi;

case "$VAR_I" in
  1) VSLUG="vanilla"; VNAME="Vanilla (No KSU/SuSFS)"; RKM_NOTE="Separate root required" ;;
  2) VSLUG="bakasu";  VNAME="BakaSU (No SuSFS)";       RKM_NOTE="RKM __RKM_VER__ recommended" ;;
  3) VSLUG="susfs";   VNAME="BakaSU + SuSFS v2.3.0";   RKM_NOTE="RKM __RKM_VER__ (enable SuSFS bypass)" ;;
  *) abort " ! Invalid variant selection: $VAR_I" ;;
esac;

VDIR="${PSLUG}-${VSLUG}";
ak3_aroma_progress 0.15 "Preparing $VER_LABEL / $VNAME...";
ak3_aroma_select_variant "$VDIR" || abort " ! Payload not bundled for $VER_LABEL / $VNAME (variants/$VDIR missing). BOOT untouched!";

FOUND_IMG=0;
for kp in "$AKHOME/Image" "$AKHOME/Image.gz" "$AKHOME/Image.lz4" "$AKHOME/Image.gz-dtb" "$AKHOME/Image.lz4-dtb" "$AKHOME/zImage"; do
  [ -f "$kp" ] && FOUND_IMG=1 && break;
done;
[ "$FOUND_IMG" = "1" ] || abort " ! Kernel Image missing after copying variants/$VDIR";

ui_print "------------------------------------------";
ui_print " Kernel     : Rakuen9810Kernel __VERSION__";
ui_print " Detected   : $DET_STR";
ui_print " ROM Base   : $ROM_LABEL";
ui_print " Version    : $VER_LABEL";
ui_print " Variant    : $VNAME";
ui_print " RKM        : $RKM_NOTE";
ui_print " Base       : Linux 4.9.337 (Exy9810)";
ui_print " Device     : $MODEL_NAME";
ui_print " Bootloader : ${BL:-fallback}";
ui_print " Maintainer : cq61tech";
ui_print "------------------------------------------";

ak3_aroma_progress 0.40 "Extracting current BOOT image...";
split_boot;

ak3_aroma_progress 0.75 "Injecting Rakuen9810Kernel ($VER_LABEL / $VNAME)...";
flash_boot;

if [ "$ROM_I" = "2" ]; then
  ph=/vendor/etc/powerhint.json
  if [ -d /tmp ] && [ -w /tmp ]; then
    tmp=/tmp/powerhint.json
  else
    mkdir -p /dev/tmp 2>/dev/null
    tmp=/dev/tmp/powerhint.json
  fi
  um=0
  rw=0
  if [ ! -f "$ph" ] && mount /vendor 2>/dev/null; then
    um=1
  fi
  if [ -f "$ph" ] && grep -q EXPENSIVE_RENDERING "$ph"; then
    if mount -o rw,remount /vendor 2>/dev/null; then
      rw=1
    fi
    if [ -w "$ph" ]; then
      awk '
        /"PowerHint":[ \t]*"EXPENSIVE_RENDERING"/{e=1;n=0}
        e&&/"Node":/{n=0}
        e&&/"GPUMinFreq"/{n=1}
        e&&/"CPULittleClusterMinFreq"/{n=2}
        e&&n==1&&/"Value":[ \t]*"455000"/{sub(/455000/,"260000");n=0}
        e&&n==2&&/"Value":[ \t]*"1950000"/{sub(/1950000/,"0");n=0}
        e&&/}/{e=0;n=0}
        1' "$ph" > "$tmp" || true
      if [ -s "$tmp" ] && ! cmp -s "$ph" "$tmp"; then
        cat "$tmp" > "$ph"
        sync
        ui_print " - Patched powerhint.json"
      fi
      rm -f "$tmp"
    fi
    if [ "$rw" = 1 ] && [ "$um" = 0 ]; then
      mount -o ro,remount /vendor 2>/dev/null || true
    fi
  fi
  if [ "$um" = 1 ]; then
    umount /vendor 2>/dev/null || true
  fi

  if [ "$VSLUG" != "vanilla" ]; then
    mount /data 2>/dev/null || true;
    if [ -d /data/adb ] || [ -d /data/data ]; then
      mkdir -p /data/adb/service.d;
      cat << 'RKM_EOF' > /data/adb/service.d/99-rakuen-handshake.sh
#!/system/bin/sh
if ! grep -qi "Rakuen" /proc/version 2>/dev/null && ! [ -d /sys/kernel/rakuen_thermal ] && ! (zcat /proc/config.gz 2>/dev/null || gzip -dc /proc/config.gz 2>/dev/null) | grep -qi "Rakuen"; then
  rm -f "$0"
  exit 0
fi

i=0
while [ "$(getprop sys.boot_completed)" != "1" ] && [ "$i" -lt 60 ]; do
  sleep 2
  i=$((i + 1))
done
sleep 6

MALI="/sys/devices/platform/17500000.mali"

post_notif() {
  su 2000 -c "cmd notification post -S bigtext -t '$1' 'rakuen_rkm_lock' '$2'" 2>/dev/null || su -lp 2000 -c "cmd notification post -S bigtext -t '$1' 'rakuen_rkm_lock' '$2'" 2>/dev/null || cmd notification post -S bigtext -t "$1" 'rakuen_rkm_lock' "$2" 2>/dev/null
}

if pm path io.github.cq61tech.rkm >/dev/null 2>&1; then
  echo 1 > /sys/power/cpuhotplug/governor/enabled 2>/dev/null
  echo 8 > /sys/power/cpuhotplug/max_online_cpu 2>/dev/null
  echo 2886000 > /sys/devices/system/cpu/cpu4/cpufreq/scaling_max_freq 2>/dev/null
  echo 1950000 > /sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq 2>/dev/null
  echo 10000 > /sys/devices/system/cpu/cpufreq/policy4/schedutil/up_rate_limit_us 2>/dev/null
  echo 15000 > /sys/devices/system/cpu/cpufreq/policy4/schedutil/down_rate_limit_us 2>/dev/null
  echo 10000 > /sys/devices/system/cpu/cpufreq/policy0/schedutil/up_rate_limit_us 2>/dev/null
  echo 20000 > /sys/devices/system/cpu/cpufreq/policy0/schedutil/down_rate_limit_us 2>/dev/null
  echo 0 > "$MALI/dvfs_max_lock" 2>/dev/null
  GPU_MAX=$(awk '{for(i=1;i<=NF;i++) if($i~/^[0-9]+$/ && $i>100000) print $i}' "$MALI/dvfs_table" 2>/dev/null | sort -nr | head -n 1)
  [ -n "$GPU_MAX" ] && echo "$GPU_MAX" > /sys/kernel/gpu/gpu_max_clock 2>/dev/null
  echo 78 > "$MALI/highspeed_load" 2>/dev/null
  echo 20 > "$MALI/polling_speed" 2>/dev/null
  for b in /sys/block/sda /sys/block/sdb /sys/block/sdc /sys/block/mmcblk0; do
    [ -f "$b/queue/scheduler" ] && grep -qw cfq "$b/queue/scheduler" && echo cfq > "$b/queue/scheduler" 2>/dev/null
  done
  echo 100 > /proc/sys/vm/swappiness 2>/dev/null
  echo 60 > /proc/sys/vm/vfs_cache_pressure 2>/dev/null
  echo 20 > /proc/sys/vm/watermark_scale_factor 2>/dev/null
  touch /dev/.rakuen_unlocked 2>/dev/null
else
  echo 0 > /sys/power/cpuhotplug/governor/enabled 2>/dev/null
  echo 8 > /sys/power/cpuhotplug/max_online_cpu 2>/dev/null
  echo 1794000 > /sys/devices/system/cpu/cpu4/cpufreq/scaling_max_freq 2>/dev/null
  echo 1586000 > /sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq 2>/dev/null
  echo 20000 > /sys/devices/system/cpu/cpufreq/policy4/schedutil/up_rate_limit_us 2>/dev/null
  echo 20000 > /sys/devices/system/cpu/cpufreq/policy0/schedutil/up_rate_limit_us 2>/dev/null
  echo 455000 > "$MALI/dvfs_max_lock" 2>/dev/null
  echo 95 > "$MALI/highspeed_load" 2>/dev/null
  echo 100 > "$MALI/polling_speed" 2>/dev/null
  for b in /sys/block/sda /sys/block/sdb /sys/block/sdc /sys/block/mmcblk0; do
    [ -f "$b/queue/scheduler" ] && echo cfq > "$b/queue/scheduler" 2>/dev/null
  done
  echo 60 > /proc/sys/vm/swappiness 2>/dev/null
  echo 100 > /proc/sys/vm/vfs_cache_pressure 2>/dev/null

  LOCALE="$(getprop persist.sys.locale)$(getprop ro.product.locale)"
  case "$LOCALE" in
    *tr*|*TR*)
      TITLE="Rakuen9810Kernel"
      MSG="Rakuen Kernel Manager bulunamadı, kernel özellikleri devre dışı. Tam performansı açmak için RKM uygulamasını kurun."
      ;;
    *ru*|*RU*)
      TITLE="Rakuen9810Kernel"
      MSG="Rakuen Kernel Manager не найден, функции ядра отключены. Установите RKM для активации."
      ;;
    *)
      TITLE="Rakuen9810Kernel"
      MSG="Rakuen Kernel Manager not found, kernel features are disabled. Install RKM to unlock full performance."
      ;;
  esac
  post_notif "$TITLE" "$MSG"
fi
RKM_EOF
      chmod 0755 /data/adb/service.d/99-rakuen-handshake.sh;
      ui_print " > Installed RKM handshake check.";
    fi;
  fi;
fi;

ak3_aroma_progress 1.00 "Done! Kitty left the boot image intact.";
"""

def sha12(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()[:12]

def find_ani_root(extract_dir: pathlib.Path) -> pathlib.Path:
    if (extract_dir / "META-INF/com/google/android/update-binary").exists():
        return extract_dir
    for child in extract_dir.iterdir():
        if child.is_dir() and (child / "META-INF/com/google/android/update-binary").exists():
            return child
    raise RuntimeError("ani-ak3.zip icinde META-INF/com/google/android/update-binary bulunamadi")

def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--device", required=True, choices=sorted(MODEL_MAP))
    ap.add_argument("--version", required=True)
    ap.add_argument("--rkm-ver", default="v0.1.5")
    ap.add_argument("--ani-zip", required=True)
    ap.add_argument("--banner", required=True)
    ap.add_argument("--logo", required=True)
    ap.add_argument("--staged-dir", required=True)
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--no-welcome-icon", action="store_true")
    args = ap.parse_args()

    device = args.device
    model = MODEL_MAP[device]
    staged_dir = pathlib.Path(args.staged_dir)
    out_dir = pathlib.Path(args.out_dir).resolve().resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    out_zip = out_dir / f"Rakuen9810-ANI-{device}-{args.version}.zip"

    with tempfile.TemporaryDirectory() as td:
        tmp = pathlib.Path(td)
        ani_ext = tmp / "ani_ext"
        with zipfile.ZipFile(args.ani_zip, "r") as zf:
            zf.extractall(ani_ext)
        ani_src = find_ani_root(ani_ext)
        ani_meta = ani_src / "META-INF/com/google/android"

        work = tmp / "work"
        dst_meta = work / "META-INF/com/google/android"
        dst_meta.mkdir(parents=True)
        shutil.copytree(ani_meta / "bin", dst_meta / "bin")

        ub = (ani_meta / "update-binary").read_text(encoding="utf-8")
        hook = (
            'unzip -o "$ZIPFILE" "META-INF/com/google/android/aroma/detect.sh" -d "$TMPDIR" >/dev/null 2>&1\n'
            'sh "$TMPDIR/META-INF/com/google/android/aroma/detect.sh" >/dev/null 2>&1\n'
        )
        assert '"$BIN_PATH" "$1" "$2" "$3"' in ub, "update-binary hook noktasi bulunamadi"
        ub = ub.replace('"$BIN_PATH" "$1" "$2" "$3"', hook + '"$BIN_PATH" "$1" "$2" "$3"', 1)
        if '"$BIN_PATH" "$MODE_FLAG" "$1" "$2" "$3"' in ub:
            ub = ub.replace('"$BIN_PATH" "$MODE_FLAG" "$1" "$2" "$3"', hook + '"$BIN_PATH" "$MODE_FLAG" "$1" "$2" "$3"', 1)
        subprocess.run(["sh", "-n"], input=ub, text=True, check=True)
        (dst_meta / "update-binary").write_text(ub, encoding="utf-8")

        shutil.copy2(ani_meta / "update-binary-installer", dst_meta / "update-binary-installer")
        (dst_meta / "updater-script").write_text(f'ui_print("Rakuen9810Kernel {args.version}");\n', encoding="utf-8")

        dst_aroma = dst_meta / "aroma"
        (dst_aroma / "ttf").mkdir(parents=True)
        shutil.copy2(ani_meta / "aroma/ttf/JetBrainsMono-Regular.ttf", dst_aroma / "ttf/JetBrainsMono-Regular.ttf")
        shutil.copy2(ani_meta / "aroma/ttf/Roboto-Regular.ttf", dst_aroma / "ttf/Roboto-Regular.ttf")

        (dst_aroma / "themes/amoled").mkdir(parents=True)
        shutil.copy2(ani_meta / "aroma/themes/amoled/theme.prop", dst_aroma / "themes/amoled/theme.prop")

        logo_path = pathlib.Path(args.logo)
        use_icon = (not args.no_welcome_icon) and logo_path.exists()
        if use_icon:
            for dst in (
                dst_aroma / "icons/rakuen.png",
                dst_aroma / "themes/amoled/icons/rakuen.png",
                dst_aroma / "themes/amoled/icon.rakuen.png",
            ):
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(logo_path, dst)

        (dst_aroma / "langs").mkdir(parents=True)
        for lf in ("en.lang", "en.lang.json"):
            sf = ani_meta / "aroma/langs" / lf
            if sf.exists():
                shutil.copy2(sf, dst_aroma / "langs" / lf)

        for opt_dir in ("splash", "sounds/ani"):
            sd = ani_meta / "aroma" / opt_dir
            if sd.exists():
                shutil.copytree(sd, dst_aroma / opt_dir)

        subprocess.run(["sh", "-n"], input=DETECT_SH, text=True, check=True)
        (dst_aroma / "detect.sh").write_text(DETECT_SH, encoding="utf-8")

        banner_txt = pathlib.Path(args.banner).read_text(encoding="utf-8")
        (dst_aroma / "kitty.txt").write_text(banner_txt, encoding="utf-8")
        (work / "banner").write_text(banner_txt, encoding="utf-8")

        shutil.copytree(ani_src / "tools", work / "tools")

        bundled = []
        suffix = f"-{device}"
        for art_dir in sorted(staged_dir.iterdir()):
            if not art_dir.is_dir() or not art_dir.name.endswith(suffix):
                continue
            slot_prefix = next((p for p in SLOT_PREFIX_MAP if art_dir.name.startswith(p)), None)
            if not slot_prefix:
                continue
            base_slug = SLOT_PREFIX_MAP[slot_prefix]
            variant = art_dir.name[len(slot_prefix):-len(suffix)].lower()
            vdir_name = f"{base_slug}-{variant}"
            img_src = art_dir / "Image"
            if not img_src.exists():
                raise RuntimeError(f"Image bulunamadi: {art_dir}")
            vout = work / "variants" / vdir_name
            vout.mkdir(parents=True, exist_ok=True)
            shutil.copy2(img_src, vout / "Image")
            if (art_dir / "dt.img").exists():
                shutil.copy2(art_dir / "dt.img", vout / "dt")
            elif (art_dir / "dt").exists():
                shutil.copy2(art_dir / "dt", vout / "dt")
            bundled.append(vdir_name)
            print(f"  + {vdir_name:16s} Image={img_src.stat().st_size}B sha256={sha12(img_src)}")

        if not bundled:
            raise RuntimeError(f"{device} icin hicbir variant payloadi bulunamadi: {staged_dir}")

        grouped = []
        for grp, label in (("a1314", "A13-14"), ("a1517", "A15-17"), ("oneui7", "OneUI7"), ("oneui8", "OneUI8")):
            if any(b.startswith(grp + "-") for b in bundled):
                grouped.append(label)
        bundled_str = ", ".join(grouped) if grouped else ", ".join(bundled)

        welcome_icon = ',\n  "@rakuen"' if use_icon else ""
        aroma_cfg = (
            AROMA_CFG_TMPL
            .replace("__VERSION__", args.version)
            .replace("__DEVICE__", device)
            .replace("__MODEL__", model)
            .replace("__RKM_VER__", args.rkm_ver)
            .replace("__BUNDLED__", bundled_str)
            .replace("__WELCOME_ICON__", welcome_icon)
        )
        for bad in ("modern", "legacy", "boot target", "\u2014"):
            assert bad not in aroma_cfg.lower(), f"aroma-config yasakli ifade iceriyor: {bad}"
        (dst_meta / "aroma-config").write_text(aroma_cfg, encoding="utf-8")

        ak_sh = (
            ANYKERNEL_SH_TMPL
            .replace("__VERSION__", args.version)
            .replace("__DEVICE__", device)
            .replace("__MODEL__", model)
            .replace("__RKM_VER__", args.rkm_ver)
        )
        for bad in ("modern", "legacy", "target img", "img_mode", "\u2014"):
            assert bad not in ak_sh.lower(), f"anykernel.sh yasakli ifade iceriyor: {bad}"
        subprocess.run(["sh", "-n"], input=ak_sh, text=True, check=True)
        (work / "anykernel.sh").write_text(ak_sh, encoding="utf-8")

        for p in work.rglob("*"):
            if p.is_file():
                os.chmod(p, 0o755 if p.name in EXEC_NAMES else 0o644)

        if out_zip.exists():
            out_zip.unlink()
        subprocess.run(
            ["zip", "-r", "-q", "-6", "-X", str(out_zip), "META-INF", "anykernel.sh", "banner", "tools", "variants"],
            cwd=work,
            check=True,
        )
        subprocess.run(["unzip", "-tq", str(out_zip)], check=True)
        print(f"OK: {out_zip.name} | {out_zip.stat().st_size / (1024*1024):.2f} MB | sha256={sha12(out_zip)}")

if __name__ == "__main__":
    main()

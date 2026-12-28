#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CPK_FILES=(
  diva2exdata.cpk
  diva2exscript.cpk
  diva2exsound.cpk
  diva2exstarting.cpk
  diva2exumddata.cpk
)

SD_PATH=""
AFS_PATH=""
MODEL=""
EXTRAS_DIR=""
SKIP_CPK=0
ASSUME_YES=0

usage() {
  cat <<'EOF'
Usage: ./install.sh [options]

Options:
  --sd <path>        Path to mounted Nintendo 3DS SD card root
  --afs <path>       Path to PSP AFS folder (or ISO root with PSP_GAME/USRDIR/media/afs)
  --model <m>        3DS build to install: n3ds | o3ds | both
  --extras <dir>     Optional directory containing lyrics.bin and/or opening.dvf
  --skip-cpk         Do not copy CPK archives
  --yes              Non-interactive confirmation (requires --sd/--model or auto-detect)
  -h, --help         Show this help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --sd) SD_PATH="${2:-}"; shift 2 ;;
    --afs) AFS_PATH="${2:-}"; shift 2 ;;
    --model) MODEL="${2:-}"; shift 2 ;;
    --extras) EXTRAS_DIR="${2:-}"; shift 2 ;;
    --skip-cpk) SKIP_CPK=1; shift ;;
    --yes|-y) ASSUME_YES=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "Unknown option: $1" >&2; usage; exit 2 ;;
  esac
done

locate_3dsx() {
  local name="$1"
  for p in "$SCRIPT_DIR/3ds/diva3ds/$name" "$SCRIPT_DIR/$name" "$SCRIPT_DIR/../$name"; do
    if [[ -f "$p" ]]; then
      echo "$p"
      return 0
    fi
  done
  return 1
}

find_file_ci() {
  local dir="$1" target="$2"
  local lower_target
  lower_target="$(printf '%s' "$target" | tr '[:upper:]' '[:lower:]')"
  local f base
  shopt -s nullglob
  for f in "$dir"/*; do
    [[ -f "$f" ]] || continue
    base="$(basename "$f")"
    if [[ "$(printf '%s' "$base" | tr '[:upper:]' '[:lower:]')" == "$lower_target" ]]; then
      shopt -u nullglob
      echo "$f"
      return 0
    fi
  done
  shopt -u nullglob
  return 1
}

resolve_afs_dir() {
  local base="$1"
  if [[ ! -d "$base" ]]; then
    return 1
  fi
  if find_file_ci "$base" "diva2exdata.cpk" >/dev/null 2>&1; then
    echo "$base"
    return 0
  fi
  # Search nested PSP_GAME/USRDIR/media/afs case-insensitively
  local cur="$base" part next d name
  for part in psp_game usrdir media afs; do
    next=""
    shopt -s nullglob
    for d in "$cur"/*; do
      [[ -d "$d" ]] || continue
      name="$(basename "$d")"
      if [[ "$(printf '%s' "$name" | tr '[:upper:]' '[:lower:]')" == "$part" ]]; then
        next="$d"
        break
      fi
    done
    shopt -u nullglob
    if [[ -z "$next" ]]; then
      return 1
    fi
    cur="$next"
  done
  if find_file_ci "$cur" "diva2exdata.cpk" >/dev/null 2>&1; then
    echo "$cur"
    return 0
  fi
  return 1
}

detect_sd_candidates() {
  local root d
  local roots=("/media/${USER:-}" "/run/media/${USER:-}" "/mnt" "/Volumes")
  for root in "${roots[@]}"; do
    [[ -d "$root" ]] || continue
    shopt -s nullglob
    for d in "$root"/*; do
      [[ -d "$d" ]] || continue
      if [[ -d "$d/Nintendo 3DS" || -d "$d/3ds" ]]; then
        echo "$d"
      fi
    done
    shopt -u nullglob
  done
}

echo "=== Project DIVA extend 3DS Installer (Linux/macOS) ==="

# 1. Select SD card path
if [[ -z "$SD_PATH" ]]; then
  candidates=()
  while IFS= read -r line; do
    if [[ -n "$line" ]]; then
      candidates+=("$line")
    fi
  done < <(detect_sd_candidates)
  if [[ ${#candidates[@]} -eq 1 && $ASSUME_YES -eq 1 ]]; then
    SD_PATH="${candidates[0]}"
  elif [[ ${#candidates[@]} -ge 1 ]]; then
    echo "Detected 3DS SD card(s):"
    for i in "${!candidates[@]}"; do
      echo "  [$((i+1))] ${candidates[$i]}"
    done
    if [[ $ASSUME_YES -eq 1 ]]; then
      echo "Error: multiple 3DS SD cards detected; pass --sd <path>." >&2
      exit 1
    fi
    read -r -p "Choose number or enter SD card path [1]: " ans
    if [[ -z "$ans" ]]; then
      SD_PATH="${candidates[0]}"
    elif [[ "$ans" =~ ^[0-9]+$ ]] && (( ans >= 1 && ans <= ${#candidates[@]} )); then
      SD_PATH="${candidates[$((ans-1))]}"
    else
      SD_PATH="$ans"
    fi
  else
    if [[ $ASSUME_YES -eq 1 ]]; then
      echo "Error: no 3DS SD card detected; pass --sd <path>." >&2
      exit 1
    fi
    read -r -p "Enter path to mounted 3DS SD card root: " SD_PATH
  fi
fi

if [[ -z "$SD_PATH" || ! -d "$SD_PATH" ]]; then
  echo "Error: SD card directory not found: '$SD_PATH'" >&2
  exit 1
fi
echo "Target SD: $SD_PATH"

# 2. Select model build
if [[ -z "$MODEL" ]]; then
  if [[ $ASSUME_YES -eq 1 ]]; then
    MODEL="both"
  else
    echo "Select 3DS model build:"
    echo "  [1] Old 3DS / Old 2DS (diva3ds_o3ds.3dsx, GPU_RGBA4)"
    echo "  [2] New 3DS / New 2DS XL (diva3ds.3dsx)"
    echo "  [3] Both (recommended)"
    read -r -p "Choice [3]: " m_ans
    case "${m_ans:-3}" in
      1) MODEL="o3ds" ;;
      2) MODEL="n3ds" ;;
      3) MODEL="both" ;;
      *) echo "Invalid choice: $m_ans" >&2; exit 2 ;;
    esac
  fi
fi

case "$MODEL" in
  o3ds|n3ds|both) ;;
  *) echo "Error: --model must be n3ds, o3ds, or both (got '$MODEL')" >&2; exit 2 ;;
esac

# 3. Copy .3dsx binaries
APP_DIR="$SD_PATH/3ds/diva3ds"
mkdir -p "$APP_DIR"
copy_bin() {
  local fname="$1"
  local src
  if ! src="$(locate_3dsx "$fname")"; then
    echo "Error: cannot find $fname near $SCRIPT_DIR" >&2
    exit 1
  fi
  cp -f "$src" "$APP_DIR/$fname"
  echo "Installed $APP_DIR/$fname"
}

if [[ "$MODEL" == "o3ds" || "$MODEL" == "both" ]]; then
  copy_bin "diva3ds_o3ds.3dsx"
fi
if [[ "$MODEL" == "n3ds" || "$MODEL" == "both" ]]; then
  copy_bin "diva3ds.3dsx"
fi

CIA_SRC=""
for p in "$SCRIPT_DIR/cias/diva3ds.cia" "$SCRIPT_DIR/diva3ds.cia" "$SCRIPT_DIR/../diva3ds.cia"; do
  if [[ -f "$p" ]]; then
    CIA_SRC="$p"
    break
  fi
done
if [[ -n "$CIA_SRC" ]]; then
  mkdir -p "$SD_PATH/cias"
  cp -f "$CIA_SRC" "$SD_PATH/cias/diva3ds.cia"
  echo "Copied CIA to $SD_PATH/cias/diva3ds.cia"
fi

# 4. Copy CPK assets
DST_AFS="$SD_PATH/miku3ds/data/psp_game/usrdir/media/afs"
if [[ $SKIP_CPK -eq 0 ]]; then
  if [[ -z "$AFS_PATH" && ( -f "$SCRIPT_DIR/input/game.iso" || -f "$SCRIPT_DIR/input/english.iso" || -f "$SCRIPT_DIR/input/english.xdelta" ) ]]; then
    python3 "$SCRIPT_DIR/import_iso.py" "$SD_PATH"
  else
  already_ok=1
  for cpk in "${CPK_FILES[@]}"; do
    if [[ ! -s "$DST_AFS/$cpk" ]]; then
      already_ok=0
      break
    fi
  done

  if [[ $already_ok -eq 1 && -z "$AFS_PATH" ]]; then
    echo "All 5 CPK archives already exist in $DST_AFS (skipping copy)."
  else
    if [[ -z "$AFS_PATH" ]]; then
      bundled_afs="$SCRIPT_DIR/miku3ds/data/psp_game/usrdir/media/afs"
      default_afs="$HOME/.local/share/azahar-emu/sdmc/miku3ds/data/psp_game/usrdir/media/afs"
      if [[ -d "$bundled_afs" ]] && resolve_afs_dir "$bundled_afs" >/dev/null 2>&1; then
        AFS_PATH="$bundled_afs"
        echo "Using bundled CPK archives: $AFS_PATH"
      elif [[ -d "$default_afs" ]] && resolve_afs_dir "$default_afs" >/dev/null 2>&1; then
        if [[ $ASSUME_YES -eq 1 ]]; then
          AFS_PATH="$default_afs"
        else
          read -r -p "Path to PSP AFS folder [$default_afs]: " ans_afs
          AFS_PATH="${ans_afs:-$default_afs}"
        fi
      elif [[ $ASSUME_YES -eq 1 ]]; then
        echo "Error: no CPK source provided; pass --afs <path> or --skip-cpk." >&2
        exit 1
      else
        read -r -p "Enter path to PSP AFS folder (or extracted ISO root): " AFS_PATH
      fi
    fi

    if ! RESOLVED_AFS="$(resolve_afs_dir "$AFS_PATH")"; then
      echo "Error: could not find diva2exdata.cpk in '$AFS_PATH' or its PSP_GAME/USRDIR/media/afs subfolder." >&2
      exit 1
    fi

    mkdir -p "$DST_AFS"
    echo "Copying 5 CPK archives from $RESOLVED_AFS ..."
    for cpk in "${CPK_FILES[@]}"; do
      if ! src_cpk="$(find_file_ci "$RESOLVED_AFS" "$cpk")"; then
        echo "Error: missing required archive '$cpk' in '$RESOLVED_AFS'" >&2
        exit 1
      fi
      cp -f "$src_cpk" "$DST_AFS/$cpk"
      if [[ ! -s "$DST_AFS/$cpk" ]]; then
        echo "Error: copied file is empty: $DST_AFS/$cpk" >&2
        exit 1
      fi
      echo "  OK: $cpk"
    done
  fi
  fi
else
  echo "Skipping CPK copy (--skip-cpk)."
fi

# 5. Optional extras & clean test marker
DATA_DIR="$SD_PATH/diva3ds"
mkdir -p "$DATA_DIR"
if [[ -f "$DATA_DIR/m10_test" ]]; then
  rm -f "$DATA_DIR/m10_test"
  echo "Removed autotest marker: $DATA_DIR/m10_test"
fi

if [[ -z "$EXTRAS_DIR" ]]; then
  bundled_extras="$SCRIPT_DIR/diva3ds"
  azahar_extras="$HOME/.local/share/azahar-emu/sdmc/diva3ds"
  if [[ -d "$bundled_extras" ]]; then
    EXTRAS_DIR="$bundled_extras"
  elif [[ -d "$azahar_extras" ]]; then
    EXTRAS_DIR="$azahar_extras"
  fi
fi

if [[ -n "$EXTRAS_DIR" && -d "$EXTRAS_DIR" ]]; then
  for opt in lyrics.bin opening.dvf; do
    if src_opt="$(find_file_ci "$EXTRAS_DIR" "$opt")"; then
      if [[ ! -f "$DATA_DIR/$opt" || "$ASSUME_YES" -eq 1 ]]; then
        cp -f "$src_opt" "$DATA_DIR/$opt"
        echo "Installed optional $DATA_DIR/$opt"
      else
        read -r -p "Overwrite existing $opt? [y/N]: " ow
        ow_lc="$(printf '%s' "$ow" | tr '[:upper:]' '[:lower:]')"
        if [[ "$ow_lc" == "y" || "$ow_lc" == "yes" ]]; then
          cp -f "$src_opt" "$DATA_DIR/$opt"
          echo "Installed optional $DATA_DIR/$opt"
        fi
      fi
    fi
  done
fi

# 6. Verify dspfirm.cdc
if [[ -s "$SD_PATH/3ds/dspfirm.cdc" ]]; then
  echo "OK: Found $SD_PATH/3ds/dspfirm.cdc (DSP audio firmware)."
else
  cat <<'EOF'

[!] WARNING: Missing <SD>/3ds/dspfirm.cdc (required for audio on real 3DS!)
    On your 3DS console:
      1. Press L + Down + SELECT to open the Rosalina menu
      2. Go to "Miscellaneous options" -> "Dump DSP firmware"
      3. Press B to exit Rosalina
EOF
fi

if command -v sync >/dev/null 2>&1; then
  sync
fi

echo ""
echo "Done! Safely eject your SD card and launch from Homebrew Launcher."
echo "Controls: Language JP/EN -> HOME -> OPTIONS -> LANGUAGE | Exit -> SELECT + START"

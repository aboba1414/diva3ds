#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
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

args=("$SD_PATH" --model "$MODEL")
if [[ -n "$AFS_PATH" ]]; then args+=(--afs "$AFS_PATH"); fi
if [[ -n "$EXTRAS_DIR" ]]; then args+=(--extras "$EXTRAS_DIR"); fi
if [[ $SKIP_CPK -eq 1 ]]; then args+=(--skip-cpk); fi
if [[ $ASSUME_YES -eq 1 ]]; then args+=(--yes); fi
exec python3 "$SCRIPT_DIR/import_iso.py" "${args[@]}"

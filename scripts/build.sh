#!/usr/bin/env bash
#
# Headless Efinity build for a Forgix example project (no GUI).
#
# Usage:
#   scripts/build.sh <project_dir>
#
# The project name is the basename of <project_dir>, which must have this
# layout (e.g. examples/blink_led):
#
#   <project_dir>/
#   |-- <name>.xml         Efinity project file
#   |-- <name>_io.isf      pin assignments (Interface Script File)
#   |-- <name>.sdc         timing constraints (optional)
#   |-- rtl/               HDL sources (referenced from <name>.xml)
#   `-- output/            created here: design reports + programming .hex
#
# Steps: gen_peri.py (ISF -> <name>.peri.xml), then efx_run -f compile
#        (synthesis -> interface -> place & route -> bitstream).
#
# Efinity is expected at ~/Applications/efinity/2026.1 (override EFINITY_HOME).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EFINITY_ROOT="${EFINITY_HOME:-$HOME/Applications/efinity/2026.1}"

# --- arguments ------------------------------------------------------------
if [ $# -ne 1 ]; then
  echo "usage: $(basename "$0") <project_dir>" >&2
  exit 2
fi
PROJECT_DIR="$(cd "$1" 2>/dev/null && pwd)" \
  || { echo "ERROR: project dir '$1' not found." >&2; exit 2; }
PROJECT="$(basename "$PROJECT_DIR")"

# --- checks ---------------------------------------------------------------
if [ ! -x "$EFINITY_ROOT/bin/efx_run" ]; then
  echo "ERROR: Efinity not found at '$EFINITY_ROOT'. Set EFINITY_HOME." >&2
  exit 1
fi

XML="$PROJECT_DIR/$PROJECT.xml"
ISF="$PROJECT_DIR/${PROJECT}_io.isf"
for f in "$XML" "$ISF" "$PROJECT_DIR/rtl"; do
  if [ ! -e "$f" ]; then
    echo "ERROR: missing '$f'." >&2
    echo "       <project_dir> must follow the <name>/{<name>.xml,<name>_io.isf,rtl/} layout." >&2
    exit 1
  fi
done

# Device is read from the project XML so the same script works for any part.
DEVICE="$(grep -oE '<efx:device name="[^"]+"' "$XML" | sed -E 's/.*name="([^"]+)".*/\1/' | head -1)"
if [ -z "$DEVICE" ]; then
  echo "ERROR: could not read <efx:device name=...> from $XML." >&2
  exit 1
fi

echo "Project: $PROJECT   Device: $DEVICE"
echo "Dir    : $PROJECT_DIR"

cd "$PROJECT_DIR"

# Load the Efinity environment (EFINITY_HOME, EFXPT_HOME, PATH, ...).
# shellcheck disable=SC1091
source "$EFINITY_ROOT/bin/setup.sh"

# Clean previous run artifacts for a reproducible build.
rm -rf outflow work_syn work_pnr work_pt work_dbg
rm -f "$PROJECT".peri.xml "$PROJECT".peri.*.xml ./*_import_issue.csv import_issue.csv

# 1) Generate the interface (<name>.peri.xml) from the ISF (pin assignments).
"$EFINITY_ROOT/bin/python3" "$SCRIPT_DIR/gen_peri.py" "$PROJECT" "$DEVICE" "$ISF"

# 2) Full flow from the project file: synthesis + interface + pnr + bitstream.
"$EFINITY_ROOT/bin/efx_run" "$XML" -f compile

# 3) Collect deliverables: design reports (.rpt/.csv) and the programming .hex.
OUT="$PROJECT_DIR/output"
mkdir -p "$OUT"
for ext in rpt csv hex; do
  cp -f outflow/*."$ext" "$OUT"/ 2>/dev/null || true
done

echo ""
echo "Build finished. Deliverables in: $OUT"
ls -1 "$OUT"

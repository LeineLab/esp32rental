#!/usr/bin/env bash
# Generate LVGL 8.x Montserrat font C files with extended Latin character range.
#
# Outputs 4 font files to src/fonts/ covering:
#   - Basic Latin (U+0020–U+007E)
#   - Latin-1 Supplement (U+00A0–U+00FF)  ← German umlauts, accents, etc.
#   - Latin Extended-A (U+0100–U+017F)    ← more European letters
#
# Requirements:
#   - Node.js + npm  (tested with Node 18+)
#   - Internet access (first run only — downloads Montserrat TTF)
#
# After running this script:
#   1. Uncomment `-DLVGL_EXT_FONTS` in platformio.ini
#   2. Re-build the firmware

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
OUT_DIR="$PROJECT_DIR/src/fonts"
FONT_FILE="$SCRIPT_DIR/Montserrat-Regular.ttf"

# Character ranges: ASCII + Latin-1 Supplement + Latin Extended-A
RANGE="0x20-0x7E,0xA0-0x17F"

# Font sizes used in ui.cpp
SIZES=(14 20 24 28)

# ── Prerequisites ─────────────────────────────────────────────────────────────

if ! command -v node &> /dev/null; then
    echo "Error: Node.js not found. Install from https://nodejs.org/" >&2
    exit 1
fi

if ! command -v lv_font_conv &> /dev/null; then
    echo "Installing lv_font_conv..."
    npm install -g lv_font_conv
fi

# ── Download font ─────────────────────────────────────────────────────────────

if [ ! -f "$FONT_FILE" ]; then
    echo "Downloading Montserrat-Regular.ttf..."
    curl -fL \
        "https://github.com/JulietaUla/Montserrat/raw/master/fonts/ttf/Montserrat-Regular.ttf" \
        -o "$FONT_FILE"
fi

# ── Generate ──────────────────────────────────────────────────────────────────

mkdir -p "$OUT_DIR"

for SIZE in "${SIZES[@]}"; do
    OUT="$OUT_DIR/montserrat_ext_${SIZE}.c"
    echo "Generating montserrat_ext_${SIZE} (${RANGE})..."
    lv_font_conv \
        --font "$FONT_FILE" \
        --size "$SIZE" \
        --bpp 4 \
        --format lvgl \
        --range "$RANGE" \
        --no-compress \
        --lv-include "lvgl.h" \
        -o "$OUT"
done

echo ""
echo "Done. Font files written to src/fonts/:"
ls -lh "$OUT_DIR/"montserrat_ext_*.c

echo ""
echo "Next step: uncomment  -DLVGL_EXT_FONTS  in platformio.ini and rebuild."

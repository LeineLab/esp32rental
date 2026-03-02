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

# LVGL built-in symbol codepoints (from LVGL scripts/built_in_font/built_in_font_gen.py)
# These come from FontAwesome 5 and are required for LV_SYMBOL_* macros to render.
SYMBOL_FONT="$PROJECT_DIR/.pio/libdeps/esp32dev/lvgl/scripts/built_in_font/FontAwesome5-Solid+Brands+Regular.woff"
SYMBOL_RANGE="61441,61448,61451,61452,61452,61453,61457,61459,61461,61465,61468,61473,61478,61479,61480,61502,61507,61512,61515,61516,61517,61521,61522,61523,61524,61543,61544,61550,61552,61553,61556,61559,61560,61561,61563,61587,61589,61636,61637,61639,61641,61664,61671,61674,61683,61724,61732,61787,61931,62016,62017,62018,62019,62020,62087,62099,62212,62189,62810,63426,63650"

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

if [ ! -f "$SYMBOL_FONT" ]; then
    echo "Error: LVGL symbol font not found at:" >&2
    echo "  $SYMBOL_FONT" >&2
    echo "Run 'pio lib install' or open the project in PlatformIO once to populate .pio/libdeps." >&2
    exit 1
fi

for SIZE in "${SIZES[@]}"; do
    OUT="$OUT_DIR/montserrat_ext_${SIZE}.c"
    echo "Generating montserrat_ext_${SIZE} (Latin + LVGL symbols)..."
    lv_font_conv \
        --font "$FONT_FILE" \
        --size "$SIZE" \
        --bpp 4 \
        --range "$RANGE" \
        --font "$SYMBOL_FONT" \
        --range "$SYMBOL_RANGE" \
        --format lvgl \
        --no-compress \
        --lv-include "lvgl.h" \
        -o "$OUT"
done

echo ""
echo "Done. Font files written to src/fonts/:"
ls -lh "$OUT_DIR/"montserrat_ext_*.c

echo ""
echo "Next step: uncomment  -DLVGL_EXT_FONTS  in platformio.ini and rebuild."

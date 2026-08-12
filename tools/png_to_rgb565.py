import sys
from pathlib import Path

from PIL import Image


PROJECT_ROOT = Path(__file__).resolve().parent.parent
GENERATED_ICON_DIR = PROJECT_ROOT / "src" / "assets" / "icons"

def rgb888_to_rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def make_identifier(name):
    out = []
    for ch in name:
        if ch.isalnum():
            out.append(ch)
        else:
            out.append('_')
    ident = ''.join(out)
    if ident and ident[0].isdigit():
        ident = '_' + ident
    return ident


def convert_image(path, array_name):
    image = Image.open(path).convert("RGBA")
    width, height = image.size
    if hasattr(image, "get_flattened_data"):
        pixels = image.get_flattened_data()
    else:
        # Pillow versions before 12 expose the same data through getdata().
        pixels = image.getdata()

    rgb565 = []
    mask_bytes = []

    current_byte = 0
    bit_index = 0

    for (r, g, b, a) in pixels:
        if a >= 128:
            rgb565.append(rgb888_to_rgb565(r, g, b))
            current_byte |= (1 << (7 - bit_index))
        else:
            rgb565.append(0)

        bit_index += 1
        if bit_index == 8:
            mask_bytes.append(current_byte)
            current_byte = 0
            bit_index = 0

    if bit_index != 0:
        mask_bytes.append(current_byte)

    guard = make_identifier(array_name).upper() + "_H"

    lines = []
    lines.append(f"#ifndef {guard}")
    lines.append(f"#define {guard}")
    lines.append("")
    lines.append("#include <Arduino.h>")
    lines.append("")
    lines.append(f"constexpr uint16_t {array_name}_WIDTH = {width};")
    lines.append(f"constexpr uint16_t {array_name}_HEIGHT = {height};")
    lines.append("")
    lines.append(f"const uint16_t {array_name}[] PROGMEM = {{")

    for i in range(0, len(rgb565), 12):
        chunk = rgb565[i:i+12]
        lines.append("  " + ", ".join(f"0x{value:04X}" for value in chunk) + ",")

    lines.append("};")
    lines.append("")
    lines.append(f"const uint8_t {array_name}_MASK[] PROGMEM = {{")

    for i in range(0, len(mask_bytes), 16):
        chunk = mask_bytes[i:i+16]
        lines.append("  " + ", ".join(f"0x{value:02X}" for value in chunk) + ",")

    lines.append("};")
    lines.append("")
    lines.append(f"#endif // {guard}")

    GENERATED_ICON_DIR.mkdir(parents=True, exist_ok=True)
    output_path = GENERATED_ICON_DIR / f"{array_name}.h"
    output_path.write_text("\n".join(lines) + "\n", encoding="utf-8")

    print(f"Generated {output_path.relative_to(PROJECT_ROOT)}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("Usage: python3 tools/png_to_rgb565.py input.png array_name")
        sys.exit(1)

    convert_image(sys.argv[1], sys.argv[2])

#!/usr/bin/env python3
"""
Generates LVGL 8.3 image assets (from assets/logo.png), Web-UI base64 logo header,
and German 4-bpp anti-aliased LVGL fonts (including ÄÖÜäöüß°·Δ×–•≤≥✓).
"""

import base64
import os
import subprocess
import sys
from PIL import Image

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LOGO_PNG = os.path.join(REPO_ROOT, "assets", "logo.png")
ASSETS_OUT = os.path.join(REPO_ROOT, "firmware", "src", "assets")

FONT_REGULAR = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

UNICODE_RANGE = (
    "0x20-0x7E,"
    "0xB0,0xB7,0xC4,0xD6,0xD7,0xDC,0xDF,0xE4,0xF6,0xFC,"
    "0x0394,0x2013,0x2022,0x2264,0x2265,0x2713"
)


def extract_alpha_mask(png_path: str) -> Image.Image:
    im = Image.open(png_path).convert("RGB")
    w, h = im.size
    mask = Image.new("L", (w, h), 0)
    minx, miny, maxx, maxy = w, h, 0, 0
    for y in range(h):
        for x in range(w):
            r, g, b = im.getpixel((x, y))
            # Exact linear projection between background #033028 (3,48,40)
            # and foreground #BBFF00 (187,255,0)
            t = max(0.0, min(1.0, (r - 3.0) / 184.0))
            a = int(round(t * 255.0))
            mask.putpixel((x, y), a)
            if a > 8:
                minx = min(minx, x)
                miny = min(miny, y)
                maxx = max(maxx, x)
                maxy = max(maxy, y)
    pad = 2
    crop_box = (
        max(0, minx - pad),
        max(0, miny - pad),
        min(w, maxx + pad + 1),
        min(h, maxy + pad + 1),
    )
    return mask.crop(crop_box)


def format_c_array(name: str, img: Image.Image) -> str:
    w, h = img.size
    pixels = list(img.getdata())
    lines = [
        f"static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {name}_map[] = {{"
    ]
    row_size = 16
    for i in range(0, len(pixels), row_size):
        chunk = ", ".join(f"0x{p:02X}" for p in pixels[i : i + row_size])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append(f"const lv_img_dsc_t {name} = {{")
    lines.append("    .header = {")
    lines.append("        .cf = LV_IMG_CF_ALPHA_8BIT,")
    lines.append("        .always_zero = 0,")
    lines.append("        .reserved = 0,")
    lines.append(f"        .w = {w},")
    lines.append(f"        .h = {h},")
    lines.append("    },")
    lines.append(f"    .data_size = sizeof({name}_map),")
    lines.append(f"    .data = {name}_map,")
    lines.append("};")
    return "\n".join(lines)


def generate_logo_assets():
    cropped = extract_alpha_mask(LOGO_PNG)
    cw, ch = cropped.size
    aspect = cw / ch

    # Header icon: height 28px
    h_hdr = 28
    w_hdr = max(1, int(round(h_hdr * aspect)))
    img_hdr = cropped.resize((w_hdr, h_hdr), Image.Resampling.LANCZOS)

    # Splash icon: height 104px
    h_spl = 104
    w_spl = max(1, int(round(h_spl * aspect)))
    img_spl = cropped.resize((w_spl, h_spl), Image.Resampling.LANCZOS)

    h_path = os.path.join(ASSETS_OUT, "bw_logo_assets.h")
    c_path = os.path.join(ASSETS_OUT, "bw_logo_assets.c")

    with open(h_path, "w", encoding="utf-8") as f:
        f.write(
            "#pragma once\n"
            "#include <lvgl.h>\n\n"
            "#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n"
            "LV_IMG_DECLARE(bw_logo_header);\n"
            "LV_IMG_DECLARE(bw_logo_splash);\n\n"
            "#ifdef __cplusplus\n}\n#endif\n"
        )

    with open(c_path, "w", encoding="utf-8") as f:
        f.write(
            "// Auto-generated from assets/logo.png by scripts/generate_assets.py\n"
            "#include \"bw_logo_assets.h\"\n\n"
            "#ifndef LV_ATTRIBUTE_MEM_ALIGN\n"
            "#define LV_ATTRIBUTE_MEM_ALIGN\n"
            "#endif\n\n"
        )
        f.write(format_c_array("bw_logo_header", img_hdr))
        f.write("\n\n")
        f.write(format_c_array("bw_logo_splash", img_spl))
        f.write("\n")

    # Web UI Base64 PNG header
    with open(LOGO_PNG, "rb") as f:
        b64 = base64.b64encode(f.read()).decode("ascii")

    web_h = os.path.join(ASSETS_OUT, "bw_logo_web.h")
    with open(web_h, "w", encoding="utf-8") as f:
        f.write(
            "#pragma once\n"
            "// Auto-generated from assets/logo.png\n"
            f"static const char BW_LOGO_DATA_URI[] = \"data:image/png;base64,{b64}\";\n"
        )

    print(
        f"Generated logos: header={w_hdr}x{h_hdr} ({w_hdr*h_hdr} B), "
        f"splash={w_spl}x{h_spl} ({w_spl*h_spl} B), web_b64={len(b64)} chars"
    )


def generate_fonts():
    specs = [
        ("bw_font_14", FONT_REGULAR, 14),
        ("bw_font_16", FONT_BOLD, 16),
        ("bw_font_20", FONT_BOLD, 20),
        ("bw_font_28", FONT_BOLD, 28),
        ("bw_font_36", FONT_BOLD, 36),
    ]

    for name, ttf, size in specs:
        out_c = os.path.join(ASSETS_OUT, f"{name}.c")
        cmd = [
            "npx",
            "--yes",
            "lv_font_conv",
            "--bpp", "4",
            "--size", str(size),
            "--font", ttf,
            "--range", UNICODE_RANGE,
            "--format", "lvgl",
            "--lv-include", "lvgl.h",
            "--no-compress",
            "-o", out_c,
        ]
        print(f"Generating {name} ({size}px)...")
        subprocess.check_call(cmd)

    fonts_h = os.path.join(ASSETS_OUT, "bw_fonts.h")
    with open(fonts_h, "w", encoding="utf-8") as f:
        f.write("#pragma once\n#include <lvgl.h>\n\n")
        f.write("#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n")
        for name, _, _ in specs:
            f.write(f"LV_FONT_DECLARE({name});\n")
        f.write("\n#ifdef __cplusplus\n}\n#endif\n")
    print("Generated all German LVGL 8.3 fonts.")


def main():
    os.makedirs(ASSETS_OUT, exist_ok=True)
    generate_logo_assets()
    generate_fonts()


if __name__ == "__main__":
    main()

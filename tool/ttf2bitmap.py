# ESP32 Audio Spectrum Analyzer - TTF to BFN1 bitmap font converter
# Copyright (C) 2025  The Project Contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont
import struct
import tkinter as tk
from tkinter import filedialog

RANGES = [
    ("ascii", 0x0020, 0x007E),
    ("latin_1", 0x00A0, 0x00FF),
    ("latin_ext_a", 0x0100, 0x017F),
    ("latin_ext_b", 0x0180, 0x024F),
    ("greek", 0x0370, 0x03FF),
    ("cyrillic", 0x0400, 0x04FF),
    ("general_punct", 0x2000, 0x206F),
    ("letterlike_symbols", 0x2100, 0x214F),
    ("number_forms", 0x2150, 0x218F),
    ("arrows", 0x2190, 0x21FF),
    ("math_operators", 0x2200, 0x22FF),

    ("cjk_symbols", 0x3000, 0x303F),
    ("hiragana", 0x3040, 0x309F),
    ("katakana", 0x30A0, 0x30FF),
    ("hangul_jamo", 0x1100, 0x11FF),
    ("hangul_compat", 0x3130, 0x318F),
    ("bopomofo", 0x3100, 0x312F),

    ("cjk_ext_a", 0x3400, 0x4DBF),
    ("cjk", 0x4E00, 0x9FFF),
    ("hangul_syllables", 0xAC00, 0xD7AF),

    ("half_full", 0xFF00, 0xFFEF),
]

MAGIC = b"BFN1"

# header: magic(4), version(2), px_size(2), ascent(2), descent(2), glyph_count(4), data_offset(4)
HEADER = "<4sHHHHII"

# glyph: cp(4), data_offset(4), size(4), w(2), h(2), stride(2), advance(2), off_x(2), off_y(2)
GLYPH_REC = "<IIIHHHhhh"


def select_fonts():
    root = tk.Tk()
    root.withdraw()
    root.attributes("-topmost", True)

    font_paths = filedialog.askopenfilenames(
        title="选择一个或多个字体文件",
        filetypes=[
            ("Font files", "*.ttf *.otf"),
            ("TrueType Font", "*.ttf"),
            ("OpenType Font", "*.otf"),
            ("All files", "*.*"),
        ],
    )

    root.destroy()

    if not font_paths:
        raise SystemExit("未选择字体文件，已退出")

    return [Path(p) for p in font_paths]


def input_sizes():
    text = input("请输入字号，例如 16 或 12 16 24 或 12,16,24：").strip()

    if not text:
        raise SystemExit("未输入字号，已退出")

    text = text.replace(",", " ")
    sizes = []

    for part in text.split():
        try:
            size = int(part)
        except ValueError:
            raise SystemExit(f"字号无效：{part}")

        if size <= 0:
            raise SystemExit(f"字号必须大于 0：{size}")

        sizes.append(size)

    return sizes


def load_cmap(font_path):
    tt = TTFont(font_path)
    cps = set()

    for table in tt["cmap"].tables:
        if table.isUnicode():
            cps.update(table.cmap.keys())

    tt.close()
    return cps


def wanted_codepoints():
    cps = set()

    for _name, lo, hi in RANGES:
        cps.update(range(lo, hi + 1))

    return cps


def render_glyph(font, cp):
    ch = chr(cp)
    bbox = font.getbbox(ch)

    if not bbox:
        return None

    x0, y0, x1, y1 = bbox
    w, h = x1 - x0, y1 - y0

    if w <= 0 or h <= 0:
        return None

    img = Image.new("1", (w, h), 0)
    ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=1)

    data = img.tobytes()
    stride = (w + 7) // 8
    size = stride * h

    if len(data) != size:
        raise RuntimeError(f"bad stride for U+{cp:04X}: {len(data)} != {size}")

    adv = int(round(font.getlength(ch)))

    if not (-32768 <= x0 <= 32767 and -32768 <= y0 <= 32767):
        raise RuntimeError(f"offset overflow U+{cp:04X}")

    if not (-32768 <= adv <= 32767):
        raise RuntimeError(f"advance overflow U+{cp:04X}")

    return data, (cp, w, h, stride, adv, x0, y0)


def build(font_paths, px_size, out_dir):
    wanted = wanted_codepoints()

    font_infos = []
    for font_path in font_paths:
        cmap = load_cmap(font_path)
        usable_cps = cmap & wanted

        if not usable_cps:
            print(f"跳过：{font_path.name} 没有命中设定的 Unicode 范围")
            continue

        font = ImageFont.truetype(str(font_path), px_size)
        font_infos.append({
            "path": font_path,
            "font": font,
            "cmap": usable_cps,
        })

    if not font_infos:
        raise SystemExit("没有任何字体包含可导出的字符")

    # 重复 Unicode 使用先选择的字体。
    cp_to_font = {}
    cp_to_font_path = {}

    for info in font_infos:
        for cp in info["cmap"]:
            if cp not in cp_to_font:
                cp_to_font[cp] = info["font"]
                cp_to_font_path[cp] = info["path"]

    all_cps = sorted(cp_to_font.keys())

    ascents = []
    descents = []
    for info in font_infos:
        ascent, descent = info["font"].getmetrics()
        ascents.append(ascent)
        descents.append(descent)

    ascent = max(ascents)
    descent = max(descents)

    out_dir.mkdir(parents=True, exist_ok=True)

    if len(font_paths) == 1:
        out_name = f"{font_paths[0].stem}_{px_size}px.bin"
    else:
        out_name = f"merged_{px_size}px.bin"

    bin_path = out_dir / out_name

    glyphs = []
    bitmap_data = bytearray()
    current_data_offset = 0

    used_fonts = {}

    for cp in all_cps:
        font = cp_to_font[cp]
        rendered = render_glyph(font, cp)

        if rendered is None:
            continue

        data, meta = rendered
        cp, w, h, stride, adv, ox, oy = meta
        data_size = len(data)

        glyphs.append((cp, current_data_offset, data_size, w, h, stride, adv, ox, oy))
        bitmap_data.extend(data)
        current_data_offset += data_size

        font_path = cp_to_font_path[cp]
        used_fonts[font_path] = used_fonts.get(font_path, 0) + 1

    header_size = struct.calcsize(HEADER)
    glyph_rec_size = struct.calcsize(GLYPH_REC)
    data_offset_in_file = header_size + (len(glyphs) * glyph_rec_size)

    with bin_path.open("wb") as fbin:
        fbin.write(struct.pack(
            HEADER,
            MAGIC,
            1,
            px_size,
            ascent,
            descent,
            len(glyphs),
            data_offset_in_file,
        ))

        # glyphs 已按 Unicode 排序，这里再 sorted 一次，确保索引顺序稳定。
        for cp, off, sz, w, h, stride, adv, ox, oy in sorted(glyphs):
            fbin.write(struct.pack(GLYPH_REC, cp, off, sz, w, h, stride, adv, ox, oy))

        fbin.write(bitmap_data)

    print(f"{px_size}px: {len(glyphs)} glyphs -> {bin_path}")
    print("字体使用统计：")
    for font_path, count in used_fonts.items():
        print(f"  {font_path.name}: {count}")


def main():
    font_paths = select_fonts()
    sizes = input_sizes()
    out_dir = Path("bitmap_font")

    print("已选择字体，重复 Unicode 会优先使用排在前面的字体：")
    for i, font_path in enumerate(font_paths, 1):
        print(f"  {i}. {font_path}")

    for size in sizes:
        build(font_paths, size, out_dir)


if __name__ == "__main__":
    main()
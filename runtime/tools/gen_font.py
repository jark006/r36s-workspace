#!/usr/bin/env python3
"""Rasterize a bitmap UI font atlas for R36S games.

The generated R36F file is consumed by the runtime font parser. By default,
ASCII and CJK both come from the workspace's Go Noto Kurrent-Regular font.
Games ship its original TTF and SIL OFL license alongside the bitmap atlas.
Explicit font arguments can reproduce historical diagnostic atlases.

File layout (little endian):

  header, 40 bytes
    char[4]  magic "R36F"
    u16      version (1)
    u16      flags (0)
    u16      atlas_width
    u16      atlas_height
    u16      line_height
    u16      baseline          (distance from line top to baseline)
    u16      glyph_count
    u16      reserved (0)
    u32      bitmap_offset
    u32      bitmap_size
    u32      glyph_offset
    u32      glyph_size
    u32      reserved (0)

  glyph records, 20 bytes each, sorted by codepoint
    u32      codepoint
    u16      x, y, w, h        (atlas tile, includes 1 px padding)
    i16      bearing_x, bearing_y   (tile origin relative to pen baseline)
    u16      advance
    u16      reserved (0)

  bitmap: atlas_width * atlas_height RGBA bytes, white RGB, coverage in A.
          Pixels (0,0)..(3,3) are opaque white, used for solid quads.
"""

import argparse
from pathlib import Path
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

HEADER_SIZE = 40
GLYPH_SIZE = 20
MAGIC = b"R36F"
VERSION = 1
PAD = 1
GAP = 1
WHITE_SIZE = 4
HEIGHT_LIMIT = 1024
DEFAULT_FONT = Path(__file__).resolve().parents[1] / "assets/fonts/GoNotoKurrent-Regular.ttf"


def rasterize(font, character):
    try:
        bbox = font.getbbox(character, anchor="ls")
    except (ValueError, OSError):
        bbox = None
    if bbox is None:
        return None
    x0, y0, x1, y1 = bbox
    width = x1 - x0
    height = y1 - y0
    if width <= 0 or height <= 0:
        return None
    tile = Image.new("L", (width + PAD * 2, height + PAD * 2), 0)
    draw = ImageDraw.Draw(tile)
    draw.text((PAD - x0, PAD - y0), character, font=font, fill=255, anchor="ls")
    return tile, x0 - PAD, y0 - PAD


def pack(items, width):
    """Shelf-pack (width, height) pairs. Returns placements and atlas height."""
    placements = []
    x = 0
    y = WHITE_SIZE
    shelf_height = 0
    for width_item, height_item in items:
        if width_item > width:
            return None
        if x + width_item > width:
            x = 0
            y += shelf_height + GAP
            shelf_height = 0
        if y + height_item > HEIGHT_LIMIT:
            return None
        placements.append((x, y))
        x += width_item + GAP
        shelf_height = max(shelf_height, height_item)
    return placements, y + shelf_height


def build_atlas(glyphs, width):
    sizes = [(glyph["tile"].width, glyph["tile"].height) for glyph in glyphs]
    packed = pack(sizes, width)
    if packed is None:
        return None
    placements, height = packed
    atlas = Image.new("RGBA", (width, max(height, WHITE_SIZE)), (0, 0, 0, 0))
    atlas.paste((255, 255, 255, 255), (0, 0, WHITE_SIZE, WHITE_SIZE))
    for glyph, (x, y) in zip(glyphs, placements):
        atlas.paste((255, 255, 255, 255), (x, y), glyph["tile"])
        glyph["x"] = x
        glyph["y"] = y
    return atlas


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default="assets/font.bin")
    parser.add_argument("--ascii-font",
                        default=str(DEFAULT_FONT))
    parser.add_argument("--ascii-size", type=int, default=14)
    parser.add_argument("--cjk-font",
                        default=str(DEFAULT_FONT))
    parser.add_argument("--cjk-index", type=int, default=0, help="face index in the CJK font collection")
    parser.add_argument("--cjk-size", type=int, default=16)
    parser.add_argument("--cjk-chars",
                        default="中文位图字体像素血量得分关卡暂停确认返回按键摇杆音效存档掌机"
                                "模板项目游戏按开始时间继续结束重来纪录最高分秒移动收集"
                                "方块上下左右水晶猎手躲避敌人生命退出新标题"
                                "星舰突击射波次×，。、：·")
    parser.add_argument("--atlas-width", type=int, default=256)
    args = parser.parse_args()

    ascii_font = ImageFont.truetype(args.ascii_font, args.ascii_size)
    cjk_font = ImageFont.truetype(args.cjk_font, args.cjk_size, index=args.cjk_index)

    glyphs = []
    seen = set()

    def add(font, character):
        codepoint = ord(character)
        if codepoint in seen:
            return None
        seen.add(codepoint)
        raster = rasterize(font, character)
        tile = None
        bearing_x = 0
        bearing_y = 0
        if raster is not None:
            tile, bearing_x, bearing_y = raster
        if tile is None:
            tile = Image.new("L", (0, 0), 0)
        advance = int(round(font.getlength(character)))
        glyph = {
            "codepoint": codepoint,
            "tile": tile,
            "bearing_x": bearing_x,
            "bearing_y": bearing_y,
            "advance": advance,
        }
        glyphs.append(glyph)
        return glyph

    for codepoint in range(32, 127):
        add(ascii_font, chr(codepoint))

    missing = []
    for character in args.cjk_chars:
        if ord(character) < 128:
            continue
        glyph = add(cjk_font, character)
        if glyph is not None and glyph["tile"].width == 0:
            missing.append(character)

    ascii_ascent = ascii_font.getmetrics()[0]
    ascii_descent = ascii_font.getmetrics()[1]
    cjk_ascent = cjk_font.getmetrics()[0]
    cjk_descent = cjk_font.getmetrics()[1]
    baseline = max(ascii_ascent, cjk_ascent)
    line_height = max(ascii_ascent + ascii_descent, cjk_ascent + cjk_descent)

    glyphs.sort(key=lambda glyph: glyph["codepoint"])
    atlas = None
    width = args.atlas_width
    while atlas is None and width <= HEIGHT_LIMIT:
        atlas = build_atlas(glyphs, width)
        if atlas is None:
            width *= 2
    if atlas is None:
        sys.exit("font atlas does not fit")

    if atlas.width > 0xFFFF or atlas.height > 0xFFFF:
        sys.exit("font atlas is too large for the u16 header fields")

    bitmap = atlas.tobytes()
    glyph_offset = HEADER_SIZE
    glyph_size = len(glyphs) * GLYPH_SIZE
    bitmap_offset = glyph_offset + glyph_size

    header = bytearray()
    header += struct.pack("<4sHHHHHHHH", MAGIC, VERSION, 0,
                          atlas.width, atlas.height, line_height, baseline,
                          len(glyphs), 0)
    header += struct.pack("<IIIII", bitmap_offset, len(bitmap),
                          glyph_offset, glyph_size, 0)
    assert len(header) == HEADER_SIZE

    records = bytearray()
    for glyph in glyphs:
        tile = glyph["tile"]
        records += struct.pack("<IHHHHhhHH", glyph["codepoint"],
                               glyph["x"], glyph["y"], tile.width, tile.height,
                               glyph["bearing_x"], glyph["bearing_y"],
                               glyph["advance"], 0)

    with open(args.out, "wb") as output:
        output.write(header)
        output.write(records)
        output.write(bitmap)

    if missing:
        print("warning: no bitmap for: %s" % "".join(missing), file=sys.stderr)
    print("wrote %s: %d glyphs, atlas %dx%d, %d bytes"
          % (args.out, len(glyphs), atlas.width, atlas.height,
             HEADER_SIZE + glyph_size + len(bitmap)))


if __name__ == "__main__":
    main()

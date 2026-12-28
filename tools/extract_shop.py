#!/usr/bin/env python3
"""Extract authentic NPJH-50465 shop/module/room/item tables from diva.elf."""
import os
import struct
import sys

ELF_PATH = sys.argv[1] if len(sys.argv) > 1 else "diva.elf"
OUT_PATH = sys.argv[2] if len(sys.argv) > 2 else "src/game/shop_data.h"

elf = open(ELF_PATH, "rb").read()

def off(v):
    return v + 0x1000

def u8(v):
    return elf[off(v)]

def u32(v):
    return struct.unpack_from("<I", elf, off(v))[0]

def i32(v):
    return struct.unpack_from("<i", elf, off(v))[0]

def raw_cstr(v):
    if v == 0:
        return b""
    o = off(v)
    e = elf.index(b"\x00", o)
    s = elf[o:e].decode("cp932", "replace")
    s = s.replace("\t1", "").replace("\t", " ").replace("メモリースティック", "SDカード")
    return s.encode("cp932", "replace")

def c_bytes(b):
    out = ['"']
    for x in b:
        if x == 0x22:
            out.append('\\"')
        elif x == 0x5C:
            out.append('\\\\')
        elif 0x20 <= x <= 0x7E:
            out.append(chr(x))
        else:
            out.append(f'\\{x:03o}')
    out.append('"')
    return "".join(out)

def c_jp(s):
    return c_bytes(s.encode("cp932", "replace"))

counts = [41, 65, 72, 5, 9, 28, 80, 17, 13, 17, 13, 14, 4, 4, 5]
sc_cat = [2, 2, 2, 3, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0]

# Character metadata (9 chars)
chars_jp = ["初音ミク", "鏡音リン", "鏡音レン", "巡音ルカ", "カイト",
            "メイコ", "亞北ネル", "弱音ハク", "咲音メイコ"]
chars_en = ["MIKU", "RIN", "LEN", "LUKA", "KAITO", "MEIKO", "NERU", "HAKU", "SAKINE"]
char_ranges = [(0, 80), (80, 17), (97, 13), (110, 17), (127, 13),
               (140, 14), (154, 4), (158, 4), (162, 5)]

# Rooms (9 rooms)
room_addrs = [0x3eb764, 0x3eb770, 0x3eb77c, 0x3eb788, 0x3eb794,
              0x3eb7a4, 0x3eb7b4, 0x3eb7c0, 0x3eb7cc]
room_names = [raw_cstr(a) for a in room_addrs]
room_names_en = ["MIKU ROOM", "RIN ROOM", "LEN ROOM", "LUKA ROOM", "KAITO ROOM",
                 "MEIKO ROOM", "NERU ROOM", "HAKU ROOM", "SAKINE ROOM"]
room_prices = [0] + [10000] * 8
room_unlock_song = [-1, 4, 22, 11, 26, 27, 10, 14, 5]

# Help/Challenge items (5 items)
help_names_jp = [
    "【HELP】プレイアシスト",
    "【HELP】コンボガード",
    "【HELP】リカバリー",
    "【CHALLENGE】COOL&FINE",
    "【CHALLENGE】サバイバル",
]
help_names_en = [
    "HELP: PLAY ASSIST",
    "HELP: COMBO GUARD",
    "HELP: RECOVERY",
    "CHALLENGE: COOL&FINE",
    "CHALLENGE: SURVIVAL",
]
help_prices = [1000, 1500, 2000, 3000, 5000]

# Module names & prices (167)
mod_names = [raw_cstr(u32(0x42c9f8 + i * 4)) for i in range(167)]
mod_prices = [i32(0x3ed63c + i * 4) for i in range(167)]
mod_order = []
mod_order += [u32(0x3ee29c + i * 4) for i in range(80)]
mod_order += [u32(0x3ee3dc + i * 4) for i in range(17)]
mod_order += [u32(0x3ee420 + i * 4) for i in range(13)]
mod_order += [u32(0x3ee454 + i * 4) for i in range(17)]
mod_order += [u32(0x3ee498 + i * 4) for i in range(13)]
mod_order += [u32(0x3ee4cc + i * 4) for i in range(14)]
mod_order += [154, 157, 155, 156]
mod_order += [158, 161, 159, 160]
mod_order += [162, 165, 163, 166, 164]
assert len(mod_order) == 167

# Room themes (28)
theme_names = [raw_cstr(u32(0x42cc94 + i * 4)) for i in range(28)]
theme_prices = [i32(0x3ed8d8 + i * 4) for i in range(28)]
theme_order = [u32(0x3ee628 + i * 4) for i in range(28)]

# Room items: floor (41), shelf (65), wall (72)
floor_names = [raw_cstr(u32(0x42cd04 + i * 4)) for i in range(41)]
floor_prices = [i32(0x3ed948 + i * 4) for i in range(41)]
floor_order = [u32(0x3ee698 + i * 4) for i in range(41)]

shelf_names = [raw_cstr(u32(0x42cda8 + i * 4)) for i in range(65)]
shelf_prices = [i32(0x3ed9ec + i * 4) for i in range(65)]
shelf_order = [u32(0x3ee73c + i * 4) for i in range(65)]

wall_names = [raw_cstr(u32(0x42ceac + i * 4)) for i in range(72)]
wall_prices = [i32(0x3edaf0 + i * 4) for i in range(72)]
wall_order = [u32(0x3ee840 + i * 4) for i in range(72)]

# Preview atlas/frame lookup (15 subcategories)
prev_atlas = [[u8(0x42e970 + sc * 160 + i * 2) for i in range(cnt)]
              for sc, cnt in enumerate(counts)]
prev_frame = [[u8(0x42e970 + sc * 160 + i * 2 + 1) for i in range(cnt)]
              for sc, cnt in enumerate(counts)]

# Subcategory descriptions (3 CP932 lines per item)
sc_descs = []
for sc, cnt in enumerate(counts):
    items = []
    for i in range(cnt):
        lines = [raw_cstr(u32(0x42f2d0 + (sc * 80 + i) * 12 + k * 4)) for k in range(3)]
        items.append(lines)
    sc_descs.append(items)

# Validate order tables are permutations of 0..n-1 (or char ranges)
assert sorted(floor_order) == list(range(41))
assert sorted(shelf_order) == list(range(65))
assert sorted(wall_order) == list(range(72))
assert sorted(theme_order) == list(range(28))
assert sorted(mod_order) == list(range(167))

# Build shop order tables (filtered to price > 0)
sc_shop_orders = []
sc_all_names = [floor_names, shelf_names, wall_names,
                [s.encode("cp932") for s in help_names_jp],
                room_names, theme_names]
sc_all_prices = [floor_prices, shelf_prices, wall_prices,
                 help_prices, room_prices, theme_prices]
sc_all_orders = [floor_order, shelf_order, wall_order,
                 list(range(5)), list(range(9)), theme_order]

# Append module subcats 6..14
off_m = 0
for ch in range(9):
    st, n = char_ranges[ch]
    sc_all_names.append(mod_names[st:st + n])
    sc_all_prices.append(mod_prices[st:st + n])
    sc_all_orders.append([x - st for x in mod_order[off_m:off_m + n]])
    off_m += n

for sc in range(15):
    sc_shop_orders.append([i for i in sc_all_orders[sc] if sc_all_prices[sc][i] > 0])

lines = []
lines.append("/* Auto-generated by tools/extract_shop.py from diva.elf. Do not edit. */")
lines.append("#pragma once")
lines.append("#include <stdint.h>")
lines.append("")
lines.append("enum {")
lines.append("  SHOP_CHARS = 9,")
lines.append("  SHOP_ROOMS = 9,")
lines.append("  SHOP_THEMES = 28,")
lines.append("  SHOP_MODS = 167,")
lines.append("  SHOP_FLOOR = 41,")
lines.append("  SHOP_SHELF = 65,")
lines.append("  SHOP_WALL = 72,")
lines.append("  SHOP_HELP = 5,")
lines.append("  SHOP_SUBCATS = 15,")
lines.append("  SHOP_CATS = 4")
lines.append("};")
lines.append("")
lines.append("static const uint8_t shop_sc_cat[15] = {2,2,2,3,1,1,0,0,0,0,0,0,0,0,0};")
lines.append("static const uint8_t shop_sc_raw_cnt[15] = {41,65,72,5,9,28,80,17,13,17,13,14,4,4,5};")
lines.append("static const uint8_t shop_cat_sc_start[4] = {6, 4, 0, 3};")
lines.append("static const uint8_t shop_cat_sc_cnt[4] = {9, 2, 3, 1};")
lines.append("")
lines.append("static const char *const shop_char_jp[9] = {")
lines.append("  " + ", ".join(c_jp(s) for s in chars_jp))
lines.append("};")
lines.append("static const char *const shop_char_en[9] = {")
lines.append("  " + ", ".join(f'"{s}"' for s in chars_en))
lines.append("};")
lines.append("static const uint8_t shop_char_start[9] = {" + ",".join(str(a) for a, _ in char_ranges) + "};")
lines.append("static const uint8_t shop_char_cnt[9] = {" + ",".join(str(b) for _, b in char_ranges) + "};")
lines.append("")
lines.append("static const char *const shop_room_jp[9] = {")
lines.append("  " + ", ".join(c_bytes(b) for b in room_names))
lines.append("};")
lines.append("static const char *const shop_room_en[9] = {")
lines.append("  " + ", ".join(f'"{s}"' for s in room_names_en))
lines.append("};")
lines.append("static const int8_t shop_room_unlock_song[9] = {" + ",".join(str(x) for x in room_unlock_song) + "};")
lines.append("static const int32_t shop_room_price[9] = {" + ",".join(str(x) for x in room_prices) + "};")
lines.append("")
lines.append("static const char *const shop_help_jp[5] = {")
for s in help_names_jp:
    lines.append("  " + c_jp(s) + ",")
lines.append("};")
lines.append("static const char *const shop_help_en[5] = {")
for s in help_names_en:
    lines.append(f'  "{s}",')
lines.append("};")
lines.append("static const int32_t shop_help_price[5] = {" + ",".join(str(x) for x in help_prices) + "};")
lines.append("")

def emit_arr(name, typ, vals, per_line=16):
    lines.append(f"static const {typ} {name}[{len(vals)}] = {{")
    for i in range(0, len(vals), per_line):
        lines.append("  " + ",".join(str(x) for x in vals[i:i + per_line]) + ",")
    lines.append("};")

def emit_str_arr(name, bvals):
    lines.append(f"static const char *const {name}[{len(bvals)}] = {{")
    for i in range(0, len(bvals), 4):
        lines.append("  " + ", ".join(c_bytes(b) for b in bvals[i:i + 4]) + ",")
    lines.append("};")

emit_str_arr("shop_mod_name", mod_names)
emit_arr("shop_mod_price", "int32_t", mod_prices, 12)
emit_arr("shop_mod_order", "uint8_t", mod_order, 20)

emit_str_arr("shop_theme_name", theme_names)
emit_arr("shop_theme_price", "int32_t", theme_prices, 10)
emit_arr("shop_theme_order", "uint8_t", theme_order, 14)

emit_str_arr("shop_floor_name", floor_names)
emit_arr("shop_floor_price", "int32_t", floor_prices, 12)
emit_arr("shop_floor_order", "uint8_t", floor_order, 16)

emit_str_arr("shop_shelf_name", shelf_names)
emit_arr("shop_shelf_price", "int32_t", shelf_prices, 12)
emit_arr("shop_shelf_order", "uint8_t", shelf_order, 16)

emit_str_arr("shop_wall_name", wall_names)
emit_arr("shop_wall_price", "int32_t", wall_prices, 12)
emit_arr("shop_wall_order", "uint8_t", wall_order, 16)

# Pack shop filtered orders
flat_shop_ord = []
shop_ord_off = []
shop_ord_cnt = []
for sc in range(15):
    shop_ord_off.append(len(flat_shop_ord))
    shop_ord_cnt.append(len(sc_shop_orders[sc]))
    flat_shop_ord.extend(sc_shop_orders[sc])
emit_arr("shop_ord_off", "uint16_t", shop_ord_off, 15)
emit_arr("shop_ord_cnt", "uint8_t", shop_ord_cnt, 15)
emit_arr("shop_ord_flat", "uint8_t", flat_shop_ord, 24)

# Pack preview atlas/frame (flat by sc)
flat_pa, flat_pf, sc_off = [], [], []
for sc in range(15):
    sc_off.append(len(flat_pa))
    flat_pa.extend(prev_atlas[sc])
    flat_pf.extend(prev_frame[sc])
emit_arr("shop_item_off", "uint16_t", sc_off, 15)
emit_arr("shop_prev_atlas", "uint8_t", flat_pa, 24)
emit_arr("shop_prev_frame", "uint8_t", flat_pf, 24)

# Pack descriptions (deduplicated string pool for minimal .rodata on Old 3DS)
pool = {b"": 0}
pool_list = [b""]
flat_desc_idx = []
for sc in range(15):
    for i in range(counts[sc]):
        for k in range(3):
            b = sc_descs[sc][i][k]
            if b not in pool:
                pool[b] = len(pool_list)
                pool_list.append(b)
            flat_desc_idx.append(pool[b])

lines.append(f"static const char *const shop_desc_pool[{len(pool_list)}] = {{")
for i in range(0, len(pool_list), 4):
    lines.append("  " + ", ".join(c_bytes(b) for b in pool_list[i:i + 4]) + ",")
lines.append("};")
emit_arr("shop_desc_idx", "uint16_t", flat_desc_idx, 20)

# Compact inline accessors
lines.append("""
static inline int shop_sc_count(int sc) {
  return (sc >= 0 && sc < SHOP_SUBCATS) ? (int)shop_ord_cnt[sc] : 0;
}
static inline int shop_sc_item_id(int sc, int row) {
  if (sc < 0 || sc >= SHOP_SUBCATS || row < 0 || row >= (int)shop_ord_cnt[sc])
    return 0;
  return (int)shop_ord_flat[shop_ord_off[sc] + row];
}
static inline const char *shop_item_name(int sc, int id) {
  if (sc == 0 && id >= 0 && id < SHOP_FLOOR) return shop_floor_name[id];
  if (sc == 1 && id >= 0 && id < SHOP_SHELF) return shop_shelf_name[id];
  if (sc == 2 && id >= 0 && id < SHOP_WALL) return shop_wall_name[id];
  if (sc == 3 && id >= 0 && id < SHOP_HELP) return shop_help_jp[id];
  if (sc == 4 && id >= 0 && id < SHOP_ROOMS) return shop_room_jp[id];
  if (sc == 5 && id >= 0 && id < SHOP_THEMES) return shop_theme_name[id];
  if (sc >= 6 && sc < 15) {
    int ch = sc - 6;
    if (id >= 0 && id < (int)shop_char_cnt[ch])
      return shop_mod_name[shop_char_start[ch] + id];
  }
  return "";
}
static inline int shop_item_price(int sc, int id) {
  if (sc == 0 && id >= 0 && id < SHOP_FLOOR) return shop_floor_price[id];
  if (sc == 1 && id >= 0 && id < SHOP_SHELF) return shop_shelf_price[id];
  if (sc == 2 && id >= 0 && id < SHOP_WALL) return shop_wall_price[id];
  if (sc == 3 && id >= 0 && id < SHOP_HELP) return shop_help_price[id];
  if (sc == 4 && id >= 0 && id < SHOP_ROOMS) return shop_room_price[id];
  if (sc == 5 && id >= 0 && id < SHOP_THEMES) return shop_theme_price[id];
  if (sc >= 6 && sc < 15) {
    int ch = sc - 6;
    if (id >= 0 && id < (int)shop_char_cnt[ch])
      return shop_mod_price[shop_char_start[ch] + id];
  }
  return 0;
}
static inline void shop_item_preview(int sc, int id, uint8_t *atlas, uint8_t *frame) {
  if (sc >= 0 && sc < SHOP_SUBCATS && id >= 0 && id < (int)shop_sc_raw_cnt[sc]) {
    unsigned idx = shop_item_off[sc] + (unsigned)id;
    if (atlas) *atlas = shop_prev_atlas[idx];
    if (frame) *frame = shop_prev_frame[idx];
  } else {
    if (atlas) *atlas = 2;
    if (frame) *frame = 7;
  }
}
static inline const char *shop_item_desc(int sc, int id, int line) {
  if (sc < 0 || sc >= SHOP_SUBCATS || id < 0 || id >= (int)shop_sc_raw_cnt[sc] ||
      line < 0 || line >= 3)
    return "";
  unsigned idx = (shop_item_off[sc] + (unsigned)id) * 3u + (unsigned)line;
  return shop_desc_pool[shop_desc_idx[idx]];
}
""")

os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
with open(OUT_PATH, "w", encoding="ascii") as f:
    f.write("\n".join(lines) + "\n")

total_shop = sum(len(x) for x in sc_shop_orders)
print(f"Generated {OUT_PATH}: total_shop={total_shop} desc_pool={len(pool_list)} bytes={os.path.getsize(OUT_PATH)}")

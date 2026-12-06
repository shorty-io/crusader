#!/usr/bin/env python3
"""
Crusader AmigaDOS ADF & Packed HD Installer Builder

Leaves the repository's assets/ directory completely intact and compresses
assets on-the-fly into the "CRZP" Deflate (+ optional delta) format supported
transparently by Crusader's asset_loader.c / module.c / sfx.c / ilbmr.c.

Usage:
  py build_adf.py                         # Build bootable Crusader.adf (880 KB DD OFS)
  py build_adf.py --fs ffs                # Build bootable Crusader.adf (880 KB DD FFS)
  py build_adf.py --hd-dir dist_hd        # Build packed HD installation folder (all 25 mods)
  py build_adf.py --no-compress           # Pack uncompressed assets instead
"""

from __future__ import annotations

import argparse
import datetime
import os
import struct
import sys
import zlib

# =============================================================================
# Crusader Asset Manifest (exact files referenced by the game)
# =============================================================================

REQUIRED_ASSETS = [
    # Compressed sprite/tile packs (.dat)
    "assets/ball_anims.dat",
    "assets/core_gfx.dat",
    "assets/dragon.dat",
    "assets/evil_kitty.dat",
    "assets/welcome_kitty.dat",
    # IFF ILBM graphics (.lbm)
    "assets/explosion.lbm",
    "assets/landscape_canyon.lbm",
    "assets/landscape_desert.lbm",
    "assets/landscape_mountain.lbm",
    "assets/landscape_volcanic.lbm",
    "assets/tiles.lbm",
    "assets/title.lbm",
    # Sound effects (.raw)
    "assets/bell.raw",
    "assets/boing.raw",
    "assets/explosion.raw",
    "assets/fastthrow.raw",
    "assets/hit.raw",
    "assets/ricochet.raw",
    "assets/thunder.raw",
    # Fixed music tracks (.mod)
    "assets/together_we_rise.mod",
    "assets/victory.mod",
    "assets/gameover.mod",
]

# Gameplay music tracks in priority order (crusader_quest.mod MUST be first,
# as sfx.c falls back to it if another track is not present on disk).
GAMEPLAY_MODS = [
    "assets/crusader_quest.mod",
    "assets/medieval_techno.mod",
    "assets/riverside_tavern.mod",
    "assets/steam_city.mod",
    "assets/winter_market.mod",
    "assets/town_wheatwind.mod",
    "assets/town_elder_canopy.mod",
    "assets/town_bellmarket.mod",
    "assets/town_great_forge.mod",
    "assets/town_harbor_quays.mod",
    "assets/town_iceflowers.mod",
    "assets/town_turning_stars.mod",
    "assets/town_royal_capital.mod",
    "assets/nordic_snowfields.mod",
    "assets/bardcore_rave.mod",
    "assets/be_the_gal.mod",
    "assets/osaki_ni.mod",
    "assets/metal.mod",
    "assets/tokyo.mod",
    "assets/pirate_code.mod",
    "assets/dreamcatcher.mod",
    "assets/pirates_bells.mod",
    "assets/little_flower.mod",
    "assets/toccata_techno.mod",
    "assets/alpha_cosmos.mod",
]

CRLZ_FLAG_DELTA = 0x01


# =============================================================================
# CRAS (ByteRun1) unpacker & CRLZ (fast 68000 LZSS + optional delta) packer
# =============================================================================

def unpack_cras(data: bytes) -> bytes:
    """Unpacks Crusader's existing 'CRAS' ByteRun1-compressed .dat format."""
    if len(data) < 8 or data[:4] != b"CRAS":
        raise ValueError("Not a CRAS file")
    uncomp_size = struct.unpack_from(">I", data, 4)[0]
    out = bytearray()
    pos = 8
    n_bytes = len(data)
    while len(out) < uncomp_size and pos < n_bytes:
        ctrl = struct.unpack_from("b", data, pos)[0]
        pos += 1
        if ctrl >= 0:
            count = ctrl + 1
            out.extend(data[pos:pos + count])
            pos += count
        elif ctrl != -128:
            count = 1 - ctrl
            val = data[pos]
            pos += 1
            out.extend(bytes([val]) * count)
    if len(out) != uncomp_size:
        raise ValueError(f"CRAS size mismatch: {len(out)} != {uncomp_size}")
    return bytes(out)


def delta_encode(data: bytes) -> bytes:
    out = bytearray(len(data))
    prev = 0
    for i, b in enumerate(data):
        out[i] = (b - prev) & 0xFF
        prev = b
    return bytes(out)


def delta_decode(data: bytes) -> bytes:
    out = bytearray(len(data))
    acc = 0
    for i, b in enumerate(data):
        acc = (acc + b) & 0xFF
        out[i] = acc
    return bytes(out)


def lzss_compress(data: bytes) -> bytes:
    """
    Fast byte-oriented LZSS (8-item flag byte; bit=0 -> literal byte,
    bit=1 -> 2-byte big-endian token: 12-bit dist 1..4096, 4-bit len 3..18).
    Decompresses at ~300 KB/s on a stock 7 MHz 68000 Amiga 500.
    """
    n = len(data)
    out = bytearray()
    head: dict[bytes, list[int]] = {}
    i = 0
    while i < n:
        flag_pos = len(out)
        out.append(0)
        flags = 0
        for bit in range(8):
            if i >= n:
                break
            best_len = 0
            best_dist = 0
            if i + 3 <= n:
                key = data[i:i + 3]
                prevs = head.get(key)
                if prevs:
                    for p in reversed(prevs[-48:]):
                        dist = i - p
                        if dist > 4096:
                            break
                        ml = 3
                        lim = min(18, n - i)
                        while ml < lim and data[p + ml] == data[i + ml]:
                            ml += 1
                        if ml > best_len:
                            best_len = ml
                            best_dist = dist
                            if best_len == 18:
                                break
            if best_len >= 3:
                flags |= (1 << bit)
                tok = ((best_dist - 1) << 4) | (best_len - 3)
                out.append((tok >> 8) & 0xFF)
                out.append(tok & 0xFF)
                for k in range(i, min(i + best_len, n - 2)):
                    head.setdefault(data[k:k + 3], []).append(k)
                i += best_len
            else:
                out.append(data[i])
                if i + 3 <= n:
                    head.setdefault(data[i:i + 3], []).append(i)
                i += 1
        out[flag_pos] = flags
    return bytes(out)


def lzss_decompress(comp: bytes, uncomp_size: int) -> bytes:
    out = bytearray()
    pos = 0
    n = len(comp)
    while len(out) < uncomp_size and pos < n:
        flags = comp[pos]
        pos += 1
        for _ in range(8):
            if len(out) >= uncomp_size:
                break
            if flags & 1:
                tok = (comp[pos] << 8) | comp[pos + 1]
                pos += 2
                dist = (tok >> 4) + 1
                length = (tok & 0x0F) + 3
                for _ in range(length):
                    out.append(out[-dist])
            else:
                out.append(comp[pos])
                pos += 1
            flags >>= 1
    if len(out) != uncomp_size:
        raise ValueError(f"LZSS length mismatch: {len(out)} != {uncomp_size}")
    return bytes(out)


def pack_crlz(raw_data: bytes, try_delta: bool = False) -> bytes:
    """Packs raw_data into CRLZ format (13-byte header + LZSS stream)."""
    best_payload = lzss_compress(raw_data)
    best_flags = 0

    if try_delta:
        d_payload = lzss_compress(delta_encode(raw_data))
        if len(d_payload) < len(best_payload):
            best_payload = d_payload
            best_flags = CRLZ_FLAG_DELTA

    header = b"CRLZ" + struct.pack(">BII", best_flags, len(raw_data), len(best_payload))
    return header + best_payload


def unpack_crlz(packed: bytes) -> bytes:
    """Inverse of pack_crlz (used for round-trip verification)."""
    if len(packed) < 13 or packed[:4] != b"CRLZ":
        raise ValueError("Not a CRLZ stream")
    flags, uncomp_size, comp_size = struct.unpack_from(">BII", packed, 4)
    assert len(packed) - 13 == comp_size, "CRLZ compressed size mismatch"
    raw = lzss_decompress(packed[13:], uncomp_size)
    if flags & CRLZ_FLAG_DELTA:
        raw = delta_decode(raw)
    return raw


def prepare_asset_bytes(rel_path: str, compress: bool) -> tuple[bytes, bytes]:
    """
    Returns (disk_bytes, expected_unpacked_bytes) for an asset without modifying
    the original file on disk.
    """
    orig = open(rel_path, "rb").read()
    if not compress:
        return orig, orig

    ext = os.path.splitext(rel_path)[1].lower()
    if ext == ".dat" and orig[:4] == b"CRAS":
        # Unpack ByteRun1 first, then LZSS-pack the raw payload directly so
        # loadCompressedAsset() decompresses straight into final RAM.
        raw_payload = unpack_cras(orig)
        packed = pack_crlz(raw_payload, try_delta=False)
        if len(packed) < len(orig):
            assert unpack_crlz(packed) == raw_payload
            return packed, raw_payload
        return orig, raw_payload

    try_delta = ext in (".mod", ".raw")
    packed = pack_crlz(orig, try_delta=try_delta)
    if len(packed) < len(orig):
        assert unpack_crlz(packed) == orig
        return packed, orig
    return orig, orig


# =============================================================================
# Spec-Compliant AmigaDOS DD ADF Image Builder (OFS / FFS, Bootable)
# =============================================================================

SECTOR_SIZE = 512
DD_NUM_BLOCKS = 1760  # 80 cyl * 2 heads * 11 sectors = 901,120 bytes
ROOT_BLOCK = 880
BITMAP_BLOCK = 881
OFS_DATA_BYTES = 488
FFS_DATA_BYTES = 512

T_HEADER = 2
T_DATA = 8
T_LIST = 16
ST_ROOT = 1
ST_USERDIR = 2
ST_FILE = 0xFFFFFFFD  # -3


def amiga_timestamp() -> tuple[int, int, int]:
    """Returns (days, mins, ticks) since 1978-01-01 00:00:00."""
    now = datetime.datetime.now()
    epoch = datetime.datetime(1978, 1, 1)
    delta = now - epoch
    days = max(0, delta.days)
    mins = delta.seconds // 60
    ticks = (delta.seconds % 60) * 50
    return days, mins, ticks


def amiga_hash(name: str) -> int:
    """AmigaDOS case-insensitive (ASCII) directory hash function."""
    h = len(name)
    for ch in name.encode("latin-1"):
        if 0x61 <= ch <= 0x7A:
            ch -= 32
        h = ((h * 13) + ch) & 0x7FF
    return h % 72


def block_checksum(blk: bytearray, csum_offset: int = 20) -> int:
    struct.pack_into(">I", blk, csum_offset, 0)
    total = 0
    for i in range(128):
        total = (total + struct.unpack_from(">I", blk, i * 4)[0]) & 0xFFFFFFFF
    csum = (-total) & 0xFFFFFFFF
    struct.pack_into(">I", blk, csum_offset, csum)
    return csum


def make_bootblock(ffs: bool, bootable: bool) -> bytes:
    """Builds a standard 1024-byte AmigaDOS bootblock (DOS\\0 or DOS\\1)."""
    boot = bytearray(1024)
    boot[0:3] = b"DOS"
    boot[3] = 1 if ffs else 0
    struct.pack_into(">I", boot, 8, ROOT_BLOCK)

    if bootable:
        # Standard Kickstart Install bootblock (boots dos.library -> S/Startup-Sequence)
        code = bytes([
            0x43, 0xFA, 0x00, 0x18,  # lea dosname(pc),a1   ; 0x00C -> 0x026
            0x4E, 0xAE, 0xFF, 0xA0,  # jsr -96(a6)          ; _LVOFindResident
            0x4A, 0x80,              # tst.l d0
            0x67, 0x0A,              # beq.s fail           ; 0x016 -> 0x022
            0x20, 0x40,              # movea.l d0,a0
            0x20, 0x68, 0x00, 0x16,  # movea.l 22(a0),a0    ; rt_Init
            0x70, 0x00,              # moveq #0,d0
            0x4E, 0x75,              # rts
            0x70, 0xFF,              # moveq #-1,d0
            0x4E, 0x75,              # rts
        ]) + b"dos.library\x00"
        boot[12:12 + len(code)] = code

        # Bootblock 32-bit checksum with end-around carry
        csum = 0
        for i in range(256):
            if i == 1:
                continue
            val = struct.unpack_from(">I", boot, i * 4)[0]
            csum += val
            if csum >= 0x100000000:
                csum = (csum & 0xFFFFFFFF) + 1
        struct.pack_into(">I", boot, 4, (~csum) & 0xFFFFFFFF)

    return bytes(boot)


class AmigaDOSDisk:
    def __init__(self, label: str = "Crusader", ffs: bool = False, bootable: bool = True):
        if len(label) > 30:
            raise ValueError("Volume label must be <= 30 characters")
        self.label = label
        self.ffs = ffs
        self.bootable = bootable
        self.data_per_block = FFS_DATA_BYTES if ffs else OFS_DATA_BYTES
        self.blocks = [bytearray(SECTOR_SIZE) for _ in range(DD_NUM_BLOCKS)]
        self.used = [False] * DD_NUM_BLOCKS
        self.ts = amiga_timestamp()

        # Reserve bootblock (0, 1), root (880), bitmap (881)
        for b in (0, 1, ROOT_BLOCK, BITMAP_BLOCK):
            self.used[b] = True

        # Allocation order: start right after bitmap (882..1759), then 2..879
        self._alloc_order = list(range(BITMAP_BLOCK + 1, DD_NUM_BLOCKS)) + list(range(2, ROOT_BLOCK))
        self._alloc_cursor = 0

        # Initialize bootblock and root block
        boot = make_bootblock(ffs=ffs, bootable=bootable)
        self.blocks[0][:] = boot[:512]
        self.blocks[1][:] = boot[512:]
        self._init_root_block()

        # Map path (lowercase) -> directory block number
        self.dirs: dict[str, int] = {"": ROOT_BLOCK}

    def free_block_count(self) -> int:
        return sum(1 for u in self.used if not u)

    def blocks_needed_for_file(self, byte_size: int) -> int:
        if byte_size == 0:
            return 1  # Just file header
        data_blocks = (byte_size + self.data_per_block - 1) // self.data_per_block
        ext_blocks = max(0, (data_blocks - 1) // 72)
        return 1 + ext_blocks + data_blocks

    def _alloc_block(self) -> int:
        while self._alloc_cursor < len(self._alloc_order):
            b = self._alloc_order[self._alloc_cursor]
            self._alloc_cursor += 1
            if not self.used[b]:
                self.used[b] = True
                return b
        raise RuntimeError("ADF disk full!")

    def _init_root_block(self) -> None:
        blk = self.blocks[ROOT_BLOCK]
        struct.pack_into(">I", blk, 0, T_HEADER)
        struct.pack_into(">I", blk, 12, 72)  # ht_size
        struct.pack_into(">I", blk, 312, 0xFFFFFFFF)  # bm_flag = valid
        struct.pack_into(">I", blk, 316, BITMAP_BLOCK)  # bm_pages[0]
        days, mins, ticks = self.ts
        struct.pack_into(">III", blk, 420, days, mins, ticks)  # r_date
        name_bytes = self.label.encode("latin-1")
        blk[432] = len(name_bytes)
        blk[433:433 + len(name_bytes)] = name_bytes
        struct.pack_into(">III", blk, 472, days, mins, ticks)  # v_date
        struct.pack_into(">III", blk, 484, days, mins, ticks)  # c_date
        struct.pack_into(">I", blk, 508, ST_ROOT)

    def _link_into_dir(self, parent_blk: int, entry_blk: int, name: str) -> None:
        slot = amiga_hash(name)
        p = self.blocks[parent_blk]
        ht_off = 24 + slot * 4
        existing = struct.unpack_from(">I", p, ht_off)[0]
        if existing == 0:
            struct.pack_into(">I", p, ht_off, entry_blk)
        else:
            # Append to end of hash chain (keeps order deterministic)
            cur = existing
            while True:
                nxt = struct.unpack_from(">I", self.blocks[cur], 496)[0]
                if nxt == 0:
                    struct.pack_into(">I", self.blocks[cur], 496, entry_blk)
                    break
                cur = nxt

    def make_dir(self, path: str) -> int:
        key = path.strip("/").lower()
        if key in self.dirs:
            return self.dirs[key]
        parts = path.strip("/").split("/")
        parent_key = "/".join(parts[:-1]).lower()
        parent_blk = self.make_dir("/".join(parts[:-1])) if parent_key else ROOT_BLOCK
        name = parts[-1]
        if len(name) > 30:
            raise ValueError(f"Directory name too long (>30): {name}")

        dir_blk = self._alloc_block()
        blk = self.blocks[dir_blk]
        days, mins, ticks = self.ts
        struct.pack_into(">I", blk, 0, T_HEADER)
        struct.pack_into(">I", blk, 4, dir_blk)
        struct.pack_into(">I", blk, 320, 0)  # protect = RWED
        struct.pack_into(">III", blk, 420, days, mins, ticks)
        name_bytes = name.encode("latin-1")
        blk[432] = len(name_bytes)
        blk[433:433 + len(name_bytes)] = name_bytes
        struct.pack_into(">I", blk, 500, parent_blk)
        struct.pack_into(">I", blk, 508, ST_USERDIR)

        self._link_into_dir(parent_blk, dir_blk, name)
        self.dirs[key] = dir_blk
        return dir_blk

    def add_file(self, path: str, data: bytes) -> bool:
        needed = self.blocks_needed_for_file(len(data))
        if needed > self.free_block_count():
            return False

        parts = path.strip("/").split("/")
        parent_blk = self.make_dir("/".join(parts[:-1])) if len(parts) > 1 else ROOT_BLOCK
        name = parts[-1]
        if len(name) > 30:
            raise ValueError(f"Filename too long (>30): {name}")

        hdr_blk = self._alloc_block()

        # Split data into chunks and allocate data blocks
        chunks = [
            data[i:i + self.data_per_block]
            for i in range(0, len(data), self.data_per_block)
        ] if len(data) > 0 else []
        data_blks = [self._alloc_block() for _ in chunks]

        # Populate data blocks
        for idx, (blk_num, chunk) in enumerate(zip(data_blks, chunks)):
            blk = self.blocks[blk_num]
            if self.ffs:
                blk[:len(chunk)] = chunk
            else:
                next_blk = data_blks[idx + 1] if idx + 1 < len(data_blks) else 0
                struct.pack_into(">I", blk, 0, T_DATA)
                struct.pack_into(">I", blk, 4, hdr_blk)
                struct.pack_into(">I", blk, 8, idx + 1)
                struct.pack_into(">I", blk, 12, len(chunk))
                struct.pack_into(">I", blk, 16, next_blk)
                blk[24:24 + len(chunk)] = chunk
                block_checksum(blk, 20)

        # Allocate extension blocks if > 72 data blocks
        ext_groups = [data_blks[i:i + 72] for i in range(72, len(data_blks), 72)]
        ext_blks = [self._alloc_block() for _ in ext_groups]

        for g_idx, (ext_num, group) in enumerate(zip(ext_blks, ext_groups)):
            eblk = self.blocks[ext_num]
            struct.pack_into(">I", eblk, 0, T_LIST)
            struct.pack_into(">I", eblk, 4, ext_num)
            struct.pack_into(">I", eblk, 8, len(group))
            for i, d_blk in enumerate(group):
                struct.pack_into(">I", eblk, 24 + (71 - i) * 4, d_blk)
            struct.pack_into(">I", eblk, 500, hdr_blk)
            next_ext = ext_blks[g_idx + 1] if g_idx + 1 < len(ext_blks) else 0
            struct.pack_into(">I", eblk, 504, next_ext)
            struct.pack_into(">I", eblk, 508, ST_FILE)

        # Populate file header block
        hblk = self.blocks[hdr_blk]
        days, mins, ticks = self.ts
        first_group = data_blks[:72]
        struct.pack_into(">I", hblk, 0, T_HEADER)
        struct.pack_into(">I", hblk, 4, hdr_blk)
        struct.pack_into(">I", hblk, 8, len(first_group))
        struct.pack_into(">I", hblk, 16, data_blks[0] if data_blks else 0)
        for i, d_blk in enumerate(first_group):
            struct.pack_into(">I", hblk, 24 + (71 - i) * 4, d_blk)
        struct.pack_into(">I", hblk, 320, 0)  # protect = RWED
        struct.pack_into(">I", hblk, 324, len(data))
        struct.pack_into(">III", hblk, 420, days, mins, ticks)
        name_bytes = name.encode("latin-1")
        hblk[432] = len(name_bytes)
        hblk[433:433 + len(name_bytes)] = name_bytes
        struct.pack_into(">I", hblk, 500, parent_blk)
        struct.pack_into(">I", hblk, 504, ext_blks[0] if ext_blks else 0)
        struct.pack_into(">I", hblk, 508, ST_FILE)

        self._link_into_dir(parent_blk, hdr_blk, name)
        return True

    def finalize(self) -> bytes:
        # 1. Build bitmap block (1 = free, 0 = used)
        bm = self.blocks[BITMAP_BLOCK]
        for i in range(SECTOR_SIZE):
            bm[i] = 0
        for blk_num in range(2, DD_NUM_BLOCKS):
            if not self.used[blk_num]:
                bit_idx = blk_num - 2
                word_idx = 1 + (bit_idx // 32)
                bit_pos = bit_idx % 32
                val = struct.unpack_from(">I", bm, word_idx * 4)[0]
                val |= (1 << bit_pos)
                struct.pack_into(">I", bm, word_idx * 4, val)
        block_checksum(bm, 0)

        # 2. Recompute checksums for all header / dir / ext blocks (hash chains may have been updated)
        for blk_num in range(2, DD_NUM_BLOCKS):
            if blk_num == BITMAP_BLOCK or not self.used[blk_num]:
                continue
            blk = self.blocks[blk_num]
            btype = struct.unpack_from(">I", blk, 0)[0]
            sec_type = struct.unpack_from(">I", blk, 508)[0]
            if btype in (T_HEADER, T_LIST) and sec_type in (ST_ROOT, ST_USERDIR, ST_FILE):
                block_checksum(blk, 20)

        return b"".join(self.blocks)


# =============================================================================
# Independent ADF Reader / Verifier
# =============================================================================

def verify_adf(adf_bytes: bytes, expected_files: dict[str, bytes]) -> None:
    assert len(adf_bytes) == DD_NUM_BLOCKS * SECTOR_SIZE, "Invalid ADF size"
    ffs = (adf_bytes[3] == 1)

    # Verify bootblock checksum if bootable
    if struct.unpack_from(">I", adf_bytes, 4)[0] != 0:
        csum = 0
        for i in range(256):
            csum += struct.unpack_from(">I", adf_bytes, i * 4)[0]
            if csum >= 0x100000000:
                csum = (csum & 0xFFFFFFFF) + 1
        assert csum == 0xFFFFFFFF, f"Bootblock checksum failed: {csum:#x}"

    def get_blk(n: int) -> bytes:
        return adf_bytes[n * SECTOR_SIZE:(n + 1) * SECTOR_SIZE]

    def check_sum(blk: bytes, name: str) -> None:
        s = sum(struct.unpack_from(">128I", blk, 0)) & 0xFFFFFFFF
        assert s == 0, f"Checksum mismatch on {name}: {s:#x}"

    # Verify root & bitmap checksums
    check_sum(get_blk(ROOT_BLOCK), "root")
    check_sum(get_blk(BITMAP_BLOCK), "bitmap")

    # Walk directory tree and extract all files
    extracted: dict[str, bytes] = {}

    def walk_dir(dir_blk: int, prefix: str) -> None:
        blk = get_blk(dir_blk)
        check_sum(blk, f"dir {prefix or '/'}")
        for slot in range(72):
            entry = struct.unpack_from(">I", blk, 24 + slot * 4)[0]
            while entry != 0:
                eblk = get_blk(entry)
                check_sum(eblk, f"entry blk {entry}")
                nlen = eblk[432]
                ename = eblk[433:433 + nlen].decode("latin-1")
                full = f"{prefix}/{ename}" if prefix else ename
                sec_type = struct.unpack_from(">I", eblk, 508)[0]
                if sec_type == ST_USERDIR:
                    walk_dir(entry, full)
                elif sec_type == ST_FILE:
                    byte_size = struct.unpack_from(">I", eblk, 324)[0]
                    # Collect data blocks across header + extension blocks
                    d_blks = []
                    cur_hdr = entry
                    while cur_hdr != 0:
                        hblk = get_blk(cur_hdr)
                        check_sum(hblk, f"hdr/ext {cur_hdr}")
                        cnt = struct.unpack_from(">I", hblk, 8)[0]
                        for i in range(cnt):
                            d_blks.append(struct.unpack_from(">I", hblk, 24 + (71 - i) * 4)[0])
                        cur_hdr = struct.unpack_from(">I", hblk, 504)[0]
                    out = bytearray()
                    for seq, db in enumerate(d_blks, start=1):
                        dblk = get_blk(db)
                        if ffs:
                            out.extend(dblk)
                        else:
                            check_sum(dblk, f"OFS data blk {db}")
                            assert struct.unpack_from(">I", dblk, 0)[0] == T_DATA
                            assert struct.unpack_from(">I", dblk, 8)[0] == seq
                            dsz = struct.unpack_from(">I", dblk, 12)[0]
                            out.extend(dblk[24:24 + dsz])
                    extracted[full] = bytes(out[:byte_size])
                entry = struct.unpack_from(">I", eblk, 496)[0]

    walk_dir(ROOT_BLOCK, "")

    assert set(extracted.keys()) == set(expected_files.keys()), (
        f"File list mismatch: {set(extracted.keys()) ^ set(expected_files.keys())}"
    )
    for k, expected in expected_files.items():
        assert extracted[k] == expected, f"Data mismatch for {k}"


# =============================================================================
# AmigaOS Workbench .info Icon Builder (48x36, 4-color Castle & Fireball)
# =============================================================================

ICON_W = 48
ICON_H = 36
ICON_DEPTH = 2  # 4 colors (compatible with WB 1.3, 2.0, 3.0, 3.1+)
ICON_STACK_SIZE = 32768  # Matches __stack = 32768 in crusader.c


def _render_castle_fireball_grid(selected: bool = False) -> list[list[int]]:
    """
    Renders the 48x36 4-color 'Castle & Fireball' Workbench icon pixel grid.
    Palette indices (WB 2.0/3.x | WB 1.3):
      0 = Background/Grey | Blue
      1 = Black           | White
      2 = White           | Black
      3 = Blue (accent)   | Orange (accent)
    """
    BG, BLK, WHT, ACC = 0, 1, 2, 3
    g = [[BG for _ in range(ICON_W)] for _ in range(ICON_H)]

    def put(x: int, y: int, c: int) -> None:
        if 0 <= x < ICON_W and 0 <= y < ICON_H:
            g[y][x] = c

    def rect(x0: int, y0: int, x1: int, y1: int, c: int) -> None:
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                put(x, y, c)

    def hline(x0: int, x1: int, y: int, c: int) -> None:
        for x in range(x0, x1 + 1):
            put(x, y, c)

    def vline(x: int, y0: int, y1: int, c: int) -> None:
        for y in range(y0, y1 + 1):
            put(x, y, c)

    # Classic AmigaOS 2.0/3.x beveled icon frame
    tl = BLK if selected else WHT
    br = WHT if selected else BLK
    hline(0, ICON_W - 1, 0, tl)
    hline(0, ICON_W - 2, 1, tl)
    vline(0, 0, ICON_H - 1, tl)
    vline(1, 0, ICON_H - 2, tl)
    hline(1, ICON_W - 1, ICON_H - 1, br)
    hline(2, ICON_W - 1, ICON_H - 2, br)
    vline(ICON_W - 1, 1, ICON_H - 1, br)
    vline(ICON_W - 2, 2, ICON_H - 1, br)

    # Inner background
    rect(2, 2, ICON_W - 3, ICON_H - 3, ACC if selected else BG)

    # Castle keep battlements (merlons)
    for mx in (6, 12, 18, 24):
        rect(mx, 9, mx + 3, 12, WHT)
        vline(mx + 3, 9, 12, BLK)
        hline(mx, mx + 3, 9, WHT)

    # Main tower body & stone brick mortar lines
    rect(6, 13, 27, 31, WHT)
    for by in (16, 20, 24, 28):
        hline(7, 26, by, BLK)
        offset = 3 if (by // 4) % 2 == 0 else 0
        for bx in range(9 + offset, 26, 6):
            vline(bx, by - 3, by, BLK)

    # Right-side shadow & crisp outer outline on tower
    rect(23, 13, 27, 31, ACC if not selected else BLK)
    vline(6, 9, 31, BLK)
    vline(27, 9, 31, BLK)
    hline(6, 27, 31, BLK)

    # Arched castle gate with portcullis
    rect(13, 23, 19, 31, BLK)
    hline(14, 18, 22, BLK)
    vline(15, 23, 30, ACC)
    vline(17, 23, 30, ACC)
    hline(14, 18, 26, ACC)

    # Flag on top of tower
    vline(16, 3, 9, BLK)
    flag_col = ACC if not selected else WHT
    rect(17, 4, 23, 7, flag_col)
    put(24, 5, flag_col)
    hline(17, 23, 4, BLK)
    hline(17, 23, 7, BLK)

    # Incoming streaking fireball from upper-right
    bx, by = 34, 15
    for i in range(1, 9):
        put(bx + i, by - i // 2, WHT if (i % 2 == 0) else ACC)
        put(bx + i, by - i // 2 + 1, ACC if not selected else WHT)
        if i < 6:
            put(bx + i, by - i // 2 - 1, WHT)
    for dy in range(-4, 5):
        for dx in range(-4, 5):
            d2 = dx * dx + dy * dy
            if d2 <= 16:
                if d2 <= 4:
                    put(bx + dx, by + dy, WHT)
                elif d2 <= 10:
                    put(bx + dx, by + dy, ACC if not selected else WHT)
                else:
                    put(bx + dx, by + dy, BLK)

    # Defender paddle at bottom right
    rect(31, 27, 42, 30, WHT)
    hline(31, 42, 27, BLK)
    hline(31, 42, 30, BLK)
    vline(31, 27, 30, BLK)
    vline(42, 27, 30, BLK)
    rect(33, 28, 40, 29, ACC)

    return g


def _pack_amiga_image(grid: list[list[int]], depth: int = ICON_DEPTH) -> bytes:
    """Packs a 2D pixel grid into an AmigaOS struct Image + planar bitplane data."""
    height = len(grid)
    width = len(grid[0])
    row_words = (width + 15) // 16
    row_bytes = row_words * 2

    # struct Image (20 bytes, big-endian)
    plane_pick = (1 << depth) - 1
    img_hdr = struct.pack(
        ">hhhhhIBBI",
        0,           # LeftEdge
        0,           # TopEdge
        width,       # Width
        height,      # Height
        depth,       # Depth
        1,           # ImageData (non-zero placeholder -> data follows)
        plane_pick,  # PlanePick
        0,           # PlaneOnOff
        0,           # NextImage
    )

    planes = bytearray()
    for plane in range(depth):
        mask = 1 << plane
        for y in range(height):
            row = bytearray(row_bytes)
            for x in range(width):
                if grid[y][x] & mask:
                    row[x >> 3] |= (0x80 >> (x & 7))
            planes.extend(row)

    return img_hdr + bytes(planes)


def build_crusader_info() -> bytes:
    """Builds a spec-compliant AmigaOS WBTOOL .info (DiskObject) for Crusader."""
    # struct DiskObject (78 bytes, big-endian)
    #   do_Magic (H), do_Version (H),
    #   do_Gadget (44 bytes):
    #     NextGadget (I), LeftEdge (h), TopEdge (h), Width (h), Height (h),
    #     Flags (H), Activation (H), GadgetType (H),
    #     GadgetRender (I), SelectRender (I), GadgetText (I),
    #     MutualExclude (I), SpecialInfo (I), GadgetID (H), UserData (I),
    #   do_Type (B), pad (B),
    #   do_DefaultTool (I), do_ToolTypes (I),
    #   do_CurrentX (I), do_CurrentY (I),
    #   do_DrawerData (I), do_ToolWindow (I), do_StackSize (I)
    disk_obj = struct.pack(
        ">HH"
        "IhhhhHHHIIIIIHI"
        "BBIIIIIII",
        0xE310,      # do_Magic (WB_DISKMAGIC)
        1,           # do_Version (WB_DISKVERSION)
        0,           # NextGadget
        0,           # LeftEdge
        0,           # TopEdge
        ICON_W,      # Width
        ICON_H,      # Height
        0x0006,      # Flags: GFLG_GADGIMAGE (0x4) | GFLG_GADGHIMAGE (0x2)
        0x0003,      # Activation: GACT_RELVERIFY (0x1) | GACT_IMMEDIATE (0x2)
        0x0001,      # GadgetType: GTYP_BOOLGADGET
        1,           # GadgetRender (non-zero -> normal Image follows)
        1,           # SelectRender (non-zero -> selected Image follows)
        0,           # GadgetText
        0,           # MutualExclude
        0,           # SpecialInfo
        0,           # GadgetID
        1,           # UserData (WB_DISKREVISION = 1 for OS 2.x/3.x palette hint)
        3,           # do_Type: WBTOOL
        0,           # pad
        0,           # do_DefaultTool
        0,           # do_ToolTypes
        0x80000000,  # do_CurrentX: NO_ICON_POSITION
        0x80000000,  # do_CurrentY: NO_ICON_POSITION
        0,           # do_DrawerData
        0,           # do_ToolWindow
        ICON_STACK_SIZE,  # do_StackSize
    )
    assert len(disk_obj) == 78

    img_normal = _pack_amiga_image(_render_castle_fireball_grid(selected=False))
    img_selected = _pack_amiga_image(_render_castle_fireball_grid(selected=True))
    info_bytes = disk_obj + img_normal + img_selected
    verify_info_file(info_bytes)
    return info_bytes


def verify_info_file(data: bytes) -> None:
    """Verifies the binary structure of a generated AmigaOS WBTOOL .info file."""
    assert len(data) >= 78, "Info file too short"
    magic, version = struct.unpack_from(">HH", data, 0)
    assert magic == 0xE310 and version == 1, f"Bad DiskObject magic/version: {magic:#x}/{version}"
    w, h, flags = struct.unpack_from(">hhH", data, 0x0C)
    assert (w, h) == (ICON_W, ICON_H) and flags == 0x0006
    g_render, s_render = struct.unpack_from(">II", data, 0x16)
    assert g_render != 0 and s_render != 0
    do_type = data[0x30]
    stack_size = struct.unpack_from(">I", data, 0x4A)[0]
    assert do_type == 3, f"Expected WBTOOL (3), got {do_type}"
    assert stack_size == ICON_STACK_SIZE

    pos = 78
    for _ in range(2):
        _, _, iw, ih, depth, idata, ppick, ponoff, inext = struct.unpack_from(">hhhhhIBBI", data, pos)
        assert (iw, ih, depth) == (ICON_W, ICON_H, ICON_DEPTH)
        assert idata != 0 and ppick == 0x03 and ponoff == 0 and inext == 0
        row_bytes = ((iw + 15) // 16) * 2
        pos += 20 + row_bytes * ih * depth
    assert pos == len(data), f"Unexpected trailing bytes in .info: {pos} != {len(data)}"


# =============================================================================
# Main CLI
# =============================================================================

def main() -> int:
    parser = argparse.ArgumentParser(description="Build Crusader AmigaDOS ADF or packed HD folder")
    parser.add_argument("--adf", default="Crusader.adf", help="Output ADF filename (default: Crusader.adf)")
    parser.add_argument("--fs", choices=["ofs", "ffs"], default="ofs",
                        help="Filesystem: ofs (Kickstart 1.3+, default) or ffs (Kickstart 2.0+)")
    parser.add_argument("--no-boot", action="store_true", help="Create a non-bootable data disk (no Startup-Sequence)")
    parser.add_argument("--no-compress", action="store_true", help="Do not CRZP-compress assets")
    parser.add_argument("--hd-dir", default=None, help="Also export a packed HD installation to this folder (all 25 mods)")
    parser.add_argument("--label", default="Crusader", help="AmigaDOS volume label (default: Crusader)")
    args = parser.parse_args()

    compress = not args.no_compress
    ffs = (args.fs == "ffs")
    bootable = not args.no_boot

    if not os.path.isfile("Crusader"):
        print("Error: Crusader binary not found in current directory.", file=sys.stderr)
        return 1

    # 1. Optional packed HD directory export (includes all 25 gameplay mods)
    if args.hd_dir:
        os.makedirs(os.path.join(args.hd_dir, "assets"), exist_ok=True)
        for root_file in ("Crusader", "Scores"):
            if os.path.isfile(root_file):
                with open(root_file, "rb") as src, open(os.path.join(args.hd_dir, root_file), "wb") as dst:
                    dst.write(src.read())
        info_bytes = build_crusader_info()
        with open(os.path.join(args.hd_dir, "Crusader.info"), "wb") as dst:
            dst.write(info_bytes)
        hd_raw = hd_packed = 0
        for rel in REQUIRED_ASSETS + GAMEPLAY_MODS:
            if not os.path.isfile(rel):
                continue
            orig_sz = os.path.getsize(rel)
            disk_bytes, _ = prepare_asset_bytes(rel, compress=compress)
            hd_raw += orig_sz
            hd_packed += len(disk_bytes)
            with open(os.path.join(args.hd_dir, rel), "wb") as dst:
                dst.write(disk_bytes)
        print(f"Packed HD install written to '{args.hd_dir}' "
              f"(including Crusader.info [{len(info_bytes)} bytes]; "
              f"assets: {hd_raw:,} -> {hd_packed:,} bytes, {hd_packed * 100.0 / hd_raw:.1f}%).")

    # 2. Build bootable 880 KB DD ADF
    disk = AmigaDOSDisk(label=args.label, ffs=ffs, bootable=bootable)
    expected_files: dict[str, bytes] = {}

    if bootable:
        startup = b"Crusader\n"
        assert disk.add_file("S/Startup-Sequence", startup), "Failed to add S/Startup-Sequence"
        expected_files["S/Startup-Sequence"] = startup

    crusader_bin = open("Crusader", "rb").read()
    assert disk.add_file("Crusader", crusader_bin), "Crusader binary does not fit!"
    expected_files["Crusader"] = crusader_bin

    if os.path.isfile("Scores"):
        scores_bin = open("Scores", "rb").read()
        assert disk.add_file("Scores", scores_bin), "Scores does not fit!"
        expected_files["Scores"] = scores_bin

    total_raw = len(crusader_bin) + (len(expected_files["Scores"]) if "Scores" in expected_files else 0)
    total_packed = total_raw

    for rel in REQUIRED_ASSETS:
        if not os.path.isfile(rel):
            print(f"Warning: required asset missing: {rel}", file=sys.stderr)
            continue
        orig_sz = os.path.getsize(rel)
        disk_bytes, _ = prepare_asset_bytes(rel, compress=compress)
        if not disk.add_file(rel, disk_bytes):
            print(f"Error: required asset '{rel}' ({len(disk_bytes)} bytes) did not fit on disk!", file=sys.stderr)
            return 1
        expected_files[rel] = disk_bytes
        total_raw += orig_sz
        total_packed += len(disk_bytes)

    included_mods = []
    skipped_mods = []
    for rel in GAMEPLAY_MODS:
        if not os.path.isfile(rel):
            continue
        orig_sz = os.path.getsize(rel)
        disk_bytes, _ = prepare_asset_bytes(rel, compress=compress)
        if disk.add_file(rel, disk_bytes):
            expected_files[rel] = disk_bytes
            total_raw += orig_sz
            total_packed += len(disk_bytes)
            included_mods.append(os.path.basename(rel))
        else:
            skipped_mods.append(os.path.basename(rel))

    adf_bytes = disk.finalize()
    verify_adf(adf_bytes, expected_files)

    with open(args.adf, "wb") as f:
        f.write(adf_bytes)

    used_blocks = DD_NUM_BLOCKS - disk.free_block_count()
    print(f"Created & verified '{args.adf}' ({args.fs.upper()}, {'bootable' if bootable else 'data'}):")
    print(f"  Blocks used : {used_blocks}/{DD_NUM_BLOCKS} ({disk.free_block_count()} free = {disk.free_block_count() * 512:,} bytes)")
    print(f"  Payload     : {total_raw:,} bytes raw -> {total_packed:,} bytes on disk")
    print(f"  Gameplay MODs included ({len(included_mods)}/{len(GAMEPLAY_MODS)}): {', '.join(included_mods)}")
    if skipped_mods:
        print(f"  Gameplay MODs omitted  ({len(skipped_mods)}): {', '.join(skipped_mods)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

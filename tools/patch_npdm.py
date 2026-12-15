#!/usr/bin/env python3
"""Add syscall permissions to a Nintendo Switch main.npdm while keeping every other byte.

Usage: patch_npdm.py <in.npdm> <out.npdm> <svc,svc,...>   (e.g. 0x74,0x75)

Appends one syscall-mask capability word per needed mask index to the end of the
kernel capability (KAC) section of both ACID and ACI0, and updates the size fields.
Requires KAC to be the last section of each block (true for retail game npdm files).
"""
import struct
import sys


def caps_mask_words(svcs):
    by_idx = {}
    for s in svcs:
        by_idx.setdefault(s // 24, 0)
        by_idx[s // 24] |= 1 << (s % 24)
    return by_idx


def existing_mask_indices(words):
    out = {}
    for pos, w in enumerate(words):
        low = (~w & (w + 1)) & 0xFFFFFFFF
        if low.bit_length() - 1 == 4:
            v = w >> 5
            out[(v >> 24) & 7] = pos
    return out


def patch_block(blk, sec_off, size_field_off, need):
    """blk: bytearray of ACID or ACI0. sec_off: offset of section table (FAC/FAH at +0, SAC at +8, KAC at +0x10)."""
    kac_off, kac_sz = struct.unpack_from('<II', blk, sec_off + 0x10)
    if kac_off + kac_sz != len(blk):
        raise SystemExit('KAC is not the last section; refusing to patch')
    words = list(struct.unpack_from('<%dI' % (kac_sz // 4), blk, kac_off))
    have = existing_mask_indices(words)
    extra = b''
    for idx, mask in sorted(need.items()):
        if idx in have:
            pos = have[idx]
            w = words[pos]
            w |= mask << 5
            struct.pack_into('<I', blk, kac_off + pos * 4, w)
        else:
            extra += struct.pack('<I', (idx << 29) | (mask << 5) | 0xF)
    blk += extra
    struct.pack_into('<I', blk, sec_off + 0x14, kac_sz + len(extra))
    if size_field_off is not None:
        cur = struct.unpack_from('<I', blk, size_field_off)[0]
        struct.pack_into('<I', blk, size_field_off, cur + len(extra))
    return blk


def main():
    src, dst, svc_arg = sys.argv[1], sys.argv[2], sys.argv[3]
    fs_or = int(sys.argv[4], 0) if len(sys.argv) > 4 else 0
    svcs = [int(x, 0) for x in svc_arg.split(',') if x]
    need = caps_mask_words(svcs)
    d = bytearray(open(src, 'rb').read())
    if d[:4] != b'META':
        raise SystemExit('not an npdm')
    aci_off, aci_sz, acid_off, acid_sz = struct.unpack_from('<IIII', d, 0x70)
    if not acid_off < aci_off:
        raise SystemExit('unexpected layout (ACID must precede ACI0)')
    acid = patch_block(bytearray(d[acid_off:acid_off + acid_sz]), 0x220, 0x204, need)
    aci = patch_block(bytearray(d[aci_off:aci_off + aci_sz]), 0x20, None, need)
    if acid_off + len(acid) > aci_off:
        raise SystemExit('ACID grew into ACI0; relayout not implemented')
    if fs_or:
        # FS permissions (u64 at +4) live in the ACID FAC (upper bound) and the ACI0 FAH;
        # fs grants FAC & FAH, so the bits go into both. Note: fs drops the Debug bit (62)
        # on retail units, so SD card access needs the SdCard bit (21) itself.
        fah_off = struct.unpack_from('<I', aci, 0x20)[0]
        fac_off = struct.unpack_from('<I', acid, 0x220)[0]
        acid_fs = struct.unpack_from('<Q', acid, fac_off + 4)[0] | fs_or
        aci_fs = struct.unpack_from('<Q', aci, fah_off + 4)[0] | fs_or
        struct.pack_into('<Q', acid, fac_off + 4, acid_fs)
        struct.pack_into('<Q', aci, fah_off + 4, aci_fs)
        print('fs permissions: ACID FAC %#018x, ACI0 FAH %#018x, effective %#018x' % (acid_fs, aci_fs, acid_fs & aci_fs))
    out = bytearray(d[:aci_off])
    out[acid_off:acid_off + len(acid)] = acid
    out += aci
    struct.pack_into('<IIII', out, 0x70, aci_off, len(aci), acid_off, len(acid))
    open(dst, 'wb').write(out)
    print('patched npdm: %d -> %d bytes, added svcs %s' % (len(d), len(out), ', '.join(hex(s) for s in svcs)))


if __name__ == '__main__':
    main()

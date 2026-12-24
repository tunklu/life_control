#!/usr/bin/env python3
"""Rebuild MTK/Android boot image: keep stock kernel and header, replace ramdisk."""
import struct, sys

def main(stock_boot, new_ramdisk, out_boot, part_size=16777216):
    d = open(stock_boot, 'rb').read()
    assert d[:8] == b'ANDROID!', 'bad boot magic'
    ks, ka, rs, ra, ss, sa, ta, pa = struct.unpack('<8I', d[8:40])
    assert pa == 2048, 'unexpected page size'
    kern = d[pa:pa+ks]
    r = open(new_ramdisk, 'rb').read()
    hdr = bytearray(d[:pa])
    struct.pack_into('<I', hdr, 16, len(r))  # ramdisk_size
    out = bytearray(hdr)
    out += kern
    out += b'\x00' * ((-len(out)) % pa)
    out += r
    out += b'\x00' * ((-len(out)) % pa)
    if len(out) > part_size:
        raise SystemExit('image too big: %d > %d' % (len(out), part_size))
    out += b'\x00' * (part_size - len(out))
    open(out_boot, 'wb').write(out)
    print('stock kernel', ks, 'bytes, ramdisk', len(r), 'bytes, image', len(out), 'bytes')

if __name__ == '__main__':
    main(*sys.argv[1:])

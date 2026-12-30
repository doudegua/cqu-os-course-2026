#!/usr/bin/env python3
"""Wrap a raw AArch64 bare-metal binary into an OrangePi KunPeng Pro (Ascend 310B)
bootable Image for TF card sector 32768 (16 MiB).

Header layout verified against live /dev/mmcblk1 sector 32768:
  0x0000..0x1FFF (8 KiB): Ascend outer AA55AA55 header (0x0600..0x1FFF all zeros)
    0x0040..0x005F : SHA-256 of payload (0x2000 .. 0x2000 + payload_len)
    0x0474..0x0477 : payload offset (0x00002000)
    0x0478..0x047B : payload_len (= 0x100 + body_len)
    0x0560..0x057F : SHA-256 of outer[0x0000:0x0560]
    0x0588..0x058B : total_len (= 0x2000 + payload_len)
  0x2000..0x20FF (256 B): uimage subheader
    0x2000..0x2006 : b"uimage\\0"
    0x2018..0x2037 : SHA-256 of body
    0x2058..0x205B : body offset inside payload (0x00000100)
    0x205C..0x205F : body_len (512-byte aligned)
  0x2100..       : raw AArch64 Image body (starts with 64B ARM64 Image header)
"""
import argparse
import hashlib
import struct
import sys


def pack(template_hdr: bytes, raw_bin: bytes) -> bytes:
    if len(template_hdr) < 0x2100:
        raise ValueError(f"template header too short: {len(template_hdr)} < 0x2100")
    if template_hdr[:4] != b"\xaa\x55\xaa\x55" or template_hdr[0x2000:0x2007] != b"uimage\x00":
        raise ValueError("template header does not match AA55AA55 + uimage format")
    if raw_bin[0x38:0x3C] != b"ARM\x64":
        raise ValueError("input binary missing ARM64 Image magic 'ARMd' at offset 0x38")

    # Pad body to 512-byte boundary
    pad = (-len(raw_bin)) & 511
    body = raw_bin + b"\x00" * pad
    body_len = len(body)
    payload_len = 0x100 + body_len
    total_len = 0x2000 + payload_len

    hdr = bytearray(template_hdr[:0x2100])

    # 1. Update inner uimage subheader (0x2000..0x20FF)
    hdr[0x2018:0x2038] = hashlib.sha256(body).digest()
    struct.pack_into("<I", hdr, 0x2058, 0x100)
    struct.pack_into("<I", hdr, 0x205C, body_len)

    payload = bytes(hdr[0x2000:0x2100]) + body

    # 2. Update outer AA55AA55 header (0x0000..0x1FFF)
    hdr[0x0040:0x0060] = hashlib.sha256(payload).digest()
    struct.pack_into("<I", hdr, 0x0474, 0x2000)
    struct.pack_into("<I", hdr, 0x0478, payload_len)
    hdr[0x0560:0x0580] = hashlib.sha256(bytes(hdr[0x0000:0x0560])).digest()
    struct.pack_into("<I", hdr, 0x0588, total_len)

    # Zero 0x0600..0x1FFF (matches stock non-secure header)
    hdr[0x0600:0x2000] = b"\x00" * (0x2000 - 0x0600)

    out = bytes(hdr[:0x2000]) + payload
    assert len(out) == total_len
    assert hashlib.sha256(out[0x2100:]).digest() == out[0x2018:0x2038]
    assert hashlib.sha256(out[0x2000:]).digest() == out[0x0040:0x0060]
    assert hashlib.sha256(out[0x0000:0x0560]).digest() == out[0x0560:0x0580]
    return out


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--template", required=True, help="0x2100-byte header extracted from TF card sector 32768")
    p.add_argument("--input", required=True, help="Input miniEuler.bin")
    p.add_argument("--output", required=True, help="Output Ascend 310B bootable Image")
    args = p.parse_args()

    with open(args.template, "rb") as f:
        tpl = f.read(0x2100)
    with open(args.input, "rb") as f:
        raw = f.read()

    out = pack(tpl, raw)
    with open(args.output, "wb") as f:
        f.write(out)
    print(f"Packed {args.input} ({len(raw)} B) -> {args.output} ({len(out)} B, {len(out)//512} sectors)")


if __name__ == "__main__":
    main()

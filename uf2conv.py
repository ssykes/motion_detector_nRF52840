#!/usr/bin/env python3
import sys
import struct
import argparse

UF2_MAGIC_START0 = 0x0A324655  # "UF2\n"
UF2_MAGIC_START1 = 0x9E5D5157  # Randomly selected
UF2_MAGIC_END = 0x0AB16F30     # Ditto

appstartaddr = 0x26000  # nRF52840 application start address
familyid = 0xADA52840   # Adafruit nRF52840 family ID

def convert_to_uf2(file_content):
    datapadding = b""
    while len(datapadding) < 512 - 256 - 32 - 4:
        datapadding += b"\x00\x00\x00\x00"
    numblocks = (len(file_content) + 255) // 256
    outp = []
    for blockno in range(numblocks):
        ptr = 256 * blockno
        chunk = file_content[ptr:ptr + 256]
        flags = 0x2000  # UF2_FLAG_FAMILY_ID_PRESENT
        hd = struct.pack(b"<IIIIIIII",
            UF2_MAGIC_START0, UF2_MAGIC_START1,
            flags, ptr + appstartaddr, 256, blockno, numblocks, familyid)
        outp += [hd, chunk, datapadding, struct.pack(b"<I", UF2_MAGIC_END)]
    return b"".join(outp)

def main():
    if len(sys.argv) != 3:
        print("Usage: uf2conv.py <input.bin> <output.uf2>")
        sys.exit(1)
    
    with open(sys.argv[1], "rb") as f:
        inpbuf = f.read()
    
    outbuf = convert_to_uf2(inpbuf)
    
    with open(sys.argv[2], "wb") as f:
        f.write(outbuf)
    
    print(f"Created {sys.argv[2]} ({len(outbuf)} bytes)")

if __name__ == "__main__":
    main()

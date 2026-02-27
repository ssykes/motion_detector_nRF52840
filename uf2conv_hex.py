#!/usr/bin/env python3
import sys
import struct
import argparse

UF2_MAGIC_START0 = 0x0A324655  # "UF2\n"
UF2_MAGIC_START1 = 0x9E5D5157  # Randomly selected
UF2_MAGIC_END = 0x0AB16F30     # Ditto

appstartaddr = 0x26000  # nRF52840 application start address
familyid = 0xADA52840   # Adafruit nRF52840 family ID

def parse_hex_file(filename):
    """Parse Intel HEX file and return dict of address -> data"""
    memory = {}
    current_addr = 0
    
    with open(filename, 'r') as f:
        for line in f:
            line = line.strip()
            if not line.startswith(':'):
                continue
            
            # Parse hex record
            byte_count = int(line[1:3], 16)
            addr = int(line[3:7], 16)
            record_type = int(line[7:9], 16)
            data = line[9:9 + byte_count * 2]
            checksum = int(line[9 + byte_count * 2:11 + byte_count * 2], 16)
            
            if record_type == 0x00:  # Data record
                for i in range(0, len(data), 2):
                    memory[current_addr + addr] = int(data[i:i+2], 16)
                    addr += 1
            elif record_type == 0x02:  # Extended Segment Address
                current_addr = int(data, 16) * 16
            elif record_type == 0x04:  # Extended Linear Address
                current_addr = int(data, 16) * 65536
            elif record_type == 0x01:  # End of File
                break
    
    return memory

def memory_to_binary(memory):
    """Convert memory dict to binary with proper padding"""
    if not memory:
        return b''
    
    min_addr = min(memory.keys())
    max_addr = max(memory.keys())
    
    result = bytearray(max_addr - min_addr + 1)
    for addr, byte in memory.items():
        result[addr - min_addr] = byte
    
    return bytes(result), min_addr

def convert_to_uf2(file_content, start_addr):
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
            flags, start_addr + ptr, 256, blockno, numblocks, familyid)
        outp += [hd, chunk, datapadding, struct.pack(b"<I", UF2_MAGIC_END)]
    return b"".join(outp)

def main():
    if len(sys.argv) != 3:
        print("Usage: uf2conv_hex.py <input.hex> <output.uf2>")
        sys.exit(1)

    memory = parse_hex_file(sys.argv[1])
    binary, start_addr = memory_to_binary(memory)
    
    print(f"Binary size: {len(binary)} bytes, start address: 0x{start_addr:08X}")
    
    outbuf = convert_to_uf2(binary, start_addr)

    with open(sys.argv[2], "wb") as f:
        f.write(outbuf)

    print(f"Created {sys.argv[2]} ({len(outbuf)} bytes)")

if __name__ == "__main__":
    main()

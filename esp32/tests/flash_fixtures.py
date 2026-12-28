"""Synthetic flash fixtures shared by existing-slot update tests."""
import base64
import hashlib
import struct
import zlib
from launcher_layout import FLASH_BYTES, encode_table


def make_image(size=256):
    header = bytearray(24)
    header[0], header[1], header[23] = 0xe9, 1, 1
    struct.pack_into('<H', header, 12, 9)
    segment = bytearray(b'X' * size)
    segment[:256] = bytes(256)
    struct.pack_into('<I', segment, 0, 0xabcd5432)
    segment[16:21], segment[48:53] = b'test\0', b'Test\0'
    data = bytes(header) + struct.pack('<II', 0x3c000020, len(segment)) + segment
    checksum = 0xef
    for byte in segment:
        checksum ^= byte
    data += bytes(15 - len(data) % 16) + bytes([checksum])
    return data + hashlib.sha256(data).digest()


def make_flash(parts, sequence=58, state=0xffffffff):
    data = bytearray(bytes(range(256)) * (FLASH_BYTES // 256))
    data[0x8000:0x9000] = encode_table(parts)
    small_app = make_image()
    for p in parts:
        if p.type == 0:
            data[p.offset:p.offset + len(small_app)] = small_app
        if p.type == 1 and p.subtype == 0:
            data[p.offset:p.end] = b'\xff' * p.size
            for at in (p.offset, p.offset + 0x1000):
                struct.pack_into('<I', data, at, sequence)
                data[at + 4:at + 24] = b'preserve-select-tag!'
                struct.pack_into('<II', data, at + 24, state,
                                 zlib.crc32(data[at:at + 4], 0xffffffff))
    assert len(data) == FLASH_BYTES
    return bytes(data)


def finish_footer(data):
    data[-64:] = bytes(64)
    data[-64:-56] = b'IZ2SPAY1'
    struct.pack_into('<II', data, len(data) - 56, 1, len(data))
    data[-48:-16] = hashlib.sha256(data[:-64]).digest()
    return bytes(data)


def make_payload():
    data = bytearray(b'\xff' * 0x200000)
    for offset, raw in ((0, b'template fixture'), (0x180000, b'installer fixture')):
        blob = base64.b64encode(raw)
        struct.pack_into('<I', data, offset, len(blob))
        data[offset + 4:offset + 4 + len(blob)] = blob
    return finish_footer(data)

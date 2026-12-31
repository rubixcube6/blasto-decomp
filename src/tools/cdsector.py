#!/usr/bin/env python3
"""CD-ROM MODE2/2352 sector encoder: sync+header, EDC (CRC), ECC (P/Q RS).

Ported from cdrdao's trackdb/lec.cc (GPL) — the canonical yellow-book
layered-error-correction implementation used by every PSX mastering chain.
"""

SS = 2352

# ---- GF(2^8) over poly x^8+x^4+x^3+x^2+1 (0x11D) ----
_ILOG = [0] * 512
_LOG = [0] * 256
_b = 1
for _l in range(255):
    _LOG[_b] = _l
    _ILOG[_l] = _b
    _b <<= 1
    if _b & 0x100:
        _b ^= 0x11D
for _l in range(255, 512):
    _ILOG[_l] = _ILOG[_l - 255]


def _div(a, b):
    if a == 0:
        return 0
    s = _LOG[a] - _LOG[b]
    if s < 0:
        s += 255
    return _ILOG[s]


# ---- Q/P parity coefficients (solved parity-check matrix) ----
_HELP0 = [1] * 45
_HELP1 = [_ILOG[44 - j] for j in range(45)]
_Q1 = [(a ^ b) for a, b in zip(_HELP1, _HELP0)]
_Q1 = [_div(q, _Q1[43]) for q in _Q1]
_Q0 = [(_HELP0[j] ^ _div(_HELP1[j], _ILOG[1])) for j in range(45)]
_Q0 = [_div(q, _Q0[44]) for q in _Q0]

_T = [[0] * 256 for _ in range(43)]
for _j in range(43):
    for _i in range(1, 256):
        _T[_j][_i] = _ILOG[_LOG[_i] + _LOG[_Q0[_j]]] | \
                     (_ILOG[_LOG[_i] + _LOG[_Q1[_j]]] << 8)

# ---- EDC table: reflected CRC32, poly 0x8001801B ----


def _mirror(v, n):
    r = 0
    for _ in range(n):
        r = (r << 1) | (v & 1)
        v >>= 1
    return r


_EDC = []
for _i in range(256):
    _r = _mirror(_i, 8) << 24
    for _ in range(8):
        _r = ((_r << 1) ^ 0x8001801B) & 0xFFFFFFFF if _r & 0x80000000 \
             else (_r << 1) & 0xFFFFFFFF
    _EDC.append(_mirror(_r, 32))


def edc32(data):
    c = 0
    for b in data:
        c = _EDC[(c ^ b) & 0xFF] ^ (c >> 8)
    return c


def _bcd(n):
    return ((n // 10) << 4) | (n % 10)


def sync_header(sec, lba, mode):
    sec[0:12] = b"\x00" + b"\xff" * 10 + b"\x00"
    adr = lba + 150
    sec[12] = _bcd(adr // 4500)
    sec[13] = _bcd((adr // 75) % 60)
    sec[14] = _bcd(adr % 75)
    sec[15] = mode


def _P_parity(sec):
    # 43 columns x 24 rows over sec[12..2075], 2-byte interleave
    for i in range(43):
        base = 12 + i * 2
        lo = hi = 0
        for j in range(19, 43):
            p = base + (j - 19) * 86
            t0 = _T[j][sec[p]]
            t1 = _T[j][sec[p + 1]]
            lo ^= t0
            hi ^= t1
        sec[2162 + i * 2] = lo & 0xFF
        sec[2163 + i * 2] = hi & 0xFF
        sec[2076 + i * 2] = lo >> 8
        sec[2077 + i * 2] = hi >> 8


def _Q_parity(sec):
    # 26 diagonals of 43 words over sec[12..2247], stride 44 words mod 1118
    for i in range(26):
        base = 12 + i * 86
        lo = hi = 0
        p = base
        for j in range(43):
            lo ^= _T[j][sec[p]]
            hi ^= _T[j][sec[p + 1]]
            p += 88
            if p >= 2248:
                p -= 2236
        sec[2300 + i * 2] = lo & 0xFF
        sec[2301 + i * 2] = hi & 0xFF
        sec[2248 + i * 2] = lo >> 8
        sec[2249 + i * 2] = hi >> 8


def form1_sector(lba, data2048, endmark=False, submode=None):
    """MODE2 FORM1 sector: subhdr 00000800 (0x89 on last-of-file), 2048 data,
    EDC, P/Q ECC. Header is zeroed during ECC computation then written."""
    sm = submode if submode is not None else (0x89 if endmark else 0x08)
    sec = bytearray(SS)
    sec[16:24] = bytes((0, 0, sm, 0, 0, 0, sm, 0))
    sec[24:24 + 2048] = data2048
    crc = edc32(sec[16:2072])
    sec[2072:2076] = crc.to_bytes(4, "little")
    _P_parity(sec)
    _Q_parity(sec)
    sync_header(sec, lba, 2)
    return bytes(sec)


def zero_sector(lba):
    sec = bytearray(SS)
    sync_header(sec, lba, 2)
    return bytes(sec)

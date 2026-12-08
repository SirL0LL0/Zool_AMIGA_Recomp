"""Zool '*FUNGUS*' decruncher, a 1:1 port of the loader routine at $70530.
decrunch(mem, a0, a1): mem is a bytearray addressed from 0; a0 = where the crunched
block starts (marker searched forward from here), a1 = destination start."""

M32 = 0xFFFFFFFF


def l32(m, a):
    return int.from_bytes(m[a:a + 4], "big")


def decrunch(mem, a0, a1):
    d0m = 0x2A46554E  # '*FUN'
    d1m = 0x4755532A  # 'GUS*'
    while True:   # cmp.l (A0)+,D0 ... cmp.l (A0)+,D1 (a failed GUS check consumes that long)
        v = l32(mem, a0); a0 += 4
        if v != d0m:
            continue
        v = l32(mem, a0); a0 += 4
        if v == d1m:
            break
    a0 -= 8
    a0 -= 4; a2 = (l32(mem, a0) + a1) & M32
    a0 -= 4; d0 = l32(mem, a0)
    a0 -= 4; d4 = l32(mem, a0)
    a0 -= 4; d5 = l32(mem, a0)
    a0 -= 4; d6 = l32(mem, a0)
    a0 -= 4; d7 = l32(mem, a0)
    st = [d0, d4, d5, d6, d7, a0]

    def bit():
        d0, d4, d5, d6, d7, a0 = st
        c = d0 >> 31
        d0 = (d0 << 1) & M32
        if d0 == 0:
            d0, d4, d5, d6 = d4, d5, d6, d7
            a0 -= 4
            d7 = l32(mem, a0)
            c = d0 >> 31
            d0 = ((d0 << 1) | 1) & M32
        st[:] = [d0, d4, d5, d6, d7, a0]
        return c

    def bits(n):
        v = 0
        for _ in range(n):
            v = ((v << 1) | bit()) & 0xFFFF
        return v

    def copy(d3, off):
        nonlocal a2
        a3 = a2 + off + 1
        for _ in range(d3 + 1):
            a3 -= 1; a2 -= 1
            mem[a2] = mem[a3]

    def literals(d3):
        nonlocal a2
        for _ in range(d3 + 1):
            v = bits(8)
            a2 -= 1
            mem[a2] = v & 0xFF

    while True:
        if bit():
            d2 = bits(2)
            if d2 < 2:
                copy(2 + d2, bits(9 + d2))
            elif d2 == 3:
                literals(8 + bits(8))
            else:
                d3 = bits(8)
                copy(d3, bits(12))
        else:
            if bit():
                literals(bits(3))
            else:
                copy(1, bits(8))
        if not (a1 < a2):
            break
    return a2

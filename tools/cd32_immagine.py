"""Immagine del CD32: l'eseguibile `zool` della traccia dati, rilocato a un indirizzo fisso.

uso: python -I tools/cd32_immagine.py <traccia01.bin> <uscita.bin> [base esadecimale, $20000]

L'eseguibile ha un solo hunk (CODE, in chip) con le rilocazioni verso se stesso: si carica a `base`
in 2 MB di chip RAM e si applicano le HUNK_RELOC32.  In testa i vettori (SSP, PC = base) come
le immagini dei floppy.  Stampa base, lunghezza, BSS e il CRC32 del risultato."""
import struct
import sys
import zlib


def estrai(bin_, nome):
    f = open(bin_, 'rb')

    def settore(n):
        f.seek(n * 2352 + 16)
        return f.read(2048)

    def leggi(lba, lun):
        d = bytearray()
        n = lba
        while len(d) < lun:
            d += settore(n)
            n += 1
        return bytes(d[:lun])

    root = settore(16)[156:156 + 34]
    d = leggi(struct.unpack('<I', root[2:6])[0], struct.unpack('<I', root[10:14])[0])
    i = 0
    while i < len(d):
        l = d[i]
        if l == 0:
            i = (i // 2048 + 1) * 2048
            continue
        r = d[i:i + l]
        n = r[33:33 + r[32]].decode('latin-1').split(';')[0]
        if n.lower() == nome:
            return leggi(struct.unpack('<I', r[2:6])[0], struct.unpack('<I', r[10:14])[0])
        i += l
    raise SystemExit('non trovo ' + nome)


def hunk(d, base):
    be = lambda o: struct.unpack('>I', d[o:o + 4])[0]
    assert be(0) == 0x3F3
    i = 8
    n, primo, ultimo = be(i), be(i + 4), be(i + 8)
    i += 12
    misure = [(be(i + 4 * k) & 0x3FFFFFFF) * 4 for k in range(ultimo - primo + 1)]
    i += 4 * len(misure)
    assert len(misure) == 1, 'previsto un solo hunk'
    mem = bytearray(misure[0])
    rilocazioni = 0
    while i < len(d):
        t = be(i) & 0x3FFFFFFF
        i += 4
        if t in (0x3E9, 0x3EA):
            l = be(i) * 4
            i += 4
            mem[:l] = d[i:i + l]
            i += l
        elif t == 0x3EB:
            i += 4
        elif t == 0x3EC:
            while True:
                c = be(i)
                i += 4
                if c == 0:
                    break
                bersaglio = be(i)
                i += 4
                assert bersaglio == 0
                for _ in range(c):
                    o = be(i)
                    i += 4
                    v = struct.unpack('>I', mem[o:o + 4])[0]
                    mem[o:o + 4] = struct.pack('>I', (v + base) & 0xFFFFFFFF)
                    rilocazioni += 1
        elif t == 0x3F2:
            pass
        else:
            raise SystemExit('hunk sconosciuto %X' % t)
    return mem, rilocazioni


def main():
    bin_, uscita = sys.argv[1], sys.argv[2]
    base = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x20000
    eseguibile = estrai(bin_, 'zool')
    mem, n_ril = hunk(eseguibile, base)
    img = bytearray(0x200000)
    img[base:base + len(mem)] = mem
    img[0:4] = struct.pack('>I', base - 0x100)     # SSP: sotto il programma
    img[4:8] = struct.pack('>I', base)             # PC: l'inizio dell'hunk
    open(uscita, 'wb').write(img)
    print('base $%X, hunk $%X byte (fino a $%X), %d rilocazioni, CRC %08X' %
          (base, len(mem), base + len(mem), n_ril, zlib.crc32(img) & 0xFFFFFFFF))


main()

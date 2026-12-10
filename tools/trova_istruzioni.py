"""Ritrova istruzioni AGA in un'altra immagine cercando lo stesso testo disassemblato vicino a un punto previsto.

uso: python -I tools/trova_istruzioni.py <aga.bin> <altra.bin> <cpu dell'altra: 68000|68020> <aga:spostamento> ...

Per ogni coppia (indirizzo AGA esadecimale, spostamento previsto esadecimale con segno) disassembla
l'istruzione AGA e cerca nell'altra immagine, entro $100 byte dal punto previsto, un'istruzione con lo
stesso testo (gli indirizzi assoluti non contano: si confronta il mnemonico e gli immediati).  Stampa
il punto trovato o le istruzioni vicine se non c'e' (per esempio un immediato diventato una variabile)."""
import os
import re
import subprocess
import sys

DIS = os.environ.get("DIS68K", "dis68k")   # the disassembler (environment variable DIS68K)


def disasm(img, da, a, cpu):
    out = subprocess.run([DIS, img, '0', hex(da), hex(a), cpu], capture_output=True, text=True).stdout
    righe = []
    for r in out.splitlines():
        m = re.match(r'([0-9A-F]{6})\s+(?:[0-9A-F]{4}\s?)+\s+(.*)', r)
        if m:
            righe.append((int(m.group(1), 16), m.group(2).strip()))
    return righe


def forma(testo):
    """il testo senza gli indirizzi assoluti ($xxxxx.l) e gli spazi"""
    t = re.sub(r'\$[0-9a-f]+\.l', 'ABS', testo.lower())
    t = re.sub(r';.*', '', t)
    return re.sub(r'\s+', ' ', t).strip()


def main():
    aga, altra, cpu = sys.argv[1], sys.argv[2], sys.argv[3]
    for arg in sys.argv[4:]:
        a, sp = arg.split(':')
        a = int(a, 16)
        sp = int(sp, 16) if not sp.startswith('-') else -int(sp[1:], 16)
        r = disasm(aga, a, a + 2, '68000')
        if not r:
            print('$%06X: non disassemblo' % a)
            continue
        cerca = forma(r[0][1])
        prev = a + sp
        vicine = disasm(altra, max(0, prev - 0x100), prev + 0x100, cpu)
        trovate = [p for p, t in vicine if forma(t) == cerca]
        if trovate:
            migliore = min(trovate, key=lambda p: abs(p - prev))
            print('$%06X %-34s -> $%06X%s' % (a, r[0][1], migliore, '' if len(trovate) == 1 else '  (%d)' % len(trovate)))
        else:
            print('$%06X %-34s -> ?  vicino: %s' % (a, r[0][1], ' | '.join(t for p, t in vicine if abs(p - prev) < 12)))


main()

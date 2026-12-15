"""Controlla una traduzione di indirizzi: per ogni coppia vecchio -> nuovo confronta l'istruzione nelle due immagini
(dis68k, variabile DIS68K) a meno degli indirizzi assoluti.

uso: python -I tools/verifica_traduzione.py <vecchia.bin> <nuova.bin> <vecchio:nuovo> ...   (esadecimali)"""
import os
import re
import subprocess
import sys

DIS = os.environ.get("DIS68K", "dis68k")


def istruzione(img, a):
    out = subprocess.run([DIS, img, "0", hex(a), hex(a + 2), "68000"], capture_output=True, text=True).stdout
    r = out.splitlines()[0] if out else ""
    return r[27:].strip() if len(r) > 27 else "?"


def norma(t):
    return re.sub(r"\$[0-9a-fA-F]{4,}", "$A", t)


if __name__ == "__main__":
    v, n = sys.argv[1], sys.argv[2]
    male = 0
    for c in sys.argv[3:]:
        a, b = (int(x, 16) for x in c.split(":"))
        x, y = istruzione(v, a), istruzione(n, b)
        ok = norma(x) == norma(y)
        male += not ok
        if not ok or "-v" in os.environ.get("VERIFICA", ""):
            print("%s %06X %-40s %06X %s" % ("ok " if ok else "NO ", a, x, b, y))
    print("diverse: %d su %d" % (male, len(sys.argv) - 3))

"""Il C tradotto contro Musashi: stesso input, stesso quadro, si confronta la memoria.

    python tools/confronta_interprete.py 4400 "f:2550,f:4000,j8:4100"   (da build/cmake)

Esegue ZoolRecomp.exe due volte (nativo e ZOOL_INTERPRETA=1) e stampa i byte diversi fuori
dallo stack ($0000-$14FF).  Se ce ne sono, con AMIGA_DUMP=da:a si trova il primo quadro
diverso; di solito e' codice automodificante (vedi documentazione/analisi.md).
L'interprete aggiunge indirizzi a game/funzioni_scoperte.toml: il file viene rimesso com'era.
"""
import os
import subprocess
import sys


def esegui(quadri, ingressi, interpreta):
    # sempre 4:3 e senza trucchi: l'interprete non esegue le routine del 16:9 in C e non sa quando si sta
    # giocando (gli agganci di game/zool_spec.c), quindi trucchi.ini cambierebbe solo una delle due partite
    env = dict(os.environ, AMIGA_QUADRI=str(quadri), AMIGA_INGRESSI=ingressi, AMIGA_FORMATO="0", ZOOL_SENZA_TRUCCHI="1")
    env.pop("AMIGA_SCATTA", None)
    if interpreta:
        env["ZOOL_INTERPRETA"] = "1"
    subprocess.run(["./ZoolRecomp.exe"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open("memoria_fine.bin", "rb").read()


def main():
    quadri = int(sys.argv[1])
    ingressi = sys.argv[2] if len(sys.argv) > 2 else ""
    scoperte = os.path.join("..", "..", "game", "funzioni_scoperte.toml")
    copia = open(scoperte, "rb").read()
    try:
        a = esegui(quadri, ingressi, False)
        b = esegui(quadri, ingressi, True)
    finally:
        open(scoperte, "wb").write(copia)
    diversi = [i for i in range(0x1500, min(len(a), len(b))) if a[i] != b[i]]
    print("%d byte diversi" % len(diversi), " ".join("$%06X" % x for x in diversi[:30]))
    return 1 if diversi else 0


if __name__ == "__main__":
    sys.exit(main())

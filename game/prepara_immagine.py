"""L'immagine di memoria da cui nasce il C: quella che il loader del disco 1 lascia
prima di `jmp $1002`.

    python game/prepara_immagine.py [build/dischi] [build/zool_mem.bin]

Catena dei loader (tutto dai floppy, vedi documentazione/analisi.md):
  1. bootblock (cilindro 0, AmigaDOS): legge la traccia 2 e la copia a $70000;
  2. loader a $70000: schermate di caricamento (tracce $95-$99), poi il gioco:
     10 + 20 tracce da $73 a $1000, decompresse sul posto ("*FUNGUS*", $70530),
     e jmp $1002;
  3. il gioco ($1002 -> $67B6) cerca il secondo mezzo mega nella ExecBase
     ($3E MaxLocMem, $4E MaxExtMem): con 1 MB di chip usa $80000.

L'immagine e' 1 MB di chip. Qui c'e' una ExecBase finta a $C00 (sotto il gioco, sopra
i vettori) con MaxLocMem = $100000 e MaxExtMem = 0; in testa i vettori per il ricompilatore
(SSP $14EC, PC $1002): all'avvio game/zool_spec.c rimette $4 = $C00.
"""
import os
import sys
import zlib

sys.path.insert(0, os.path.dirname(__file__))
import fungus  # noqa: E402

TRACCIA = 0x1800
CHIP = 0x100000
EXECBASE = 0x00000C00
INGRESSO = 0x1002


def costruisci(cartella_dischi):
    trk = open(os.path.join(cartella_dischi, "zool1.trk"), "rb").read()
    mem = bytearray(CHIP)
    a0, d0 = 0x1000, 0x73
    for _ in range(30):                          # 10 + 20 tracce, come il loader
        mem[a0:a0 + TRACCIA] = trk[d0 * TRACCIA:(d0 + 1) * TRACCIA]
        a0 += TRACCIA
        d0 += 1
    marca = mem.find(b"*FUNGUS*", 0x1000)
    lung = fungus.l32(mem, marca - 4)
    fine = fungus.decrunch(mem, 0x1000, 0x1000)
    if fine != 0x1000:
        raise SystemExit("decompressione finita a $%X invece di $1000" % fine)
    # il gioco decompresso ($54B5C byte) copre tutte le tracce lette: non resta altro
    # vettori per il ricompilatore: SSP e PC.  $4 (la ExecBase) lo rimette game/zool_spec.c
    mem[0:4] = 0x14EC.to_bytes(4, "big")
    mem[4:8] = INGRESSO.to_bytes(4, "big")
    # la protezione col manuale ("please enter the code for window NN", $6980-$6C2E): il ciclo
    # che legge i tasti e confronta il codice diventa un salto al percorso del codice giusto
    # ($6C30: copper del gioco, jsr $B516, poi $6C82).  Toglie anche l'automodifica di $6C2A
    # (un nop scritto da $6AF8 sopra un ILLEGAL) e il ciclo che cancella la memoria.
    assert mem[0x6980:0x6988] == bytes.fromhex("0839000700BFE001")
    mem[0x6980:0x6986] = bytes.fromhex("4EF900006C30")
    mem[EXECBASE + 0x3E:EXECBASE + 0x42] = CHIP.to_bytes(4, "big")
    mem[EXECBASE + 0x4E:EXECBASE + 0x52] = (0).to_bytes(4, "big")
    return mem, lung


def main():
    argomenti = [x for x in sys.argv[1:] if not x.startswith("--")]
    cartella = argomenti[0] if argomenti else os.path.join("build", "dischi")
    uscita = argomenti[1] if len(argomenti) > 1 else os.path.join("build", "zool_mem.bin")
    mem, lung = costruisci(cartella)
    os.makedirs(os.path.dirname(uscita) or ".", exist_ok=True)
    with open(uscita, "wb") as f:
        f.write(mem)
    print("gioco $1000-$%X, ingresso $%X, immagine %d byte, crc32 %08X -> %s"
          % (0x1000 + lung, INGRESSO, len(mem), zlib.crc32(mem) & 0xFFFFFFFF, uscita))


if __name__ == "__main__":
    main()

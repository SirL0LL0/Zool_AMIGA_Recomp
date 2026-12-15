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


def costruisci_ecs(cartella_dischi):
    """La versione ECS (SPS 2426, "Award Winners Gold Edition"): lo stesso trackloader, ma il loader a $70000
    legge 10 + 34 tracce da $5F a $1000, decomprime ("*FUNGUS*"), scrive bra $73B2 a $6FA6 e salta a $1002.
    La protezione col manuale: dopo l'attesa del fuoco a $707C il bne diventa due nop e $7088 jmp $7360
    (come l'ADF rimasterizzato: $705E, $7062 jmp $732E)."""
    trk = open(os.path.join(cartella_dischi, "zool1.trk"), "rb").read()
    mem = bytearray(CHIP)
    for i in range(44):
        mem[0x1000 + i * TRACCIA:0x1000 + (i + 1) * TRACCIA] = trk[(0x5F + i) * TRACCIA:(0x60 + i) * TRACCIA]
    marca = mem.find(b"*FUNGUS*", 0x1000)
    lung = fungus.l32(mem, marca - 4)
    fine = fungus.decrunch(mem, 0x1000, 0x1000)
    if fine != 0x1000:
        raise SystemExit("decompressione finita a $%X invece di $1000" % fine)
    mem[0x6FA6:0x6FAA] = bytes.fromhex("6000040A")
    assert mem[0x7084:0x708E] == bytes.fromhex("6600FFF223FC0001F39C"), mem[0x7084:0x708E].hex()
    mem[0x7084:0x708E] = bytes.fromhex("4E714E714EF900007360")
    # il loader resta a $70000 (traccia 2) e il copper parte dalla sua lista ($703A0): senza, il copper legge
    # quello che c'e' li' (anche i buffer del trackloader) e scrive spazzatura nei registri, INTENA compreso.
    # Lo stato in cui la lascia prima di jmp $1002: puntatori dei piani, DDFSTRT, contatore, colori ($70222)
    mem[0x70000:0x71800] = trk[2 * TRACCIA:3 * TRACCIA]
    mem[0x70464] = 0xFF
    mem[0x703B6] = 0xDC
    for a, v in ((0x703CE, 0x35B8), (0x703D6, 0x5DB8), (0x703DE, 0x85B8), (0x703E6, 0xADB8)):
        mem[a:a + 2] = v.to_bytes(2, "big")
    for i in range(31):
        mem[0x703EA + 4 * i:0x703EC + 4 * i] = mem[0x70222 + 2 * i:0x70224 + 2 * i]
    mem[0:4] = 0x7FFFE.to_bytes(4, "big")
    mem[4:8] = INGRESSO.to_bytes(4, "big")
    return mem, lung


def main():
    argomenti = [x for x in sys.argv[1:] if not x.startswith("--")]
    ecs = "--ecs" in sys.argv
    cartella = argomenti[0] if argomenti else os.path.join("build", "dischi_ecs" if ecs else "dischi")
    uscita = argomenti[1] if len(argomenti) > 1 else os.path.join("build", "ecs_mem.bin" if ecs else "zool_mem.bin")
    mem, lung = costruisci_ecs(cartella) if ecs else costruisci(cartella)
    os.makedirs(os.path.dirname(uscita) or ".", exist_ok=True)
    with open(uscita, "wb") as f:
        f.write(mem)
    print("gioco $1000-$%X, ingresso $%X, immagine %d byte, crc32 %08X -> %s"
          % (0x1000 + lung, INGRESSO, len(mem), zlib.crc32(mem) & 0xFFFFFFFF, uscita))


if __name__ == "__main__":
    main()

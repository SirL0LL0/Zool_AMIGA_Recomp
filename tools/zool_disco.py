"""I due floppy originali di Zool (IPF) -> tracce decodificate.

    python tools/zool_disco.py Dischi_Originali build/dischi

Zool non usa AmigaDOS: solo il cilindro 0 del disco 1 e' AmigaDOS (bootblock + loader).
Tutto il resto e' nel formato del trackloader del gioco (bootblock $232, gioco $5332):

    sync $4489 (x3), parola $5555, poi $C00 parole di dati: ogni parola viene da due
    parole MFM a e b, valore = (a & $5555) + 2*(b & $5555); poi la somma (a 16 bit) delle
    parole di dati e il numero della traccia, codificati allo stesso modo.

Numero di traccia = cilindro*2 + lato logico, e il bit 0 acceso seleziona la testina 0
(SIDE=1 sul CIA-B): la traccia t sta sul lato IPF 1 - t%2.

Uscita: <disco>.trk = 160 tracce da 6144 byte (traccia t all'offset t*$1800). Le tracce
0-1 del disco 1 (AmigaDOS) vanno in <disco>.cil0 (22 settori). Ogni traccia e' verificata
con la sua somma e il suo numero; esce con errore se qualcosa non torna.
"""
import os
import sys
import zlib

sys.path.insert(0, os.path.dirname(__file__))
import floppy  # noqa: E402

TRACCIA = 0x1800
N_TRACCE = 160

# CRC32 dei file IPF originali (SPS): solo questi sono accettati
CRC_DISCHI = {0x8906A485: 1, 0x2163A949: 2,     # SPS release 81
              0x4F08C516: 1, 0x62341012: 2,     # SPS release 83: stesse tracce, bit per bit
              0x56145174: 1, 0xA5C7455A: 2}     # SPS 2426 (ECS, compilation Award Winners Gold Edition)

# tracce vuote o non scritte sui dischi originali (il gioco non le legge)
VUOTE = {1: {0, 1, 159}, 2: {159}}


def decodifica_traccia(raw):
    """(dati, somma calcolata, somma scritta, numero scritto) o None."""
    i = raw.find(b"\x44\x89")
    if i < 0:
        return None
    while raw[i:i + 2] == b"\x44\x89":
        i += 2
    while raw[i:i + 2] != b"\x55\x55":
        i += 2
        if i > len(raw) - 4:
            return None
    i += 2
    if i + 4 * (0xC00 + 2) > len(raw):
        return None

    def parola(o):
        a = int.from_bytes(raw[o:o + 2], "big") & 0x5555
        b = int.from_bytes(raw[o + 2:o + 4], "big") & 0x5555
        return (a + 2 * b) & 0xFFFF

    dati = bytearray()
    s = 0
    for k in range(0xC00):
        v = parola(i + 4 * k)
        dati += v.to_bytes(2, "big")
        s = (s + v) & 0xFFFF
    q = i + 4 * 0xC00
    return bytes(dati), s, parola(q), parola(q + 4)


def disco(percorso):
    """(numero del disco, immagine delle tracce, cilindro 0 AmigaDOS o None, problemi)."""
    crc = zlib.crc32(open(percorso, "rb").read()) & 0xFFFFFFFF
    n = CRC_DISCHI.get(crc)
    if n is None:
        return None, None, None, ["%s: CRC %08X sconosciuto" % (percorso, crc)]
    tracce = floppy.leggi_ipf(percorso)
    img = bytearray(N_TRACCE * TRACCIA)
    problemi = []
    for t in range(N_TRACCE):
        if t in VUOTE[n]:
            continue
        raw = b"".join(tracce.get((t // 2, 1 - t % 2), []))
        r = decodifica_traccia(raw) if raw else None
        if r is None:
            problemi.append("traccia %d illeggibile" % t)
            continue
        dati, s, somma, numero = r
        if s != somma or numero != t:
            problemi.append("traccia %d: somma %04X/%04X, numero %d" % (t, s, somma, numero))
            continue
        img[t * TRACCIA:(t + 1) * TRACCIA] = dati
    cil0 = None
    if n == 1:
        cil0 = bytearray()
        for lato in range(2):
            trovati, pr = floppy.settori_traccia(tracce[(0, lato)])
            problemi += ["cilindro 0 lato %d: %s" % (lato, x) for x in pr]
            for s in range(11):
                if s not in trovati:
                    problemi.append("cilindro 0 lato %d: manca il settore %d" % (lato, s))
                    cil0 += bytes(512)
                else:
                    cil0 += trovati[s][1]
        cil0 = bytes(cil0)
    return n, bytes(img), cil0, problemi


def estrai(cartella, destinazione):
    os.makedirs(destinazione, exist_ok=True)
    trovati = {}
    errori = 0
    for f in sorted(os.listdir(cartella)):
        if not f.lower().endswith(".ipf"):
            continue
        n, img, cil0, problemi = disco(os.path.join(cartella, f))
        for x in problemi:
            print("  ", x)
        errori += len(problemi)
        if n is None:
            continue
        trovati[n] = f
        with open(os.path.join(destinazione, "zool%d.trk" % n), "wb") as u:
            u.write(img)
        if cil0:
            with open(os.path.join(destinazione, "zool1.cil0"), "wb") as u:
                u.write(cil0)
        print("%s: disco %d, %d problemi" % (f, n, len(problemi)))
    for n in (1, 2):
        if n not in trovati:
            print("manca il disco %d" % n)
            errori += 1
    return errori


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    sys.exit(1 if estrai(sys.argv[1], sys.argv[2]) else 0)

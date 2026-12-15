"""Mappa degli indirizzi fra due build dello stesso gioco (es. ECS ADF -> ECS SPS 2426, CD32 PAL -> NTSC).

uso: python -I tools/mappa_build.py <vecchia.bin> <nuova.bin> <da> <a> <uscita.json> [<da_nuova> <a_nuova>]

Disassembla le due immagini (dis68k, variabile DIS68K), toglie gli indirizzi dagli operandi e allinea le due
sequenze di istruzioni (difflib).  Per ogni istruzione allineata: indirizzo vecchio -> nuovo (codice); per gli
operandi assoluti diversi fra le due istruzioni allineate: valore vecchio -> nuovo (dati e salti), a voti.
Il json ha "codice" e "dati": {"0x1234": "0x1256"}.  tools/traduci_indirizzi.py li usa."""
import difflib
import json
import os
import re
import subprocess
import sys
from collections import Counter, defaultdict

DIS = os.environ.get("DIS68K", "dis68k")
NUM = re.compile(r"\$([0-9a-fA-F]+)")


def disassembla(img, da, a):
    out = subprocess.run([DIS, img, "0", hex(da), hex(a), "68000"], capture_output=True, text=True).stdout
    righe = []
    for r in out.splitlines():
        if len(r) < 28:
            continue
        try:
            ind = int(r[:6], 16)
        except ValueError:
            continue
        testo = r[27:].strip()
        nums = [int(x, 16) for x in NUM.findall(testo)]
        norma = NUM.sub(lambda m: "$A" if int(m.group(1), 16) >= 0x400 else m.group(0), testo)
        righe.append((ind, norma, nums, testo))
    return righe


def main():
    vecchia, nuova, da, a, uscita = sys.argv[1:6]
    da, a = int(da, 16), int(a, 16)
    da2, a2 = (int(sys.argv[6], 16), int(sys.argv[7], 16)) if len(sys.argv) > 7 else (da, a)
    v = disassembla(vecchia, da, a)
    n = disassembla(nuova, da2, a2)
    sm = difflib.SequenceMatcher(None, [x[1] for x in v], [x[1] for x in n], autojunk=False)
    codice = {}
    voti = defaultdict(Counter)
    uguali = 0
    for blocco in sm.get_matching_blocks():
        for k in range(blocco.size):
            rv, rn = v[blocco.a + k], n[blocco.b + k]
            codice[rv[0]] = rn[0]
            uguali += 1
            if len(rv[2]) == len(rn[2]):
                for x, y in zip(rv[2], rn[2]):
                    if x >= 0x400:
                        voti[x][y] += 1
    dati = {}
    for x, c in voti.items():
        y, q = c.most_common(1)[0]
        dati[x] = y
    json.dump({"codice": {hex(k): hex(w) for k, w in sorted(codice.items())},
               "dati": {hex(k): hex(w) for k, w in sorted(dati.items())}}, open(uscita, "w"), indent=0)
    print("istruzioni vecchie %d, nuove %d, allineate %d; operandi %d" % (len(v), len(n), uguali, len(dati)))


if __name__ == "__main__":
    main()

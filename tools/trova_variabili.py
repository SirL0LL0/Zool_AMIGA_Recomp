"""Ritrova variabili (indirizzi di dati) dell'immagine AGA in un'altra immagine (ECS, CD32).

uso: python -I tools/trova_variabili.py <aga.bin> <altra.bin> <indirizzo esadecimale> ...

Per ogni variabile cerca nel codice AGA ($1000-$56000) le istruzioni che la usano come operando assoluto
(l'indirizzo a 32 bit in un'estensione), ritrova ogni istruzione nell'altra immagine con i byte attorno
(come tools/trova_indirizzi.py, saltando l'operando) e legge l'operando nello stesso punto.  Stampa il
valore piu' votato e i voti.  Una variabile a byte usata come parola o long puo' dare indirizzi vicini:
conta lo scarto dal valore AGA."""
import struct
import sys
from collections import Counter


def cerca_unico(altra, chiave, maschera):
    """posizione unica di chiave in altra, con i byte dove maschera e' 0 ignorati"""
    fisse = [(i, b) for i, (b, m) in enumerate(zip(chiave, maschera)) if m]
    if len(fisse) < 8:
        return None
    # ancora: il primo pezzo fisso lungo almeno 4 byte
    pezzi, inizio = [], None
    for i in range(len(chiave) + 1):
        dentro = i < len(chiave) and maschera[i]
        if dentro and inizio is None:
            inizio = i
        if not dentro and inizio is not None:
            pezzi.append((inizio, i))
            inizio = None
    pezzi = [p for p in pezzi if p[1] - p[0] >= 4]
    if not pezzi:
        return None
    a, b = max(pezzi, key=lambda p: p[1] - p[0])
    trovati = []
    p = altra.find(chiave[a:b])
    while p >= 0 and len(trovati) < 3:
        base = p - a
        if base >= 0 and all(altra[base + i] == v for i, v in fisse):
            trovati.append(base)
        p = altra.find(chiave[a:b], p + 1)
    return trovati[0] if len(trovati) == 1 else None


def main():
    aga = open(sys.argv[1], 'rb').read()
    altra = open(sys.argv[2], 'rb').read()
    for t in sys.argv[3:]:
        v = int(t, 16)
        pat = struct.pack('>I', v)
        voti = Counter()
        p = aga.find(pat, 0x1000)
        while 0 <= p < 0x56000:
            # finestra di 20 byte attorno all'operando, operando ignorato
            da = p - 8
            chiave = aga[da:da + 20]
            maschera = [0 if 8 <= i < 12 else 1 for i in range(20)]
            # altri operandi assoluti nella finestra (indirizzi $1000-$80000) ignorati anch'essi
            for i in range(0, 17, 2):
                w = struct.unpack('>I', chiave[i:i + 4])[0]
                if 0x1000 <= w < 0x80000 and i != 8:
                    for k in range(i, i + 4):
                        maschera[k] = 0
            q = cerca_unico(altra, chiave, maschera)
            if q is not None:
                voti[struct.unpack('>I', altra[q + 8:q + 12])[0]] += 1
            p = aga.find(pat, p + 2)
        if voti:
            migliore, n = voti.most_common(1)[0]
            print('$%06X -> $%06X  (%d voti su %d: %s)' % (v, migliore, n, sum(voti.values()),
                  ', '.join('$%X:%d' % kv for kv in voti.most_common(4))))
        else:
            print('$%06X -> ?' % v)


main()

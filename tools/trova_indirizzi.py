"""Ritrova indirizzi dell'immagine AGA in un'altra immagine (ECS, CD32) cercando i byte che li seguono.

uso: python -I tools/trova_indirizzi.py <aga.bin> <altra.bin> <indirizzo esadecimale> ...

Per ogni indirizzo prova finestre di 24, 16, 12, 8 byte da li' in avanti (poi anche da un po' prima):
stampa l'indirizzo trovato se la finestra compare una volta sola, '?' se compare piu' volte o mai.
Le istruzioni con indirizzi assoluti cambiano fra le versioni: per quelle la finestra piu' corta
o spostata puo' bastare."""
import sys


def trova(aga, altra, a):
    for lun in (24, 16, 12, 8):
        for prima in (0, 2, 4, 6, 8):
            k = aga[a - prima:a - prima + lun]
            if len(set(k)) < 4:
                continue
            p = altra.find(k)
            if p >= 0 and altra.find(k, p + 1) < 0:
                return p + prima, lun, prima
    return None


def main():
    aga = open(sys.argv[1], 'rb').read()
    altra = open(sys.argv[2], 'rb').read()
    for t in sys.argv[3:]:
        a = int(t, 16)
        r = trova(aga, altra, a)
        if r:
            print('$%06X -> $%06X  (%+X, %d byte, da -%d)' % (a, r[0], r[0] - a, r[1], r[2]))
        else:
            print('$%06X -> ?' % a)


main()

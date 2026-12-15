"""Traduce indirizzi con la mappa di tools/mappa_build.py.

uso: python -I tools/traduci_indirizzi.py <mappa.json> <indirizzo esadecimale> ...

Per ogni indirizzo: 'codice' se e' l'inizio di un'istruzione allineata, 'dati' se compare come operando
assoluto, altrimenti l'istruzione allineata piu' vicina prima (con lo stesso scarto: '~')."""
import bisect
import json
import sys


def carica(p):
    m = json.load(open(p))
    c = {int(k, 16): int(v, 16) for k, v in m["codice"].items()}
    d = {int(k, 16): int(v, 16) for k, v in m["dati"].items()}
    return c, d, sorted(c)


def traduci(mappa, a):
    c, d, chiavi = mappa
    if a in c:
        return c[a], "codice"
    if a in d:
        return d[a], "dati"
    i = bisect.bisect_right(chiavi, a) - 1
    if i >= 0:
        k = chiavi[i]
        return c[k] + (a - k), "~%X" % k
    return None, "?"


if __name__ == "__main__":
    m = carica(sys.argv[1])
    for t in sys.argv[2:]:
        a = int(t, 16)
        b, come = traduci(m, a)
        print("%06X -> %s  (%s)" % (a, "%06X" % b if b is not None else "?", come))

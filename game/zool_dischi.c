/* zool_dischi.c - i due floppy originali (IPF) dentro il programma.
 *
 * Quello che fanno tools/zool_disco.py e game/prepara_immagine.py, in C, quando nel launcher si
 * sceglie un disco: dal file scelto si cercano i due dischi di Zool nella stessa cartella
 * (riconosciuti dal CRC32), si decodificano le 160 tracce del trackloader del gioco (le legge
 * game/zool_spec.c) e si costruisce l'immagine della memoria che il loader del disco 1 lascia
 * prima di `jmp $1002` (30 tracce da $73 a $1000, decompresse con "*FUNGUS*"), con la protezione
 * del manuale tolta.  L'immagine deve avere il CRC di quella da cui nasce il C generato.
 *
 * IPF (CAPS/SPS): record CAPS/INFO/IMGE/DATA big-endian; per ogni traccia i blocchi (32 byte) e
 * gli elementi sync/data/gap/raw: sync e raw sono gia' celle MFM, data e gap byte da codificare
 * (i bit di clock restano a zero: il decodificatore li maschera).
 *
 * Traccia del gioco: sync $4489 (x3), $5555, poi $C00 parole: ogni parola da due parole MFM a e b,
 * valore = (a & $5555) + 2*(b & $5555); poi la somma a 16 bit e il numero della traccia.  La
 * traccia t sta sul lato IPF 1 - t%2 del cilindro t/2. */
#include "amiga_disco.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRACCIA   0x1800
#define N_TRACCE  160
#define CHIP      0x100000u
#define EXECBASE  0xC00u
#define INGRESSO  0x1002u

/* le tracce decodificate dei due dischi (160 x $1800): le usa game/zool_spec.c */
uint8_t *g_zool_tracce[3];

/* i dischi conosciuti: CRC32 del file, numero del disco, versione del gioco (amiga_codice.h) */
static const struct { uint32_t crc; int disco; const char *versione; } s_dischi[] = {
    { 0x8906A485u, 1, "aga" }, { 0x2163A949u, 2, "aga" },     /* IPF, SPS release 81 */
    { 0x4F08C516u, 1, "aga" }, { 0x62341012u, 2, "aga" },     /* IPF, SPS release 83: stesse tracce */
    { 0x56145174u, 1, "ecs" }, { 0xA5C7455Au, 2, "ecs" },     /* IPF, SPS 2426 (ECS, Award Winners Gold Edition) */
    { 0xCC517093u, 1, "cd32" },                                  /* il .cue del CD europeo (redump, PAL) */
    { 0xB6EDA195u, 1, "cd32us" },                                /* il .cue del CD americano (redump, NTSC) */
};
#define N_DISCHI ((int)(sizeof s_dischi / sizeof s_dischi[0]))

uint32_t amiga_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

int amiga_disco_tipo(uint32_t crc) {
    for (int i = 0; i < N_DISCHI; i++) if (s_dischi[i].crc == crc) return s_dischi[i].disco;
    return 0;
}
const char *amiga_disco_versione(uint32_t crc) {
    for (int i = 0; i < N_DISCHI; i++) if (s_dischi[i].crc == crc) return s_dischi[i].versione;
    return NULL;
}
uint32_t amiga_disco_crc(int indice) { return indice >= 0 && indice < N_DISCHI ? s_dischi[indice].crc : 0; }

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static uint8_t *leggi_tutto(const char *percorso, size_t *n) {
    FILE *f = fopen(percorso, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = l > 0 ? malloc((size_t)l) : NULL;
    if (d && fread(d, 1, (size_t)l, f) != (size_t)l) { free(d); d = NULL; }
    fclose(f);
    if (d) *n = (size_t)l;
    return d;
}

/* ------------------------------------------------------------ cartella */

#ifdef _WIN32
#include <windows.h>
#endif

/* la cartella di un percorso (con la barra finale), "" se non ne ha */
static void cartella_di(const char *file, char *out, size_t n) {
    snprintf(out, n, "%s", file);
    char *b1 = strrchr(out, '/'), *b2 = strrchr(out, '\\');
    char *b = b1 > b2 ? b1 : b2;
    if (b) b[1] = 0; else out[0] = 0;
}

/* la versione di un file (NULL se non e' un disco conosciuto) */
int zool_cd32_riconosci(const char *file);
static int e_un_cue(const char *p) {
    size_t n = strlen(p);
    return n > 4 && (!strcmp(p + n - 4, ".cue") || !strcmp(p + n - 4, ".CUE"));
}
const char *amiga_disco_versione_file(const char *p) {
    size_t n;
    uint8_t *d = leggi_tutto(p, &n);
    if (!d) return NULL;
    const char *v = amiga_disco_versione(amiga_crc32(d, n));
    free(d);
    /* un .cue scritto diversamente (altre fine riga): il CD si riconosce dal suo eseguibile */
    if (!v && e_un_cue(p)) { int c = zool_cd32_riconosci(p); if (c) v = c == 2 ? "cd32us" : "cd32"; }
    return v;
}

/* i dischi della versione `versione` (NULL: quella del primo trovato) nella cartella, IPF e CUE:
 * percorsi[0] = disco 1, [1] = disco 2 */
static int cerca(const char *cartella, const char *versione, char percorsi[AMIGA_DISCHI][512]) {
    int trovati = 0;
#ifdef _WIN32
    static const char *const tipi[] = { "*.ipf", "*.cue" };
    for (int k = 0; k < 2; k++) {
        char schema[600];
        snprintf(schema, sizeof schema, "%s%s", cartella, tipi[k]);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(schema, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            char p[600];
            snprintf(p, sizeof p, "%s%s", cartella, fd.cFileName);
            size_t n;
            uint8_t *d = leggi_tutto(p, &n);
            if (!d) continue;
            uint32_t crc = amiga_crc32(d, n);
            free(d);
            int t = amiga_disco_tipo(crc);
            const char *v = amiga_disco_versione(crc);
            if (!v && e_un_cue(p)) { int c = zool_cd32_riconosci(p); if (c) { v = c == 2 ? "cd32us" : "cd32"; t = 1; } }
            if (!v || (versione && strcmp(v, versione))) continue;
            /* senza versione chiesta: quella dei dischi gia' trovati */
            for (int j = 0; j < 2 && !versione; j++)
                if (percorsi[j][0]) versione = amiga_disco_versione_file(percorsi[j]);
            if (versione && strcmp(v, versione)) continue;
            if (t >= 1 && t <= 2 && !percorsi[t - 1][0]) { snprintf(percorsi[t - 1], 512, "%s", p); trovati++; }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    (void)cartella; (void)versione; (void)percorsi;
#endif
    return trovati;
}

/* il file con quel CRC (IPF o CUE) nella cartella (senza sottocartelle) */
static int cerca_crc_qui(const char *cartella, uint32_t crc, char percorso[512]) {
#ifdef _WIN32
    static const char *const tipi[] = { "*.ipf", "*.cue" };
    for (int k = 0; k < 2; k++) {
        char schema[600];
        snprintf(schema, sizeof schema, "%s%s", cartella, tipi[k]);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(schema, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            char p[600];
            snprintf(p, sizeof p, "%s%s", cartella, fd.cFileName);
            size_t n;
            uint8_t *d = leggi_tutto(p, &n);
            if (!d) continue;
            uint32_t c = amiga_crc32(d, n);
            free(d);
            if (c == crc) { snprintf(percorso, 512, "%s", p); FindClose(h); return 1; }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    (void)cartella; (void)crc; (void)percorso;
#endif
    return 0;
}

/* ... o in una sua sottocartella (originals/<uscita>/...) */
int amiga_disco_cerca_crc(const char *cartella, uint32_t crc, char percorso[512]) {
    if (cerca_crc_qui(cartella, crc, percorso)) return 1;
#ifdef _WIN32
    char schema[600];
    snprintf(schema, sizeof schema, "%s*", cartella);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(schema, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int trovato = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
        char sotto[600];
        snprintf(sotto, sizeof sotto, "%s%s/", cartella, fd.cFileName);
        if (strlen(sotto) < 480 && cerca_crc_qui(sotto, crc, percorso)) { trovato = 1; break; }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return trovato;
#else
    return 0;
#endif
}

int amiga_disco_cerca(const char *cartella, char percorsi[AMIGA_DISCHI][512]) {
    return cerca(cartella, NULL, percorsi);
}

int amiga_disco_cerca_versione(const char *cartella, const char *versione, char percorsi[AMIGA_DISCHI][512]) {
    return cerca(cartella, versione, percorsi);
}

/* ------------------------------------------------------------ IPF */

typedef struct { uint8_t *b; size_t n, cap; } mfm_t;

static void metti(mfm_t *m, uint8_t v) {
    if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 16384; m->b = realloc(m->b, m->cap); }
    m->b[m->n++] = v;
}
static void codifica(mfm_t *m, uint8_t v) {         /* solo i bit dei dati (posizioni dispari) */
    uint16_t c = 0;
    for (int i = 0; i < 8; i++) if (v >> i & 1) c |= (uint16_t)(1u << (i * 2));
    metti(m, (uint8_t)(c >> 8));
    metti(m, (uint8_t)c);
}

static int blocchi(const uint8_t *corpo, size_t n_corpo, uint32_t nblocchi, mfm_t *m) {
    for (uint32_t b = 0; b < nblocchi; b++) {
        if ((size_t)(b + 1) * 32 > n_corpo) return 0;
        const uint8_t *d = corpo + b * 32;
        uint32_t flag = be32(d + 20), p = be32(d + 28);
        for (;;) {
            if (p >= n_corpo) return 0;
            uint8_t testa = corpo[p++];
            if (!testa) break;
            int tipo = testa & 0x1F, nb = testa >> 5;
            uint32_t conta = 0;
            for (int i = 0; i < nb; i++) conta = conta << 8 | corpo[p++];
            if (flag & 4) conta = (conta + 7) / 8;              /* lunghezza in bit */
            if (p + conta > n_corpo) return 0;
            for (uint32_t i = 0; i < conta; i++) {
                if (tipo == 1 || tipo == 4) metti(m, corpo[p + i]);
                else if (tipo == 2 || tipo == 3) codifica(m, corpo[p + i]);
                else return 0;
            }
            p += conta;
        }
    }
    return 1;
}

static uint16_t parola(const uint8_t *r, size_t o) {
    uint16_t a = (uint16_t)(r[o] << 8 | r[o + 1]) & 0x5555, b = (uint16_t)(r[o + 2] << 8 | r[o + 3]) & 0x5555;
    return (uint16_t)(a + 2 * b);
}

/* una traccia del gioco dalle celle MFM; 1 = buona (somma e numero) */
static int traccia_del_gioco(const uint8_t *r, size_t n, int t, uint8_t *dati) {
    size_t i = 0;
    while (i + 1 < n && !(r[i] == 0x44 && r[i + 1] == 0x89)) i += 2;
    if (i + 1 >= n) return 0;
    while (i + 1 < n && r[i] == 0x44 && r[i + 1] == 0x89) i += 2;
    while (i + 1 < n && !(r[i] == 0x55 && r[i + 1] == 0x55)) { i += 2; if (i > n - 4) return 0; }
    i += 2;
    if (i + 4 * (0xC00 + 2) > n) return 0;
    uint16_t s = 0;
    for (int k = 0; k < 0xC00; k++) {
        uint16_t v = parola(r, i + 4 * (size_t)k);
        dati[2 * k] = (uint8_t)(v >> 8);
        dati[2 * k + 1] = (uint8_t)v;
        s = (uint16_t)(s + v);
    }
    size_t q = i + 4 * 0xC00;
    return parola(r, q) == s && parola(r, q + 4) == t;
}

/* le 160 tracce di un disco IPF (le vuote restano a zero); NULL + errore */
static uint8_t *tracce_ipf(const char *percorso, int disco, char *err, size_t ne) {
    size_t n;
    uint8_t *d = leggi_tutto(percorso, &n);
    if (!d || n < 12 || memcmp(d, "CAPS", 4)) {
        snprintf(err, ne, "%s: non e' un IPF", percorso);
        free(d);
        return NULL;
    }
    /* per chiave: cilindro, lato, blocchi (IMGE) */
    static int32_t cil[2048], lato[2048];
    static uint32_t nbl[2048];
    for (int i = 0; i < 2048; i++) cil[i] = -1;
    uint8_t *img = calloc(1, N_TRACCE * TRACCIA);
    int buone = 0, attese = 0;
    for (int t = 0; t < N_TRACCE; t++) {
        /* vuote o non scritte sui dischi originali (il gioco non le legge) */
        int vuota = disco == 1 ? (t <= 1 || t == 159) : t == 159;
        if (!vuota) attese++;
    }
    size_t p = 0;
    while (p + 12 <= n) {
        uint32_t lung = be32(d + p + 4);
        if (!memcmp(d + p, "IMGE", 4) && p + 12 + 56 <= n) {
            uint32_t chiave = be32(d + p + 12 + 13 * 4);
            if (chiave < 2048) {
                cil[chiave] = (int32_t)be32(d + p + 12);
                lato[chiave] = (int32_t)be32(d + p + 16);
                nbl[chiave] = be32(d + p + 12 + 10 * 4);
            }
        } else if (!memcmp(d + p, "DATA", 4) && p + 28 <= n) {
            uint32_t dim = be32(d + p + 12), crc = be32(d + p + 20), chiave = be32(d + p + 24);
            if (p + 28 + dim > n || amiga_crc32(d + p + 28, dim) != crc) {
                snprintf(err, ne, "%s: dati rovinati", percorso);
                free(d); free(img);
                return NULL;
            }
            if (chiave < 2048 && cil[chiave] >= 0) {
                int t = cil[chiave] * 2 + (1 - lato[chiave]);   /* la traccia logica su questo lato */
                if (t >= 0 && t < N_TRACCE) {
                    mfm_t m = { 0 };
                    if (blocchi(d + p + 28, dim, nbl[chiave], &m) && m.n &&
                        traccia_del_gioco(m.b, m.n, t, img + (size_t)t * TRACCIA))
                        buone++;
                    free(m.b);
                }
            }
            p += 28 + dim;
            continue;
        }
        if (lung < 12) break;
        p += lung;
    }
    free(d);
    if (buone < attese) {
        snprintf(err, ne, "%s: %d tracce lette su %d", percorso, buone, attese);
        free(img);
        return NULL;
    }
    return img;
}

/* ------------------------------------------------------------ "*FUNGUS*" (il loader a $70530) */

typedef struct { uint8_t *m; uint32_t d0, d4, d5, d6, d7, a0; } fungus_t;

static uint32_t l32(const uint8_t *m, uint32_t a) { return be32(m + a); }

static int bit(fungus_t *f) {
    int c = (int)(f->d0 >> 31);
    f->d0 <<= 1;
    if (!f->d0) {
        f->d0 = f->d4; f->d4 = f->d5; f->d5 = f->d6; f->d6 = f->d7;
        f->a0 -= 4;
        f->d7 = l32(f->m, f->a0);
        c = (int)(f->d0 >> 31);
        f->d0 = f->d0 << 1 | 1;
    }
    return c;
}
static uint32_t bits(fungus_t *f, int n) {
    uint32_t v = 0;
    while (n--) v = ((v << 1) | (uint32_t)bit(f)) & 0xFFFF;
    return v;
}

/* decomprime dal blocco che comincia dopo a0 verso a1; ritorna dove finisce (deve essere a1) */
static uint32_t fungus(uint8_t *m, uint32_t a0, uint32_t a1, uint32_t limite, uint32_t fine_mem) {
    for (;;) {                                        /* cmp.l (A0)+,D0 ... cmp.l (A0)+,D1 */
        if (a0 + 8 > limite) return 0;
        uint32_t v = l32(m, a0); a0 += 4;
        if (v != 0x2A46554Eu) continue;               /* '*FUN' */
        v = l32(m, a0); a0 += 4;
        if (v == 0x4755532Au) break;                  /* 'GUS*' */
    }
    a0 -= 8;
    fungus_t f = { m, 0, 0, 0, 0, 0, 0 };
    a0 -= 4; uint32_t a2 = l32(m, a0) + a1;
    a0 -= 4; f.d0 = l32(m, a0);
    a0 -= 4; f.d4 = l32(m, a0);
    a0 -= 4; f.d5 = l32(m, a0);
    a0 -= 4; f.d6 = l32(m, a0);
    a0 -= 4; f.d7 = l32(m, a0);
    f.a0 = a0;
    if (a2 > fine_mem) return 0;
    do {
        uint32_t d3, off;
        int copia = 1;
        if (bit(&f)) {
            uint32_t d2 = bits(&f, 2);
            if (d2 < 2) { d3 = 2 + d2; off = bits(&f, 9 + (int)d2); }
            else if (d2 == 3) { d3 = 8 + bits(&f, 8); copia = 0; off = 0; }
            else { d3 = bits(&f, 8); off = bits(&f, 12); }
        } else if (bit(&f)) { d3 = bits(&f, 3); copia = 0; off = 0; }
        else { d3 = 1; off = bits(&f, 8); }
        for (uint32_t i = 0; i <= d3; i++) {
            if (a2 == 0) return 0;
            a2--;
            m[a2] = copia ? m[a2 + off + 1] : (uint8_t)bits(&f, 8);
        }
    } while (a1 < a2);
    return a2;
}

/* ------------------------------------------------------------ l'immagine */

/* AGA: 30 tracce da $73 (10 + 20), protezione col manuale a $6980 (prepara_immagine.py).
 * ECS (SPS 2426): 44 tracce da $5F (10 + 34), bra $73B2 a $6FA6 (lo scrive il loader), protezione dopo
 * l'attesa del fuoco a $7084 (prepara_immagine.py costruisci_ecs) */
static int costruisci(const uint8_t *trk1, uint8_t *mem, size_t lung, int ecs, char *err, size_t ne) {
    if (lung != CHIP) { snprintf(err, ne, "immagine di %u byte, attesi %u", (unsigned)lung, CHIP); return 0; }
    memset(mem, 0, lung);
    int n = ecs ? 44 : 30, prima_traccia = ecs ? 0x5F : 0x73;
    for (int i = 0; i < n; i++)
        memcpy(mem + 0x1000 + (size_t)i * TRACCIA, trk1 + (size_t)(prima_traccia + i) * TRACCIA, TRACCIA);
    if (fungus(mem, 0x1000, 0x1000, 0x1000 + (uint32_t)n * TRACCIA, (uint32_t)lung) != 0x1000) {
        snprintf(err, ne, "decompressione del gioco non riuscita");
        return 0;
    }
    if (ecs) {
        static const uint8_t bra[4] = { 0x60, 0x00, 0x04, 0x0A };
        static const uint8_t prima[10] = { 0x66, 0x00, 0xFF, 0xF2, 0x23, 0xFC, 0x00, 0x01, 0xF3, 0x9C };
        static const uint8_t dopo[10] = { 0x4E, 0x71, 0x4E, 0x71, 0x4E, 0xF9, 0x00, 0x00, 0x73, 0x60 };
        static const uint8_t vettori[8] = { 0, 0x07, 0xFF, 0xFE, 0, 0, 0x10, 0x02 };
        memcpy(mem + 0x6FA6, bra, 4);
        if (memcmp(mem + 0x7084, prima, 10)) { snprintf(err, ne, "il gioco non e' quello atteso ($7084)"); return 0; }
        memcpy(mem + 0x7084, dopo, 10);
        /* il loader a $70000 (traccia 2) con la sua lista copper ($703A0), come la lascia prima di jmp $1002
         * (prepara_immagine.py): il copper parte da li' */
        memcpy(mem + 0x70000, trk1 + 2 * TRACCIA, TRACCIA);
        mem[0x70464] = 0xFF;
        mem[0x703B6] = 0xDC;
        static const uint32_t piani[4][2] = { { 0x703CE, 0x35B8 }, { 0x703D6, 0x5DB8 }, { 0x703DE, 0x85B8 }, { 0x703E6, 0xADB8 } };
        for (int i = 0; i < 4; i++) { mem[piani[i][0]] = (uint8_t)(piani[i][1] >> 8); mem[piani[i][0] + 1] = (uint8_t)piani[i][1]; }
        for (int i = 0; i < 31; i++) memcpy(mem + 0x703EA + 4 * i, mem + 0x70222 + 2 * i, 2);
        memcpy(mem, vettori, 8);
        return 1;
    }
    /* vettori per il ricompilatore (SSP, PC); $4 (la ExecBase) lo rimette zool_spec.c */
    static const uint8_t vettori[8] = { 0, 0, 0x14, 0xEC, 0, 0, 0x10, 0x02 };
    memcpy(mem, vettori, 8);
    /* la protezione col manuale: il ciclo che legge i tasti diventa jmp $6C30 (prepara_immagine.py) */
    static const uint8_t prima[8] = { 0x08, 0x39, 0x00, 0x07, 0x00, 0xBF, 0xE0, 0x01 };
    static const uint8_t salto[6] = { 0x4E, 0xF9, 0x00, 0x00, 0x6C, 0x30 };
    if (memcmp(mem + 0x6980, prima, 8)) { snprintf(err, ne, "il gioco non e' quello atteso ($6980)"); return 0; }
    memcpy(mem + 0x6980, salto, 6);
    /* ExecBase finta: MaxLocMem = 1 MB, MaxExtMem = 0 */
    static const uint8_t mega[4] = { 0x00, 0x10, 0x00, 0x00 };
    memcpy(mem + EXECBASE + 0x3E, mega, 4);
    memset(mem + EXECBASE + 0x4E, 0, 4);
    (void)INGRESSO;
    return 1;
}

int amiga_disco_base(const char *file, uint8_t *base, size_t lung, uint32_t crc_atteso,
                     char *errore, size_t n) {
    char cartella[512], percorsi[AMIGA_DISCHI][512];
    memset(percorsi, 0, sizeof percorsi);
    cartella_di(file, cartella, sizeof cartella);
    const char *versione = amiga_disco_versione_file(file);
    int ecs = versione && !strcmp(versione, "ecs");
    if (versione && (!strcmp(versione, "cd32") || !strcmp(versione, "cd32us"))) {   /* il CD: l'eseguibile dalla traccia 1 */
        int zool_cd32_apri(const char *file);
        int zool_cd32_immagine(uint8_t *mem, size_t lung, char *errore, size_t n_errore);
        if (!zool_cd32_apri(file)) { snprintf(errore, n, "Non leggo il CD da %s.", file); return 0; }
        if (!zool_cd32_immagine(base, lung, errore, n)) return 0;
        uint32_t crc = amiga_crc32(base, lung);
        if (crc != crc_atteso) {
            snprintf(errore, n, "L'immagine fatta dal CD ha CRC %08X, attesa %08X.", crc, crc_atteso);
            return 0;
        }
        return 1;
    }
    cerca(cartella, versione, percorsi);
    for (int k = 0; k < 2; k++)
        if (!percorsi[k][0]) {
            snprintf(errore, n, "Manca il disco %d di Zool (IPF originale) nella cartella di %s.", k + 1, file);
            return 0;
        }
    for (int k = 0; k < 2; k++) {
        free(g_zool_tracce[k + 1]);
        g_zool_tracce[k + 1] = tracce_ipf(percorsi[k], k + 1, errore, n);
        if (!g_zool_tracce[k + 1]) return 0;
    }
    if (!costruisci(g_zool_tracce[1], base, lung, ecs, errore, n)) return 0;
    uint32_t crc = amiga_crc32(base, lung);
    if (crc != crc_atteso) {
        snprintf(errore, n, "L'immagine fatta dai dischi ha CRC %08X, attesa %08X.", crc, crc_atteso);
        return 0;
    }
    return 1;
}

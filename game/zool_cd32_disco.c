/* zool_cd32_disco.c — il CD di Zool CD32 (bin/cue): la traccia dati (ISO9660, MODE1/2352), i suoi file e
 * l'immagine della memoria (l'eseguibile `zool` rilocato a ZOOL_CD32_BASE).  Lo usano l'eseguibile
 * (game/zool_cd32.c: dos.library finta, riconoscimento del CD) e tools/cd32_immagine.c (la build).
 *
 * `zool` ha un solo hunk (CODE, in chip, $12FF14 byte) con le rilocazioni verso se stesso: caricato a
 * $20000 in 2 MB di chip.  Vettori dell'immagine: SSP sotto il programma, PC = $20000. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define SETTORE_GREZZO 2352u
#define SETTORE        2048u
#define ZOOL_CD32_BASE 0x20000u
#define ZOOL_CD32_MEM  0x200000u
#define ZOOL_CD32_CRC_EU 0x41398958u           /* `zool` del CD europeo (PAL) */
#define ZOOL_CD32_CRC_US 0x6DA0D475u           /* `zool` del CD americano (NTSC) */
static int crc_eseguibile_ok(uint32_t c) { return c == ZOOL_CD32_CRC_EU || c == ZOOL_CD32_CRC_US; }

uint32_t amiga_crc32(const uint8_t *p, size_t n);

typedef struct { char nome[64]; uint32_t lba, lun; } cd32_voce_t;

static FILE *s_bin;                       /* la traccia 1 */
static char s_tracce[100][600];           /* il file di ogni traccia (dal .cue), [1] = la traccia dati */
static uint32_t s_inizio[100];            /* dove comincia la traccia nel suo file (INDEX 01), in byte */
static uint32_t s_fine[100];              /* dove finisce (la traccia dopo nello stesso file), 0 = fine del file */
static char s_cartella[512];              /* del cue: le tracce audio stanno li' */
static cd32_voce_t s_voci[512];
static int s_n_voci;

static int settore(uint32_t n, uint8_t *b) {
    if (!s_bin || fseek(s_bin, (long)(n * SETTORE_GREZZO + 16u), SEEK_SET)) return 0;
    return fread(b, 1, SETTORE, s_bin) == SETTORE;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* legge (lba, lun) in un buffer nuovo */
static uint8_t *leggi_estensione(uint32_t lba, uint32_t lun) {
    uint8_t *d = malloc(lun + SETTORE), b[SETTORE];
    if (!d) return NULL;
    for (uint32_t fatto = 0, n = lba; fatto < lun; n++, fatto += SETTORE) {
        if (!settore(n, b)) { free(d); return NULL; }
        memcpy(d + fatto, b, lun - fatto < SETTORE ? lun - fatto : SETTORE);
    }
    return d;
}

/* le voci di una directory (ricorsiva: "c/cdgsxl") */
static void directory(uint32_t lba, uint32_t lun, const char *prefisso) {
    uint8_t *d = leggi_estensione(lba, lun);
    if (!d) return;
    for (uint32_t i = 0; i < lun;) {
        uint8_t l = d[i];
        if (!l) { i = (i / SETTORE + 1) * SETTORE; continue; }
        const uint8_t *r = d + i;
        char nome[64];
        int nl = r[32] < 60 ? r[32] : 60;
        memcpy(nome, r + 33, (size_t)nl);
        nome[nl] = 0;
        char *pv = strchr(nome, ';');
        if (pv) *pv = 0;
        if (nl == 1 && (nome[0] == 0 || nome[0] == 1)) { i += l; continue; }
        if (r[25] & 2) {
            char sotto[64];
            snprintf(sotto, sizeof sotto, "%s%s/", prefisso, nome);
            directory(le32(r + 2), le32(r + 10), sotto);
        } else if (s_n_voci < (int)(sizeof s_voci / sizeof s_voci[0])) {
            snprintf(s_voci[s_n_voci].nome, sizeof s_voci[0].nome, "%s%s", prefisso, nome);
            s_voci[s_n_voci].lba = le32(r + 2);
            s_voci[s_n_voci].lun = le32(r + 10);
            s_n_voci++;
        }
        i += l;
    }
    free(d);
}

/* apre il CD dal .cue (o direttamente dal .bin della traccia 1): 1 = fatto */
int zool_cd32_apri(const char *file) {
    if (s_bin) { fclose(s_bin); s_bin = NULL; }
    s_n_voci = 0;
    snprintf(s_cartella, sizeof s_cartella, "%s", file);
    char *b1 = strrchr(s_cartella, '/'), *b2 = strrchr(s_cartella, '\\');
    char *b = b1 > b2 ? b1 : b2;
    if (b) b[1] = 0; else s_cartella[0] = 0;
    char bin[1024];
    snprintf(bin, sizeof bin, "%s", file);
    size_t n = strlen(file);
    if (n > 4 && (!strcmp(file + n - 4, ".cue") || !strcmp(file + n - 4, ".CUE"))) {
        FILE *c = fopen(file, "r");
        if (!c) return 0;
        char riga[600], file_ora[600] = "";
        bin[0] = 0;
        memset(s_tracce, 0, sizeof s_tracce);
        memset(s_inizio, 0, sizeof s_inizio);
        memset(s_fine, 0, sizeof s_fine);
        int traccia_ora = 0;
        while (fgets(riga, sizeof riga, c)) {
            char *q = strstr(riga, "FILE \"");
            if (q) {
                q += 6;
                char *f = strchr(q, '"');
                if (!f) continue;
                *f = 0;
                snprintf(file_ora, sizeof file_ora, "%s%s", s_cartella, q);
                if (!bin[0]) snprintf(bin, sizeof bin, "%s", file_ora);
                continue;
            }
            q = strstr(riga, "TRACK ");
            if (q) {
                int t = atoi(q + 6);
                if (t > 0 && t < 100) snprintf(s_tracce[t], sizeof s_tracce[t], "%s", file_ora);
                traccia_ora = t > 0 && t < 100 ? t : 0;
                continue;
            }
            /* INDEX 00 (pregap) chiude la traccia prima nello stesso file, INDEX 01 apre questa (mm:ss:ff, 75 al
             * secondo, settori da 2352 byte): il CD americano ha tutte le tracce in un solo .bin */
            q = strstr(riga, "INDEX ");
            int mm, ss, ff, ix;
            if (q && traccia_ora && sscanf(q + 6, "%d %d:%d:%d", &ix, &mm, &ss, &ff) == 4) {
                uint32_t byte = ((uint32_t)mm * 60u * 75u + (uint32_t)ss * 75u + (uint32_t)ff) * SETTORE_GREZZO;
                int prima = traccia_ora - 1;
                if (prima > 0 && !s_fine[prima] && !strcmp(s_tracce[prima], s_tracce[traccia_ora]) && (ix == 0 || ix == 1))
                    s_fine[prima] = byte;
                if (ix == 1) s_inizio[traccia_ora] = byte;
            }
        }
        fclose(c);
        if (!bin[0]) return 0;
    }
    s_bin = fopen(bin, "rb");
    if (!s_bin) return 0;
    uint8_t pvd[SETTORE];
    if (!settore(16, pvd) || memcmp(pvd + 1, "CD001", 5)) { fclose(s_bin); s_bin = NULL; return 0; }
    directory(le32(pvd + 156 + 2), le32(pvd + 156 + 10), "");
    return s_n_voci > 0;
}

const char *zool_cd32_cartella(void) { return s_cartella; }
/* il file di una traccia (audio: 44,1 kHz, 16 bit, stereo, little endian), "" se non c'e' */
const char *zool_cd32_traccia(int n) { return n > 0 && n < 100 ? s_tracce[n] : ""; }
/* dove comincia e finisce nel suo file (byte; fine 0 = fino alla fine del file) */
void zool_cd32_traccia_limiti(int n, uint32_t *inizio, uint32_t *fine) {
    *inizio = n > 0 && n < 100 ? s_inizio[n] : 0;
    *fine = n > 0 && n < 100 ? s_fine[n] : 0;
}

static int stesso_nome(const char *a, const char *b) {
    for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return !*a && !*b;
}

/* un file del CD per nome (senza "cd0:" e simili): indice o -1 */
int zool_cd32_cerca(const char *nome) {
    const char *due = strrchr(nome, ':');
    if (due) nome = due + 1;
    while (*nome == '/') nome++;
    for (int i = 0; i < s_n_voci; i++) if (stesso_nome(s_voci[i].nome, nome)) return i;
    return -1;
}
uint32_t zool_cd32_lunghezza(int i) { return i >= 0 && i < s_n_voci ? s_voci[i].lun : 0; }
/* il primo settore (da 2048 byte, dall'inizio della traccia dati) del file i */
uint32_t zool_cd32_settore_file(int i) { return i >= 0 && i < s_n_voci ? s_voci[i].lba : 0; }

/* n byte della traccia dati dalla posizione pos (cd.device CMD_READ): quanti letti */
uint32_t zool_cd32_leggi_cd(uint32_t pos, uint8_t *b, uint32_t n) {
    uint8_t s[SETTORE];
    uint32_t fatto = 0;
    while (fatto < n) {
        uint32_t p = pos + fatto, o = p % SETTORE;
        if (!settore(p / SETTORE, s)) break;
        uint32_t k = SETTORE - o < n - fatto ? SETTORE - o : n - fatto;
        memcpy(b + fatto, s + o, k);
        fatto += k;
    }
    return fatto;
}

/* n byte del file i dalla posizione pos in b: quanti letti */
uint32_t zool_cd32_leggi(int i, uint32_t pos, uint8_t *b, uint32_t n) {
    if (i < 0 || i >= s_n_voci || pos >= s_voci[i].lun) return 0;
    if (n > s_voci[i].lun - pos) n = s_voci[i].lun - pos;
    uint8_t s[SETTORE];
    uint32_t fatto = 0;
    while (fatto < n) {
        uint32_t p = pos + fatto, lba = s_voci[i].lba + p / SETTORE, o = p % SETTORE;
        if (!settore(lba, s)) break;
        uint32_t k = SETTORE - o < n - fatto ? SETTORE - o : n - fatto;
        memcpy(b + fatto, s + o, k);
        fatto += k;
    }
    return fatto;
}

/* l'eseguibile del CD (`zool`) con il CRC atteso: 1 = il CD europeo (PAL), 2 = l'americano (NTSC), 0 = no */
int zool_cd32_riconosci(const char *file) {
    if (!zool_cd32_apri(file)) return 0;
    int i = zool_cd32_cerca("zool");
    if (i < 0) return 0;
    uint32_t n = zool_cd32_lunghezza(i);
    uint8_t *d = malloc(n ? n : 1);
    uint32_t c = d && zool_cd32_leggi(i, 0, d, n) == n ? amiga_crc32(d, n) : 0;
    free(d);
    return c == ZOOL_CD32_CRC_EU ? 1 : c == ZOOL_CD32_CRC_US ? 2 : 0;
}

/* la memoria (ZOOL_CD32_MEM byte, azzerata) con `zool` rilocato: 1 = fatto */
int zool_cd32_immagine(uint8_t *mem, size_t lung, char *errore, size_t n_errore) {
    if (lung < ZOOL_CD32_MEM) { snprintf(errore, n_errore, "CD32: servono 2 MB"); return 0; }
    int i = zool_cd32_cerca("zool");
    uint32_t n = zool_cd32_lunghezza(i);
    uint8_t *d = i >= 0 ? malloc(n) : NULL;
    if (!d || zool_cd32_leggi(i, 0, d, n) != n || !crc_eseguibile_ok(amiga_crc32(d, n))) {
        free(d);
        snprintf(errore, n_errore, "CD32: l'eseguibile zool del CD non e' quello atteso");
        return 0;
    }
    memset(mem, 0, lung);
    uint32_t o = 8;                                    /* HUNK_HEADER: niente nomi, tabella */
    uint32_t primo = be32(d + o + 4), ultimo = be32(d + o + 8);
    o += 12;
    uint32_t misura = (be32(d + o) & 0x3FFFFFFFu) * 4u;
    o += 4u * (ultimo - primo + 1u);
    int ok = be32(d) == 0x3F3 && ultimo == primo && ZOOL_CD32_BASE + misura <= lung;
    while (ok && o + 4 <= n) {
        uint32_t t = be32(d + o) & 0x3FFFFFFFu;
        o += 4;
        if (t == 0x3E9 || t == 0x3EA) {                /* CODE / DATA */
            uint32_t l = be32(d + o) * 4u;
            o += 4;
            if (l > misura || o + l > n) { ok = 0; break; }
            memcpy(mem + ZOOL_CD32_BASE, d + o, l);
            o += l;
        } else if (t == 0x3EB) {
            o += 4;
        } else if (t == 0x3EC) {                       /* RELOC32, tutte verso l'hunk 0 */
            for (;;) {
                uint32_t c = be32(d + o);
                o += 4;
                if (!c) break;
                o += 4;
                for (uint32_t k = 0; k < c; k++, o += 4) {
                    uint8_t *p = mem + ZOOL_CD32_BASE + be32(d + o);
                    uint32_t v = be32(p) + ZOOL_CD32_BASE;
                    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
                }
            }
        } else if (t == 0x3F2) {
        } else { ok = 0; }
    }
    free(d);
    if (!ok) { snprintf(errore, n_errore, "CD32: hunk dell'eseguibile non previsto"); return 0; }
    const uint32_t ssp = ZOOL_CD32_BASE - 0x100u, pc = ZOOL_CD32_BASE;
    for (int k = 0; k < 4; k++) { mem[k] = (uint8_t)(ssp >> (24 - 8 * k)); mem[4 + k] = (uint8_t)(pc >> (24 - 8 * k)); }
    return 1;
}

/* zool_cd32.c — la versione CD32 ("Zool - Ninja of the Nth Dimension", bin/cue): avvio, sistema operativo
 * finto, lavoro di ogni quadro.  game/zool_spec.c passa qui quando la versione scelta e' "cd32".
 *
 * L'eseguibile `zool` e' un programma AmigaDOS (game/zool_cd32_disco.c lo riloca a $20000) che apre
 * lowlevel, dos, graphics e nonvolatile, prende il controllo del sistema (lowlevel SystemControlA) e poi
 * usa l'hardware come le versioni su floppy; i file li legge dal CD con dos.library e la musica la
 * suona dalle tracce audio con cd.device.
 *
 * Il sistema finto: le librerie hanno basi in memoria bassa (sotto il programma) con la tabella dei salti
 * vuota.  `jsr -LVO(A6)` va a un indirizzo senza codice tradotto: il runner chiama dispatch_override
 * (game/zool_spec.c, al_miss) e qui si fa la funzione (zool_cd32_sistema).  Il chiamante toglie da solo
 * l'indirizzo di ritorno dalla pila.  Il vettore del livello 3 punta a un gestore finto (S_INT3) che
 * chiama le routine di AddVBlankInt e fa l'RTE.  Le chiamate sconosciute si scrivono su stderr. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "genesis_runtime.h"
#include "amiga_hw.h"
#include "amiga_codice.h"
#include "zool_zoom.h"
#include "amiga_ingressi.h"
#include "zool_indirizzi.h"

int zool_cd32_apri(const char *file);
int zool_cd32_cerca(const char *nome);
uint32_t zool_cd32_lunghezza(int i);
uint32_t zool_cd32_leggi(int i, uint32_t pos, uint8_t *b, uint32_t n);

/* le basi finte (la tabella dei salti e' la memoria sotto, fino a $800 byte) */
#define S_EXEC      0x3000u
#define S_LOWLEVEL  0x4000u
#define S_DOS       0x5000u
#define S_GFX       0x6000u
#define S_NV        0x7000u
#define S_CD        0x8000u     /* cd.device (io_Device) */
#define S_TASK      0x9000u     /* il Task del programma */
#define S_INT3      0x9800u     /* gestore del livello 3 */
#define S_COPPER    0x9900u     /* una lista copper vuota (GfxBase->copinit) */
#define S_TABELLA   0x800u
#define S_HEAP      0x180000u   /* AllocMem: da qui in su (sopra il programma e i suoi buffer) */
#define S_HEAP_FINE 0x1FF000u

extern int g_amiga_aga;

/* il CD europeo (PAL, "cd32") e quello americano (NTSC, "cd32us"): lo stesso codice a indirizzi un po' diversi */
int zool_cd32_us(void) { return g_amiga_codice && !strcmp(g_amiga_codice->nome, "cd32us"); }
int zool_cd32(void) { return g_amiga_codice && (!strcmp(g_amiga_codice->nome, "cd32") || zool_cd32_us()); }

/* Gli indirizzi di questo file sono quelli del CD europeo; nel CD americano (tools/mappa_build.py, controllati
 * istruzione per istruzione con tools/verifica_traduzione.py) sono questi.  A() traduce un indirizzo europeo,
 * EU() riporta all'europeo il PC di un aggancio americano. */
static const uint32_t s_us[][2] = {
    { 0x2ABD6, 0x2ABE0 }, { 0x2ABDA, 0x2ABE4 }, { 0x3538C, 0x353C8 },          /* jsr del VBlank: operando, ritorno, rts */
    { 0x34EAA, 0x34EE6 }, { 0x34FB2, 0x34FEE }, { 0x445DD, 0x44619 },          /* prove: l'oggetto del bonus */
    { 0x445F2, 0x4462E }, { 0x26312, 0x26316 },
    { 0x30328, 0x30350 }, { 0x300EE, 0x30116 },                                /* salto da terra e dalla parete */
    { 0x30692, 0x306CE }, { 0x3066A, 0x306A6 }, { 0x42A5A, 0x42A96 },          /* nemici a destra e a sinistra, W */
    { 0x25D7C, 0x25D68 }, { 0x25F48, 0x25F34 }, { 0x25F4E, 0x25F3A },          /* partita nuova, attesa, scambio */
    { 0x3B30E, 0x3B34A }, { 0x3B30C, 0x3B348 }, { 0x3B31C, 0x3B358 }, { 0x3B31A, 0x3B356 },  /* finestra oggetti */
    { 0x3CC60, 0x3CC9C }, { 0x3CC58, 0x3CC94 },                                /* limite della mappa */
};
#define N_US ((int)(sizeof s_us / sizeof s_us[0]))
static uint32_t A(uint32_t eu) {
    if (!zool_cd32_us()) return eu;
    for (int i = 0; i < N_US; i++) if (s_us[i][0] == eu) return s_us[i][1];
    return eu;                                            /* le variabili da $20000 a $20B00 non cambiano */
}
static uint32_t EU(uint32_t pc) {
    if (!zool_cd32_us()) return pc;
    for (int i = 0; i < N_US; i++) if (s_us[i][1] == pc) return s_us[i][0];
    return 0xFFFFFFFFu;
}

static int s_log = -1;
static uint32_t s_heap = S_HEAP;
static struct { uint32_t codice, dati; } s_vblank[8];
static int s_n_vblank;
#define MAX_FILE 16
static struct { int voce; uint32_t pos; int sam; } s_file[MAX_FILE];   /* gli handle di dos: indice + 1; sam = un .sam */

/* La zona a ($209F4) = $C0000 + $24B7E, $1416C byte, il gioco la usa per tre cose: ci legge la mappa compressa
 * (mapcN.mgl) e la decomprime, poi ci carica alcuni campioni del mondo (mondo della musica: stab, restartm, spring1,
 * exp2, exp3, spark), e entrando nel bonus ci copia lo stato ($3A9BC, rimesso all'uscita).  Ma al cambio di area
 * rilegge solo la mappa, sopra i campioni: per il resto del mondo quegli effetti suonavano dati compressi (un
 * fruscio).  Qui: entrati in partita dopo il caricamento dei campioni la zona si fotografa; a ogni rientro in partita
 * (non nel bonus, dove c'e' la copia dello stato) si rimette com'era. */
#define ZONA_CAMPIONI_PUNT 0x209F4u
#define ZONA_CAMPIONI_LUN  0x1416Cu
static uint8_t s_zona_foto[ZONA_CAMPIONI_LUN];
static uint32_t s_zona_ind;                          /* dove sta la zona fotografata (0 = nessuna foto) */
static int s_zona_nuovi, s_zona_era_gioco;
static int zona_in_gioco(void) {
    int zool_in_gioco(void);
    return zool_in_gioco() && m68k_read8(zool_ind()->mondo) != 6;
}
static void zona_fotografa(void) {
    uint32_t a = m68k_read32(ZONA_CAMPIONI_PUNT) & 0xFFFFFFu;
    if (a + ZONA_CAMPIONI_LUN > g_amiga_mem_size) { s_zona_ind = 0; return; }
    memcpy(s_zona_foto, g_amiga_mem + a, ZONA_CAMPIONI_LUN);
    s_zona_ind = a;
}
static void zona_quadro(void) {
    int gioco = zona_in_gioco();
    if (gioco && !s_zona_era_gioco) {
        if (s_zona_nuovi) { s_zona_nuovi = 0; zona_fotografa(); }
        else if (s_zona_ind && s_zona_ind == (m68k_read32(ZONA_CAMPIONI_PUNT) & 0xFFFFFFu) &&
                 memcmp(g_amiga_mem + s_zona_ind, s_zona_foto, ZONA_CAMPIONI_LUN)) {
            memcpy(g_amiga_mem + s_zona_ind, s_zona_foto, ZONA_CAMPIONI_LUN);
            if (s_log > 0) fprintf(stderr, "[cd32 os] campioni rimessi a $%06X\n", s_zona_ind);
        }
    }
    s_zona_era_gioco = gioco;
}
/* dopo il caricamento di uno stato: la zona com'e' nel salvataggio */
void zool_cd32_stato_caricato(void) {
    s_zona_nuovi = 0;
    s_zona_era_gioco = zona_in_gioco();
    if (s_zona_era_gioco) zona_fotografa(); else s_zona_ind = 0;
}
/* Lock restituisce un BPTR a una FileLock vera (le animazioni fra i mondi, $1300E6, ci leggono fl_Key = il primo
 * settore del file e poi lo leggono col cd.device): S_LOCK + (handle - 1) * 20 */
#define S_LOCK 0x9C00u
static uint32_t handle_di(uint32_t v) {                  /* da un BPTR di lock (o un handle di Open) all'handle */
    if (v >= (S_LOCK >> 2) && v < ((S_LOCK + MAX_FILE * 20u) >> 2)) return (v - (S_LOCK >> 2)) / 5u + 1u;
    return v;
}

static void registra(const char *lib, uint32_t lvo, const char *cosa) {
    if (s_log < 0) s_log = getenv("ZOOL_LOG_OS") != NULL;
    if (s_log || !cosa)
        fprintf(stderr, "[cd32 os] %s -$%X %s  D0=%08X D1=%08X D2=%08X A0=%06X A1=%06X rit $%06X\n", lib, lvo,
                cosa ? cosa : "SCONOSCIUTA", g_cpu.D[0], g_cpu.D[1], g_cpu.D[2], g_cpu.A[0] & 0xFFFFFFu,
                g_cpu.A[1] & 0xFFFFFFu, (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu);
}

static void leggi_stringa(uint32_t a, char *b, size_t n) {
    size_t i = 0;
    for (; i + 1 < n; i++) { b[i] = (char)m68k_read8(a + (uint32_t)i); if (!b[i]) break; }
    b[i] = 0;
}

/* il chiamante vuole sempre D0 e i flag di tst.l D0 */
static void risultato(uint32_t v) {
    g_cpu.D[0] = v;
    g_cpu.SR &= ~0x0Fu;
    if (!v) g_cpu.SR |= 4u;
    if (v >> 31) g_cpu.SR |= 8u;
}

/* ------------------------------------------------------------ cd.device: le tracce audio
 * CD_PLAYTRACK (37): io_Offset la prima traccia, io_Length quante.  Il gioco la manda con SendIO e
 * guarda con CheckIO se e' finita: qui suona il file della traccia (dal .cue) nel mixer e CheckIO
 * risponde "non finito" finche' suona; AbortIO la ferma; CD_PAUSE (40) con io_Length 1/0. */
const char *zool_cd32_traccia(int n);
#define CD_PLAYTRACK 37
#define CD_PAUSE     40
static FILE *s_cd_file;
static uint32_t s_cd_io;                   /* l'IORequest in corso (0 = niente) */
static int s_cd_traccia, s_cd_ultima, s_cd_pausa;
static double s_cd_pos;                    /* in campioni a 44,1 kHz */
static uint32_t s_cd_inizio, s_cd_campioni; /* la traccia nel suo file: inizio in byte, campioni (0 = fino alla fine) */
static int s_cd_volume = 100;

static int cd_apri_traccia(int t) {
    if (s_cd_file) { fclose(s_cd_file); s_cd_file = NULL; }
    const char *f = zool_cd32_traccia(t);
    if (f[0]) s_cd_file = fopen(f, "rb");
    { void zool_cd32_traccia_limiti(int, uint32_t *, uint32_t *); uint32_t fine;
      zool_cd32_traccia_limiti(t, &s_cd_inizio, &fine);
      s_cd_campioni = fine > s_cd_inizio ? (fine - s_cd_inizio) / 4u : 0; }
    s_cd_traccia = t;
    s_cd_pos = 0;
    if (s_log < 0) s_log = getenv("ZOOL_LOG_OS") != NULL;
    if (s_log || !s_cd_file) fprintf(stderr, "[cd32 cd] traccia %d: %s\n", t, s_cd_file ? f : "non trovata");
    return s_cd_file != NULL;
}

static void cd_ferma(void) {
    if (s_cd_file) { fclose(s_cd_file); s_cd_file = NULL; }
    s_cd_io = 0;
}

/* ------------------------------------------------------------ l'intro CDXL
 * Sul CD32 la startup-sequence fa `cdgsxl introham.xl xlspeed 150 ham nopointer blit fireabort view`.
 * introham.xl: 400 blocchi da 24584 byte, ognuno con un'intestazione da 32 byte (PAN: tipo 1, info 1 = HAM,
 * dimensione, precedente, numero, 224 x 140, 6 piani, 32 byte di tavolozza, 1000 byte di audio), la
 * tavolozza (16 colori $0RGB), i 6 piani uno dopo l'altro (28 x 140 byte) e l'audio (8 bit con segno, mono).
 * xlspeed 150 = 150 settori al secondo: 12,5 fotogrammi al secondo, cioe' 4 quadri ciascuno, e l'audio a
 * 12500 Hz.  Qui lo mostra l'hardware emulato, come cdgsxl: una lista copper HAM6 su tutto lo schermo
 * (320 x 256) con la tavolozza del fotogramma, e il fotogramma copiato al centro dei piani; il fuoco la
 * interrompe. */
#define XL_PIANI     0x1C0000u
#define XL_COPPER    0x1BF000u
#define XL_LARGO     224
#define XL_ALTO      140
#define XL_RIGA      40              /* byte di una riga dei piani (320 pixel) */
#define XL_PIANO     (XL_RIGA * 256)
#define XL_X         ((320 - XL_LARGO) / 2 / 8)           /* byte: 48 pixel */
#define XL_Y         (((g_amiga_ntsc ? (int)AMIGA_RIGHE_QUADRO - 0x2C : 256) - XL_ALTO) / 2)   /* NTSC: 218 righe */
static int8_t s_xl_audio[16384];
static unsigned s_xl_letto, s_xl_scritto;  /* la coda dell'audio (indici in campioni) */
static double s_xl_frazione;

static void xl_mixa(int16_t *buf, int n, int volume) {
    const double passo = 12500.0 / 48000.0;
    for (int k = 0; k < n && s_xl_letto != s_xl_scritto; k++) {
        int v = s_xl_audio[s_xl_letto % sizeof s_xl_audio] * 180 * volume / 100;
        for (int c = 0; c < 2; c++) {
            long o = buf[2 * k + c] + v;
            buf[2 * k + c] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
        }
        s_xl_frazione += passo;
        while (s_xl_frazione >= 1.0 && s_xl_letto != s_xl_scritto) { s_xl_frazione -= 1.0; s_xl_letto++; }
    }
}

static int fuoco_premuto(void) { return g_amiga_azione[AZ_FUOCO] || !(m68k_read8(0xBFE001u) & 0x80); }

static void intro_cdxl(void) {
    int v = zool_cd32_cerca("introham.xl");
    if (v < 0 || getenv("ZOOL_SENZA_INTRO")) return;
    uint32_t lun = zool_cd32_lunghezza(v);
    /* la lista copper: finestra 224 x 140 al centro di 320 x 256, 6 piani HAM, la tavolozza */
    uint32_t c = XL_COPPER, colori;
#define MOSSA(r, x) do { m68k_write16(c, (r)); m68k_write16(c + 2, (uint16_t)(x)); c += 4; } while (0)
    MOSSA(0x08E, 0x2C81); MOSSA(0x090, 0x2CC1); MOSSA(0x092, 0x0038); MOSSA(0x094, 0x00D0);
    MOSSA(0x100, 0x6A00); MOSSA(0x102, 0); MOSSA(0x104, 0); MOSSA(0x106, 0x0C00);
    MOSSA(0x108, 0); MOSSA(0x10A, 0); MOSSA(0x1FC, 0);
    for (int i = 0; i < 6; i++) {
        uint32_t a = XL_PIANI + (uint32_t)i * XL_PIANO;
        MOSSA(0x0E0 + 4 * i, a >> 16); MOSSA(0x0E2 + 4 * i, a & 0xFFFF);
    }
    colori = c;
    for (int i = 0; i < 16; i++) MOSSA(0x180 + 2 * i, 0);
    m68k_write32(c, 0xFFFFFFFEu);
#undef MOSSA
    memset(g_amiga_mem + XL_PIANI, 0, 6u * XL_PIANO);
    m68k_write16(0xDFF096u, 0x7FFF);
    m68k_write32(0xDFF080u, XL_COPPER);
    m68k_write16(0xDFF088u, 0);
    m68k_write16(0xDFF096u, 0x8380);                      /* DMAEN, BPLEN, COPEN */
    s_xl_letto = s_xl_scritto = 0;
    uint8_t *blocco = malloc(65536);
    int fotogrammi = 0, interrotta = 0;
    for (uint32_t pos = 0; blocco && pos + 32 <= lun && !interrotta;) {
        uint8_t h[32];
        if (zool_cd32_leggi(v, pos, h, 32) != 32) break;
        uint32_t dim = (uint32_t)h[2] << 24 | h[3] << 16 | h[4] << 8 | h[5];
        uint32_t piani = (uint32_t)(h[18] << 8 | h[19]), tav = (uint32_t)(h[20] << 8 | h[21]),
                 audio = (uint32_t)(h[22] << 8 | h[23]);
        uint32_t video = (uint32_t)XL_LARGO / 8 * XL_ALTO * piani;
        if (dim < 32 || dim > 65536 || 32 + tav + video + audio > dim ||
            (h[14] << 8 | h[15]) != XL_LARGO || (h[16] << 8 | h[17]) != XL_ALTO || piani != 6) break;
        if (zool_cd32_leggi(v, pos, blocco, dim) != dim) break;
        pos += dim;
        for (uint32_t i = 0; i < 16 && 2 * i < tav; i++)
            m68k_write16(colori + 4 * i + 2, (uint16_t)(blocco[32 + 2 * i] << 8 | blocco[33 + 2 * i]));
        for (uint32_t pi = 0; pi < 6; pi++)                 /* al centro dei piani da 320 x 256 */
            for (uint32_t y = 0; y < XL_ALTO; y++)
                memcpy(g_amiga_mem + XL_PIANI + pi * XL_PIANO + (XL_Y + y) * XL_RIGA + XL_X,
                       blocco + 32 + tav + (pi * XL_ALTO + y) * (XL_LARGO / 8), XL_LARGO / 8);
        for (uint32_t i = 0; i < audio && s_xl_scritto - s_xl_letto < sizeof s_xl_audio; i++)
            s_xl_audio[s_xl_scritto++ % sizeof s_xl_audio] = (int8_t)blocco[32 + tav + video + i];
        fotogrammi++;
        /* 12,5 fotogrammi al secondo: 4 quadri PAL, 4,8 NTSC (in media: 5, 5, 5, 5, 4) */
        int quadri = g_amiga_ntsc ? (fotogrammi % 5 == 0 ? 4 : 5) : 4;
        for (int k = 0; k < quadri && !interrotta; k++) {
            amiga_glue_salta_al_quadro();
            if (fotogrammi > 2 && fuoco_premuto()) interrotta = 1;
        }
    }
    free(blocco);
    /* via l'intro: schermo spento, la coda dell'audio vuota, la lista copper vuota del sistema */
    m68k_write16(0xDFF096u, 0x7FFF);
    m68k_write32(0xDFF080u, S_COPPER);
    s_xl_letto = s_xl_scritto;
    for (uint32_t i = 0; i < 0x40000u; i++) g_amiga_mem[XL_COPPER + i] = 0;
    fprintf(stderr, "[cd32 intro] %d fotogrammi%s\n", fotogrammi, interrotta ? " (interrotta col fuoco)" : "");
    /* il fuoco che l'ha interrotta non deve arrivare al gioco */
    while (interrotta && fuoco_premuto()) amiga_glue_salta_al_quadro();
}

/* nel mixer (48 kHz stereo, lo stesso thread del gioco): la traccia ricampionata, sopra Paula */
static void cd_mixa(int16_t *buf, int n, int volume) {
    xl_mixa(buf, n, volume);
    static int senza_cd = -1;                             /* prove: ZOOL_SENZA_CD=1 solo Paula */
    if (senza_cd < 0) senza_cd = getenv("ZOOL_SENZA_CD") != NULL;
    if (!s_cd_file || s_cd_pausa || senza_cd) return;
    const double passo = 44100.0 / 48000.0;
    int16_t blocco[2 * 2048 + 4];
    for (int k = 0; k < n;) {
        uint32_t primo = (uint32_t)s_cd_pos;
        int quanti = n - k < 2048 ? n - k : 2048;
        uint32_t serve = (uint32_t)((s_cd_pos + quanti * passo) - primo) + 2;
        if (s_cd_campioni && primo + serve > s_cd_campioni) serve = primo < s_cd_campioni ? s_cd_campioni - primo : 0;
        if (fseek(s_cd_file, (long)s_cd_inizio + (long)primo * 4, SEEK_SET)) { cd_ferma(); return; }
        size_t letti = serve ? fread(blocco, 4, serve, s_cd_file) : 0;
        if (letti < 2) {                                   /* finita: la prossima, o basta */
            if (s_cd_traccia < s_cd_ultima && cd_apri_traccia(s_cd_traccia + 1)) continue;
            cd_ferma();
            return;
        }
        for (int j = 0; j < quanti && k < n; j++, k++) {
            double p = s_cd_pos - primo;
            uint32_t i = (uint32_t)p;
            if (i + 1 >= letti) break;
            double f = p - i;
            for (int c = 0; c < 2; c++) {
                double v = blocco[2 * i + c] * (1 - f) + blocco[2 * i + 2 + c] * f;
                long o = buf[2 * k + c] + (long)(v * s_cd_volume / 100 * volume / 100);
                buf[2 * k + c] = (int16_t)(o > 32767 ? 32767 : o < -32768 ? -32768 : o);
            }
            s_cd_pos += passo;
        }
        if ((uint32_t)s_cd_pos - primo + 1 >= letti && letti < serve) {
            if (s_cd_traccia < s_cd_ultima && cd_apri_traccia(s_cd_traccia + 1)) continue;
            cd_ferma();
            return;
        }
    }
}

static void cd_comando(uint32_t io) {
    unsigned cmd = m68k_read16(io + 0x1Cu);
    uint32_t len = m68k_read32(io + 0x24u), ofs = m68k_read32(io + 0x2Cu);
    if (cmd == CD_PLAYTRACK) {
        cd_ferma();
        s_cd_ultima = (int)(ofs + (len ? len : 1) - 1);
        s_cd_pausa = 0;
        if (cd_apri_traccia((int)ofs)) s_cd_io = io;
    } else if (cmd == CD_PAUSE) {
        s_cd_pausa = len != 0;
    } else if (cmd == 2) {                                 /* CMD_READ: io_Length byte dalla posizione io_Offset del CD */
        uint32_t dati = m68k_read32(io + 0x28u);
        uint32_t zool_cd32_leggi_cd(uint32_t pos, uint8_t *b, uint32_t n);
        uint8_t *b = malloc(len ? len : 1);
        uint32_t letti = b ? zool_cd32_leggi_cd(ofs, b, len) : 0;
        for (uint32_t i = 0; i < letti; i++) m68k_write8(dati + i, b[i]);
        free(b);
        /* il lettore del CD32 (doppia velocita', 307.200 byte al secondo): la lettura dura quanto la' (le animazioni fra i
         * mondi si leggono un fotogramma alla volta: con la lettura istantanea andavano velocissime) */
        {
            static uint32_t debito;
            uint32_t per_quadro = 307200u / (g_amiga_ntsc ? 60u : 50u);
            debito += letti;
            while (debito >= per_quadro && !getenv("ZOOL_CD_ISTANTANEO")) { amiga_glue_salta_al_quadro(); debito -= per_quadro; }
        }
        m68k_write32(io + 0x20u, letti);                   /* io_Actual */
        m68k_write8(io + 0x1Fu, letti == len ? 0 : (uint8_t)-1);   /* io_Error */
        if (s_log < 0) s_log = getenv("ZOOL_LOG_OS") != NULL;
        if (s_log) fprintf(stderr, "[cd32 os] cd.device CMD_READ %u byte da %u -> $%X\n", len, ofs, dati);
    } else {
        if (s_log < 0) s_log = getenv("ZOOL_LOG_OS") != NULL;
        if (s_log) fprintf(stderr, "[cd32 os] cd.device comando %u len %u data $%X offset %u\n", cmd, len,
                           m68k_read32(io + 0x28u), ofs);
    }
}

/* ------------------------------------------------------------ exec */
static void exec(uint32_t lvo) {
    char nome[64];
    switch (lvo) {
    case 0x78: case 0x7E: case 0x84: case 0x8A: registra("exec", lvo, "Disable/Enable/Forbid/Permit"); return;
    case 0xC6: {                                          /* AllocMem(D0 byte, D1 requisiti) */
        uint32_t n = (g_cpu.D[0] + 7u) & ~7u, a = s_heap;
        if (a + n > S_HEAP_FINE) { registra("exec", lvo, "AllocMem: memoria finita"); risultato(0); return; }
        s_heap += n;
        if (g_cpu.D[1] & 0x10000u) for (uint32_t i = 0; i < n; i++) m68k_write8(a + i, 0);
        registra("exec", lvo, "AllocMem");
        risultato(a);
        return;
    }
    case 0xD2: registra("exec", lvo, "FreeMem"); return;
    case 0xD8: risultato(S_HEAP_FINE - s_heap); registra("exec", lvo, "AvailMem"); return;
    case 0x126: registra("exec", lvo, "FindTask"); risultato(S_TASK); return;
    case 0x14A: { static int s = 16; registra("exec", lvo, "AllocSignal"); risultato((uint32_t)(s < 31 ? s++ : 31)); return; }
    case 0x150: case 0x162: case 0x168: registra("exec", lvo, "FreeSignal/AddPort/RemPort"); return;
    case 0x228: case 0x198: {                             /* OpenLibrary(A1 nome) / OldOpenLibrary */
        leggi_stringa(g_cpu.A[1], nome, sizeof nome);
        uint32_t b = !strcmp(nome, "lowlevel.library") ? S_LOWLEVEL : !strcmp(nome, "dos.library") ? S_DOS
                   : !strcmp(nome, "graphics.library") ? S_GFX : !strcmp(nome, "nonvolatile.library") ? S_NV : 0;
        if (!b) fprintf(stderr, "[cd32 os] OpenLibrary(\"%s\"): non c'e'\n", nome);
        registra("exec", lvo, "OpenLibrary");
        risultato(b);
        return;
    }
    case 0x19E: registra("exec", lvo, "CloseLibrary"); return;
    case 0x1BC: {                                         /* OpenDevice(A0 nome, D0 unita', A1 io, D1) */
        leggi_stringa(g_cpu.A[0], nome, sizeof nome);
        int cd = !strcmp(nome, "cd.device");
        if (cd) m68k_write32(g_cpu.A[1] + 0x14u, S_CD);  /* io_Device */
        m68k_write8(g_cpu.A[1] + 0x1Fu, cd ? 0 : 0xFF);   /* io_Error */
        fprintf(stderr, "[cd32 os] OpenDevice(\"%s\")\n", nome);
        risultato(cd ? 0 : 0xFFFFFFFFu);
        return;
    }
    case 0x1C2: registra("exec", lvo, "CloseDevice"); return;
    case 0x1C8: case 0x1CE: {                             /* DoIO / SendIO (A1 io): cd.device */
        uint32_t io = g_cpu.A[1];
        cd_comando(io);
        m68k_write8(io + 0x1Fu, 0);
        risultato(0);
        return;
    }
    case 0x1DA: {                                         /* WaitIO: una traccia non si aspetta, si ferma */
        if (g_cpu.A[1] == s_cd_io) cd_ferma();
        risultato(0);
        return;
    }
    case 0x1D4:                                           /* CheckIO: la traccia in corso non e' finita */
        risultato(g_cpu.A[1] == s_cd_io && s_cd_file ? 0 : g_cpu.A[1]);
        return;
    case 0x1E0:                                           /* AbortIO */
        if (g_cpu.A[1] == s_cd_io) cd_ferma();
        m68k_write8(g_cpu.A[1] + 0x1Fu, 0xFE);            /* IOERR_ABORTED */
        risultato(0);
        return;
    }
    registra("exec", lvo, NULL);
    risultato(0);
}

/* ------------------------------------------------------------ lowlevel */
/* Il pulsante rosso (Salto) passa dal filtro del salto delle altre versioni (game/zool_spec.c): una pressione e'
 * un salto, tenuto finche' Zool sale, niente salti a ripetizione tenendolo premuto.  Il risultato va al pulsante
 * rosso del joypad (joypad()), non al "su" (la croce resta libera) */
static int s_rosso;
static int salto_rosso(int premuto, int su, int *orizzontale) {
    int zool_filtro_salto(int premuto, int su, int *orizzontale);
    (void)su;
    s_rosso = zool_filtro_salto(premuto, 0, orizzontale);
    return 0;
}
static int mai_in_gioco(void) { return 0; }
/* ReadJoyPort: il joypad CD32 dal joystick del runner (JOY1DAT e il fuoco del CIA-A) */
static uint32_t joypad(void) {
    uint16_t j = m68k_read16(0xDFF00Cu);
    int dx = j >> 1 & 1, sx = j >> 9 & 1, giu = (j >> 1 ^ j) & 1, su = (j >> 9 ^ j >> 8) & 1;
    int fuoco = !(m68k_read8(0xBFE001u) & 0x80);
    /* il gioco (routine del VBlank $2AB6C): verde = fuoco ($204EE), rosso = salto ($204F0, $30028),
     * Play = pausa ($204EF), avanti/indietro ($2CF92), croce ($204EA-$204ED).  Le azioni del runner:
     * Fuoco = verde, Salto = rosso, Opzioni = Play */
    int salto = s_rosso, play = g_amiga_azione[AZ_OPZIONI];
    return 0x10000000u | (fuoco ? 1u << 20 : 0) | (salto ? 1u << 22 : 0) | (play ? 1u << 17 : 0) |
           (su ? 8u : 0) | (giu ? 4u : 0) | (sx ? 2u : 0) | (dx ? 1u : 0);
}

/* il tempo emulato, in cicli del 68000 a 7 MHz (quadri e posizione nel quadro) */
extern uint64_t g_os_quadri;
extern uint32_t g_cycle_accumulator;
static uint64_t cicli_ora(void) { return g_os_quadri * AMIGA_CICLI_QUADRO + g_cycle_accumulator / g_amiga_cpu_x; }

void amiga_glue_salta_al_quadro(void);

static void lowlevel(uint32_t lvo) {
    switch (lvo) {
    case 0x1E: risultato(g_cpu.D[0] == 1 ? joypad() : 0); return;   /* ReadJoyPort(D0 porta) */
    case 0x24: risultato(2); registra("lowlevel", lvo, "GetLanguageSelection"); return;  /* inglese */
    case 0x48: risultato(0); registra("lowlevel", lvo, "SystemControlA"); return;
    case 0x6C:                                            /* AddVBlankInt(A0 codice, A1 dati) */
        if (s_n_vblank < 8) { s_vblank[s_n_vblank].codice = g_cpu.A[0]; s_vblank[s_n_vblank].dati = g_cpu.A[1]; s_n_vblank++; }
        fprintf(stderr, "[cd32 os] AddVBlankInt($%06X, $%06X)\n", g_cpu.A[0] & 0xFFFFFFu, g_cpu.A[1] & 0xFFFFFFu);
        risultato((uint32_t)s_n_vblank);
        return;
    case 0x72: s_n_vblank = 0; registra("lowlevel", lvo, "RemVBlankInt"); return;
    case 0x66: {                                          /* ElapsedTime(A0 EClockVal): secondi in 16.16 */
        static uint64_t prima;
        uint64_t ora = cicli_ora(), e = ora / 10u;          /* E-clock = clock / 10 */
        m68k_write32(g_cpu.A[0], (uint32_t)(e >> 32));
        m68k_write32(g_cpu.A[0] + 4u, (uint32_t)e);
        uint64_t d = prima ? ora - prima : 0;
        prima = ora;
        risultato((uint32_t)(d * 65536u / AMIGA_CLOCK_CPU));
        registra("lowlevel", lvo, "ElapsedTime");
        return;
    }
    }
    registra("lowlevel", lvo, NULL);
    risultato(0);
}

/* ------------------------------------------------------------ dos */
static void dos(uint32_t lvo) {
    char nome[128];
    switch (lvo) {
    case 0x1E: case 0x54: {                               /* Open(D1 nome, D2 modo) / Lock(D1, D2) */
        leggi_stringa(g_cpu.D[1], nome, sizeof nome);
        int v = zool_cd32_cerca(nome), h = 0;
        for (int i = 0; i < MAX_FILE && v >= 0; i++)
            if (!s_file[i].voce) { s_file[i].voce = v + 1; s_file[i].pos = 0; s_file[i].sam = strstr(nome, ".sam") != NULL; h = i + 1; break; }
        if (s_log < 0) s_log = getenv("ZOOL_LOG_OS") != NULL;
        if (s_log || v < 0) fprintf(stderr, "[cd32 os] %s(\"%s\") -> %d\n", lvo == 0x1E ? "Open" : "Lock", nome, h);
        if (lvo == 0x54 && h) {                           /* Lock: la FileLock (fl_Link, fl_Key, fl_Access, fl_Task, fl_Volume) */
            uint32_t l = S_LOCK + (uint32_t)(h - 1) * 20u;
            uint32_t zool_cd32_settore_file(int i);
            m68k_write32(l, 0);
            m68k_write32(l + 4u, zool_cd32_settore_file(v));
            m68k_write32(l + 8u, 0xFFFFFFFEu);
            m68k_write32(l + 12u, 0);
            m68k_write32(l + 16u, 0);
            risultato(l >> 2);
            return;
        }
        risultato((uint32_t)h);
        return;
    }
    case 0x24: case 0x5A: {                               /* Close(D1) / UnLock(D1) */
        uint32_t h = handle_di(g_cpu.D[1]);
        if (h >= 1 && h <= MAX_FILE) s_file[h - 1].voce = 0;
        risultato(1);
        return;
    }
    case 0x2A: {                                          /* Read(D1, D2 buffer, D3 byte) */
        uint32_t h = g_cpu.D[1], b = g_cpu.D[2], n = g_cpu.D[3];
        if (h < 1 || h > MAX_FILE || !s_file[h - 1].voce) { risultato(0xFFFFFFFFu); return; }
        uint8_t *t = malloc(n ? n : 1);
        uint32_t letti = zool_cd32_leggi(s_file[h - 1].voce - 1, s_file[h - 1].pos, t, n);
        for (uint32_t i = 0; i < letti; i++) m68k_write8(b + i, t[i]);
        free(t);
        if (s_log > 0) fprintf(stderr, "[cd32 os] Read(%u, $%06X, %u) da %u -> %u\n", h, b, n, s_file[h - 1].pos, letti);
        {   uint32_t z = m68k_read32(ZONA_CAMPIONI_PUNT) & 0xFFFFFFu;
            if (s_file[h - 1].sam && b >= z && b < z + ZONA_CAMPIONI_LUN) s_zona_nuovi = 1; }
        s_file[h - 1].pos += letti;
        risultato(letti);
        return;
    }
    case 0x42: {                                          /* Seek(D1, D2 pos, D3 modo -1/0/1) */
        uint32_t h = g_cpu.D[1];
        if (h < 1 || h > MAX_FILE || !s_file[h - 1].voce) { risultato(0xFFFFFFFFu); return; }
        uint32_t prima = s_file[h - 1].pos, lun = zool_cd32_lunghezza(s_file[h - 1].voce - 1);
        int32_t d = (int32_t)g_cpu.D[2], modo = (int32_t)g_cpu.D[3];
        s_file[h - 1].pos = (uint32_t)(modo < 0 ? d : modo > 0 ? (int32_t)lun + d : (int32_t)prima + d);
        risultato(prima);
        return;
    }
    case 0x66: {                                          /* Examine(D1 lock, D2 fib) */
        uint32_t h = handle_di(g_cpu.D[1]), fib = g_cpu.D[2];
        if (h < 1 || h > MAX_FILE || !s_file[h - 1].voce) { risultato(0); return; }
        m68k_write32(fib + 0x7Cu, zool_cd32_lunghezza(s_file[h - 1].voce - 1));   /* fib_Size */
        m68k_write32(fib + 0x04u, 0xFFFFFFFDu);           /* fib_DirEntryType: file */
        risultato(1);
        return;
    }
    case 0xC6: risultato(0); return;                      /* Delay */
    }
    registra("dos", lvo, NULL);
    risultato(0);
}

/* ------------------------------------------------------------ graphics, nonvolatile */
static void grafica(uint32_t lvo) {
    switch (lvo) {
    case 0x10E: registra("graphics", lvo, "WaitTOF"); amiga_glue_salta_al_quadro(); risultato(0); return;
    case 0xDE: case 0xE4: case 0x1C8: case 0x1CE: registra("graphics", lvo, "LoadView/WaitBlit/Own/DisownBlitter"); risultato(0); return;
    }
    registra("graphics", lvo, NULL);
    risultato(0);
}

/* la memoria non volatile del CD32 (i record): un file accanto all'eseguibile per applicazione e voce,
 * cd32_<applicazione>_<voce>.nv */
static void file_nv(char *b, size_t n) {
    char app[32], voce[32];
    leggi_stringa(g_cpu.A[0], app, sizeof app);
    leggi_stringa(g_cpu.A[1], voce, sizeof voce);
    for (char *c = app; *c; c++) if (!isalnum((unsigned char)*c)) *c = '_';
    for (char *c = voce; *c; c++) if (!isalnum((unsigned char)*c)) *c = '_';
    snprintf(b, n, "cd32_%s_%s.nv", app, voce);
}

static void nonvolatile(uint32_t lvo) {
    char nome[96];
    switch (lvo) {
    case 0x1E: {                                          /* GetCopyNV(A0 app, A1 voce, D1): copia o NULL */
        file_nv(nome, sizeof nome);
        FILE *f = fopen(nome, "rb");
        uint8_t b[4096];
        size_t n = f ? fread(b, 1, sizeof b, f) : 0;
        if (f) fclose(f);
        uint32_t a = n ? s_heap : 0;
        if (n && s_heap + ((n + 7u) & ~7u) <= S_HEAP_FINE) {
            for (size_t i = 0; i < n; i++) m68k_write8(a + (uint32_t)i, b[i]);
            s_heap += (uint32_t)((n + 7u) & ~7u);
        } else a = 0;
        fprintf(stderr, "[cd32 os] GetCopyNV %s: %u byte\n", nome, a ? (unsigned)n : 0u);
        risultato(a);
        return;
    }
    case 0x24: risultato(0); registra("nonvolatile", lvo, "FreeNV"); return;
    case 0x2A: {                                          /* StoreNV(A0 app, A1 voce, A2 dati, D0 decine di byte, D1) */
        file_nv(nome, sizeof nome);
        uint32_t n = g_cpu.D[0] * 10u, d = g_cpu.A[2];
        FILE *f = n && n <= 4096 ? fopen(nome, "wb") : NULL;
        for (uint32_t i = 0; f && i < n; i++) fputc(m68k_read8(d + i), f);
        if (f) fclose(f);
        fprintf(stderr, "[cd32 os] StoreNV %s: %u byte%s\n", nome, n, f ? "" : " (non scritto)");
        risultato(f ? 0 : 1);
        return;
    }
    }
    registra("nonvolatile", lvo, NULL);
    risultato(0);
}

/* ------------------------------------------------------------ il livello 3 */
static uint32_t s_salva_d[8], s_salva_a[8];
static void gestore_int3(void) {
    memcpy(s_salva_d, g_cpu.D, sizeof s_salva_d);
    memcpy(s_salva_a, g_cpu.A, sizeof s_salva_a);
    uint16_t req = m68k_read16(0xDFF01Eu);
    if (req & 0x20) {
        for (int i = 0; i < s_n_vblank; i++) {
            g_cpu.A[1] = s_vblank[i].dati;
            g_cpu.A[7] -= 4;
            m68k_write32(g_cpu.A[7], 0);
            uint32_t slot = g_cpu.A[7];
            call_by_address(s_vblank[i].codice);
            if (g_cpu.A[7] == slot) g_cpu.A[7] += 4;
        }
    }
    m68k_write16(0xDFF09Cu, req & 0x70);                  /* copper, VBlank, blitter */
    memcpy(g_cpu.D, s_salva_d, sizeof s_salva_d);
    memcpy(g_cpu.A, s_salva_a, sizeof s_salva_a);
    /* RTE */
    g_cpu.SR = m68k_read16(g_cpu.A[7]); g_cpu.A[7] += 2;
    g_cpu.PC = m68k_read32(g_cpu.A[7]); g_cpu.A[7] += 4;
    g_rte_pending = 1;
}

/* un indirizzo senza codice tradotto: se e' del sistema finto, la sua funzione (1 = fatto) */
int zool_cd32_sistema(uint32_t addr) {
    addr &= 0xFFFFFFu;
    if (addr == S_INT3) { gestore_int3(); return 1; }
    static const uint32_t basi[] = { S_EXEC, S_LOWLEVEL, S_DOS, S_GFX, S_NV };
    for (int i = 0; i < 5; i++) {
        if (addr >= basi[i] || addr < basi[i] - S_TABELLA) continue;
        uint32_t lvo = basi[i] - addr;
        switch (i) {
        case 0: exec(lvo); break;
        case 1: lowlevel(lvo); break;
        case 2: dos(lvo); break;
        case 3: grafica(lvo); break;
        case 4: nonvolatile(lvo); break;
        }
        return 1;
    }
    return 0;
}

/* il jsr del VBlank a $2ABD4 (AGA $AED2) chiama la routine scritta dal gioco nel suo operando ($2ABD6):
 * l'aggancio sta all'ingresso della destinazione dell'immagine, $3538C, un rts condiviso; si devia solo
 * la chiamata che torna a $2ABDA */
static int lavoro_del_quadro(void) {
    if ((m68k_read32(g_cpu.A[7]) & 0xFFFFFFu) != A(0x2ABDAu)) return 0;
    uint32_t vero = m68k_read32(A(0x2ABD6u)) & 0xFFFFFFu;
    if (vero == A(0x3538Cu)) return 0;
    call_by_address(vero);
    return 1;
}

/* Gli immediati di addi/subi/cmpi che il gioco riscrive, corretti all'istruzione dopo (come nell'AGA):
 * la finestra degli oggetti vicini alla telecamera ($3B30A addi.w #$64,D1 e $3B318 subi.w #$C8,D1, AGA
 * $1AB94/$1ABA2) e il limite della mappa ($3CC56 cmpi.l #n,$209B4 e bpl, AGA $1C4D8).  Il CD32 non ha
 * altro codice automodificante: la larghezza della mappa la legge dalla memoria (divu.w $3B364...: le
 * istruzioni vecchie, dopo un rts, sono rimaste come contenitori dei valori). */
void flag_sub(uint32_t dst, uint32_t src, int bit, int con_x);
int zool_largo_aggancio(uint32_t pc);
int zool_largo_attivo(void);
int zool_cd32_istruzione(uint32_t pc_vero) {
    if (zool_cd32_us() && pc_vero == 0x0263ECu) { zool_zoom_scambio(); return 0; }   /* the buffers are swapped */
    if (zool_zoom_aggancio(pc_vero)) return 1;           /* zoom out (game/zool_zoom.c) */
    if (zool_largo_aggancio(pc_vero)) return 1;          /* 16:9 (game/zool_spec.c, anche l'inizio del disegno) */
    { int zool_record_aggancio(uint32_t); zool_record_aggancio(pc_vero); }   /* il nome nei record */
    uint32_t pc = EU(pc_vero);                           /* da qui gli indirizzi del CD europeo */
    /* 16:9: i nemici della mappa nascono a destra 10 colonne della mappa degli oggetti oltre la telecamera
     * ($3067A: 5 volte la larghezza W, cioe' 320 pixel; AGA ed ECS ne usano 12, W/2*12 a $F9C8/$FF66).  Nello
     * schermo largo (368 pixel) si vedevano nascere sotto il terreno e salire: qui due colonne in piu' (+W),
     * come AGA ed ECS.  In 4:3 resta com'e' */
    /* il salto da terra ($30328) e dalla parete ($300EE, $300D8: attaccato e rosso premuto = salto via): se il salto
     * di questa pressione e' gia' partito il rosso si spegne (tenendolo, Zool ripartiva da ogni parete toccata) */
    if (pc == 0x030328u || pc == 0x0300EEu) { void zool_salto_a_terra(void); zool_salto_a_terra(); return 0; }
    if (pc == 0x030692u) {
        if (zool_largo_attivo()) g_cpu.A[4] += m68k_read32(A(0x42A5Au));
        return 0;
    }
    /* lo stesso a sinistra ($3065A: W prima della telecamera, 64 pixel): nello schermo largo (da -48) nascevano sul
     * bordo, in vista.  In 16:9 due colonne in piu' (-W) */
    if (pc == 0x03066Au) {
        if (zool_largo_attivo()) g_cpu.A[4] -= m68k_read32(A(0x42A5Au));
        return 0;
    }
    switch (pc) {
    case 0x03538Cu: return lavoro_del_quadro();
    case 0x025D7Cu: { void zool_trucchi_titolo(void); zool_trucchi_titolo(); return 0; }   /* partita nuova (AGA $6CAE) */
    /* oggetti a 50 al secondo e savestate (game/zool_spec.c): l'attesa del VBlank nel ciclo (AGA $6DB0), lo
     * scambio dei buffer ($6DB6), l'inizio del disegno degli oggetti ($BA1C) */
    case 0x025F48u: {
        /* ZOOL_PROVA_ANIM=quadro:voce (prove): a quel quadro l'animazione fra i mondi della voce (0 spin, 1 test1,
         * 2 zol2a, 3 zol2c, 4 zol2d, 5 zol2f, 7 intro, 8 end, 9 dead) con la routine del gioco $1300E6 */
        const char *pa = getenv("ZOOL_PROVA_ANIM");
        extern uint64_t g_os_quadri;
        static int fatta;
        if (pa && !fatta && g_os_quadri >= (uint64_t)atol(pa)) {
            fatta = 1;
            const char *dp = strchr(pa, ':');
            uint32_t d[8], a[8];
            memcpy(d, g_cpu.D, sizeof d); memcpy(a, g_cpu.A, sizeof a);
            g_cpu.A[0] = 0x130000u + 12u * (uint32_t)(dp ? atoi(dp + 1) : 0);
            call_by_address(0x1300E6u);
            memcpy(g_cpu.D, d, sizeof d); memcpy(g_cpu.A, a, sizeof a);
        }
        /* ZOOL_PROVA_BONUS=quadro[:cicli] (prove): a quel quadro l'ingresso nel livello bonus dell'oggetto della
         * sequenza segreta ($34EAA, poi $34EF8: jmp $25D86), con un oggetto finto.  ZOOL_PROVA_BONUS_PILA=n: con
         * l'interprete e n ritorni finti sulla pila, come un oggetto non ancora tradotto chiamato da $2630C */
        const char *pb = getenv("ZOOL_PROVA_BONUS");
        static int bonus_fatto;
        if (pb && !bonus_fatto && g_os_quadri >= (uint64_t)atol(pb)) {
            bonus_fatto = 1;
            m68k_write8(A(0x34FB2u), 0);
            m68k_write8(0x1FFE80u, 0xFF);                      /* sequenza finita */
            m68k_write32(0x1FFE00u + 0x2Au, A(0x445F2u));
            m68k_write32(0x1FFE00u + 0x2Eu, 0x1FFE80u);
            m68k_write8(A(0x445DDu), 0);
            g_cpu.A[6] = 0x1FFE00u;
            const char *fase = strchr(pb, ':');
            if (fase) { extern uint32_t g_cycle_accumulator; g_cycle_accumulator += (uint32_t)atol(fase + 1); }
            const char *pila = getenv("ZOOL_PROVA_BONUS_PILA");
            if (pila) {
                void zool_interpreta_fino_al_ritorno(uint32_t pc);
                for (int i = 0; i < atoi(pila); i++) { g_cpu.A[7] -= 4; m68k_write32(g_cpu.A[7], A(0x26312u)); }
                zool_interpreta_fino_al_ritorno(A(0x34EAAu));
            } else call_by_address(A(0x34EAAu));
        }
        void zool_oggetti_aggancio(int); zool_oggetti_aggancio(0); return 0;
    }
    case 0x025F4Eu: { void zool_oggetti_aggancio(int); zool_oggetti_aggancio(1); return 0; }
    case 0x03B30Eu:
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[1] - 0x64u + m68k_read16(A(0x3B30Cu)));
        return 0;
    case 0x03B31Cu: {
        uint16_t prima = (uint16_t)(g_cpu.D[1] + 0xC8u), n = m68k_read16(A(0x3B31Au));
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(prima - n);
        flag_sub(prima, n, 16, 1);
        return 0;
    }
    case 0x03CC60u:
        flag_sub(m68k_read32(0x209B4u), m68k_read32(A(0x3CC58u)), 32, 0);
        return 0;
    }
    return 0;
}
void zool_quadro_comune(void);
void zool_cd32_quadro(uint64_t quadro) {
    uint16_t amiga_hw_registro(uint32_t off);
    if (getenv("ZOOL_LOG_COP1LC") && quadro % 100 == 0)
        fprintf(stderr, "[cop1lc] q%llu $%06X\n", (unsigned long long)quadro,
                (uint32_t)amiga_hw_registro(0x80) << 16 | amiga_hw_registro(0x82));
    zool_quadro_comune();                                 /* stato di Zool e trucchi (game/zool_spec.c) */
    zona_quadro();                                        /* i campioni sotto la mappa del cambio di area */
    { void zool_largo_quadro(void); zool_largo_quadro(); }   /* 16:9: l'uscita dallo schermo di gioco */
}

/* le prove partono da build/cd32_mem.bin: il CD lo prende da ZOOL_CD32_CUE */
void zool_cd32_avvia(void) {
    if (getenv("ZOOL_CD32_CUE")) zool_cd32_apri(getenv("ZOOL_CD32_CUE"));
    amiga_imposta_ntsc(zool_cd32_us());                   /* il CD americano: NTSC, 60 quadri al secondo */
    g_amiga_aga = 1;                                      /* Akiko/Alice/Lisa: AGA */
    extern void (*g_amiga_audio_extra)(int16_t *buf, int n, int volume);
    g_amiga_audio_extra = cd_mixa;                        /* le tracce audio del CD */
    /* il Salto e' il pulsante rosso del joypad CD32: non fa anche "su" */
    extern int (*g_amiga_filtro_salto)(int premuto, int su, int *orizzontale);
    g_amiga_filtro_salto = salto_rosso;
    /* il "su" del joypad resta (nel CD32 la croce serve anche nei menu; il salto vero e' il rosso) */
    extern int (*g_amiga_in_gioco)(void);
    g_amiga_in_gioco = mai_in_gioco;
    /* ExecBase: AttnFlags 68010|68020, VBlankFrequency 50 (NTSC 60), MaxLocMem 2 MB, versione 40 */
    m68k_write32(4, S_EXEC);
    m68k_write16(S_EXEC + 0x14u, 40);
    m68k_write32(S_EXEC + 0x3Eu, 0x200000u);
    m68k_write16(S_EXEC + 0x128u, 0x0003);
    m68k_write8(S_EXEC + 0x212u, g_amiga_ntsc ? 60 : 50);
    m68k_write8(S_EXEC + 0x213u, g_amiga_ntsc ? 60 : 50);
    m68k_write32(S_EXEC + 0x114u, S_TASK);                /* ThisTask */
    static const uint32_t basi[] = { S_LOWLEVEL, S_DOS, S_GFX, S_NV, S_CD };
    for (int i = 0; i < 5; i++) m68k_write16(basi[i] + 0x14u, 40);
    /* GfxBase: copinit, PAL, AGA */
    m68k_write32(S_COPPER, 0xFFFFFFFEu);
    m68k_write32(S_GFX + 0x26u, S_COPPER);
    m68k_write16(S_GFX + 0xCEu, 4);                       /* DisplayFlags: PAL */
    m68k_write8(S_GFX + 0xECu, 0x0F);                     /* ChipRevBits0: AGA */
    m68k_write32(0xDFF080u, S_COPPER);
    m68k_write32(0x6Cu, S_INT3);                          /* il livello 3 del sistema */
    m68k_write16(0xDFF09Au, 0xC020);                      /* VBlank acceso (il sistema c'e') */
    { void zool_trucchi_avvia(void); zool_trucchi_avvia(); }     /* trucchi.ini */
    { void zool_installa_oggetti(void); zool_installa_oggetti(); } /* oggetti a 50 al secondo */
    { void zool_largo_avvia(void); zool_largo_avvia(); }         /* 16:9: controllo delle costanti, runner */
    intro_cdxl();                                         /* cdgsxl introham.xl, prima del gioco */
    g_cpu.A[7] = 0x1FF00u;
    g_cpu.SR = 0x0000;                                    /* un programma AmigaDOS: modo utente */
    /* ZOOL_INTERPRETA=1: tutto con Musashi (le chiamate al sistema finto restano in C) */
    if (getenv("ZOOL_INTERPRETA")) {
        extern int g_zool_interprete_puro;
        extern void (*g_amiga_esegui)(uint32_t pc);
        void zool_interpreta_fino_al_ritorno(uint32_t pc);
        g_zool_interprete_puro = 1;
        g_amiga_esegui = zool_interpreta_fino_al_ritorno;
        g_cpu.A[7] -= 4; m68k_write32(g_cpu.A[7], 0);
        zool_interpreta_fino_al_ritorno(0x20000u);
    } else
        call_by_address(0x20000u);
    fprintf(stderr, "[zool cd32] il gioco e' tornato\n");
}

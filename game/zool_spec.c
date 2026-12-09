/* zool_spec.c - cio' che il runner Amiga deve sapere di Zool.
 *
 * L'immagine (game/prepara_immagine.py) e' la memoria che il loader del disco 1
 * lascia prima di `jmp $1002`: il gioco decompresso a $1000-$55B5C.  Vettori in
 * testa per il ricompilatore: SSP $14EC, PC $1002.  All'avvio $4 torna a
 * puntare alla ExecBase finta a $C00 (MaxLocMem = 1 MB), come la trova il gioco.
 *
 * Il disco: le due primitive del trackloader ($521C lettura, $54CA scrittura) sono
 * sostituite da agganci che usano le tracce decodificate da tools/zool_disco.py
 * (dischi/zool1.trk, zool2.trk).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genesis_runtime.h"
#include "game_spec.h"
#include "amiga_debug.h"
#include "amiga_hw.h"
#include "amiga_paula.h"
#include "amiga_ingressi.h"
#include "amiga_stato.h"

void zool_interpreta_fino_al_ritorno(uint32_t pc);
void zool_stampa_interprete(void);
void zool_scoperta(uint32_t pc, int funzione);
/* game/zool_trucchi.c */
struct RecompLauncherCModProvider;
void zool_trucchi_avvia(void);
void zool_trucchi_quadro(int in_gioco);
void zool_trucchi_titolo(void);
void zool_scritta_titolo(void);
const struct RecompLauncherCModProvider *zool_trucchi_mods(const struct RecompLauncherCModProvider *base);
extern uint64_t g_os_quadri;

#define EXECBASE_FINTA 0x00000C00u
#define TRACCIA        0x1800u
#define N_TRACCE       160

/* ------------------------------------------------------------ i dischi */

static uint8_t *s_trk[3];          /* [1], [2]: 160 tracce da $1800 byte */
static int s_disco = 1;            /* il disco nel drive */

/* le tracce: dagli IPF letti all'avvio (game/zool_dischi.c), altrimenti (prove con zool_mem.bin)
 * da build/dischi/zool<n>.trk di tools/zool_disco.py */
extern uint8_t *g_zool_tracce[3];
static uint8_t *leggi_trk(int n) {
    if (g_zool_tracce[n]) return g_zool_tracce[n];
    static const char *const cartelle[] = { NULL, "dischi", "../dischi", "build/dischi" };
    char nome[600];
    for (int i = 0; i < 4; i++) {
        const char *c = i == 0 ? getenv("ZOOL_DISCHI") : cartelle[i];
        if (!c) continue;
        snprintf(nome, sizeof nome, "%s/zool%d.trk", c, n);
        FILE *f = fopen(nome, "rb");
        if (!f) continue;
        uint8_t *d = malloc(N_TRACCE * TRACCIA);
        size_t letti = fread(d, 1, N_TRACCE * TRACCIA, f);
        fclose(f);
        if (letti == N_TRACCE * TRACCIA) {
            fprintf(stderr, "[disco] %s\n", nome);
            return d;
        }
        free(d);
    }
    fprintf(stderr, "[disco] non trovo zool%d.trk (tools/zool_disco.py, ZOOL_DISCHI)\n", n);
    return NULL;
}

static int s_log_disco = -1;

/* Il trackloader del gioco ($5000-$5600, A4 = $71800 messo da $5544):
 *   (A4)          la traccia sotto la testina (la scrive $5172, che muove la testina)
 *   ($3820,A4)    il buffer di una traccia decodificata ($1800 byte)
 *   $5962         l'esito dell'ultima operazione (0 = bene, negativo = errore)
 * $521C legge la traccia (A4) nel buffer: DMA, attesa di DSKBLK, decodifica, 16 tentativi.
 * $54CA scrive il buffer gia' codificato in MFM da $5442 (che resta com'era in ($3820,A4)).
 * Tutte le letture passano da $521C ($503C traccia intera, $5858 file della directory) e
 * tutte le scritture da $54CA: si agganciano quelle due. */
static void leggi_traccia(void) {
    uint32_t a4 = g_cpu.A[4] & 0xFFFFFFu, t = m68k_read16(a4), buf = a4 + 0x3820u;
    if (s_log_disco < 0) s_log_disco = getenv("ZOOL_LOG_DISCO") != NULL;
    if (s_log_disco)
        fprintf(stderr, "[disco] q%llu disco %d legge la traccia %u (rit $%06X)\n", (unsigned long long)g_os_quadri,
                s_disco, t, (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu);
    uint16_t esito = 0;
    if (t >= N_TRACCE || !s_trk[s_disco]) esito = 0xFFFF;
    else {
        const uint8_t *src = s_trk[s_disco] + t * TRACCIA;
        for (uint32_t i = 0; i < TRACCIA; i++) m68k_write8(buf + i, src[i]);
    }
    m68k_write16(0x5962, esito);
}

static void scrivi_traccia(void) {
    uint32_t a4 = g_cpu.A[4] & 0xFFFFFFu, t = m68k_read16(a4), buf = a4 + 0x3820u;
    fprintf(stderr, "[disco] q%llu disco %d scrive la traccia %u\n", (unsigned long long)g_os_quadri, s_disco, t);
    if (t < N_TRACCE && s_trk[s_disco])
        for (uint32_t i = 0; i < TRACCIA; i++) s_trk[s_disco][t * TRACCIA + i] = m68k_read8(buf + i);
    m68k_write16(0x5962, 0);
}

/* $88A8: "c'e' il disco N?" con N = la cifra in $87C2 ('1' o '2'); il gioco legge la
 * directory (traccia 3) e cerca "diskN.dsk".  Il cambio disco lo fa il port: e' sempre
 * quello giusto. */
static void cerca_disco(void) {
    int n = m68k_read8(0x87C2u) - '0';
    if ((n == 1 || n == 2) && n != s_disco) {
        fprintf(stderr, "[disco] q%llu il gioco vuole il disco %d\n", (unsigned long long)g_os_quadri, n);
        s_disco = n;
    }
}

/* ------------------------------------------------------------ codice automodificante */

/* Il gestore del VBlank ($AE62) fa `jsr $148EC` a $AED2, ma il gioco riscrive l'operando
 * ($AED4) con `move.l #routine,$AED4`: e' il "lavoro del quadro" di ogni schermata
 * ($148EC, $7874, $7E56, $81CC, $B526, $DB64 conto alla rovescia di "prepare yourself",
 * $F75E).  Il C generato chiama sempre $148EC: all'ingresso di $148EC si guarda l'operando
 * vero e, se e' un altro, si chiama quello (lo stack e' gia' quello del jsr) e si torna come
 * con il suo rts. */
static int lavoro_del_quadro(void) {
    /* $148EC e' un rts condiviso: molte routine ci saltano (`beq $148EC`) per uscire.
     * Si devia solo la chiamata del VBlank, quella che torna a $AED8 */
    if ((m68k_read32(g_cpu.A[7]) & 0xFFFFFFu) != 0xAED8u) return 0;
    uint32_t vero = m68k_read32(0xAED4u) & 0xFFFFFFu;
    if (vero == 0x148ECu) return 0;
    call_by_address(vero);
    return 1;
}

/* Altri immediati riscritti dal gioco (trovati con ZOOL_SMC e con la ricerca delle `move` assolute
 * dentro il codice tradotto).  Quelli degli operandi sorgente `#imm` (divu/mulu/adda/movea/move:
 * larghezza della mappa, BLTSIZE di $BC62...) li legge dalla memoria il C generato
 * (amigarecomp/recompiler/src/salti_calcolati.h, immediato_variabile).  Restano qui le istruzioni
 * a immediato (addi/subi/cmpi), corrette all'istruzione dopo:
 *  - $B828 `addi.w #3,D0`: larghezza dei blit degli oggetti ($B82A = 2 o 3).
 *  - $1AB94 `addi.w #$64,D1` e $1ABA2 `subi.w #$C8,D1`: la finestra in cui un oggetto e' vicino
 *    alla telecamera ($1AB8A); $1206E la allarga per un momento ($FA, $1F4).
 *  - $1C4D8 `cmpi.l #n,$1A26`: il limite della mappa (scritto da $E8B4), seguito da bpl. */
/* le costanti compilate di $1AB94/$1ABA2 (dall'immagine, 4:3); in 16:9 la finestra la allarga la
 * tabella LARGO, scrivendo in $1AB96/$1ABA4 e negli immediati di $1206E... */
#define FINESTRA_X  0x64u
#define FINESTRA_X2 0xC8u

/* i flag di una sottrazione dst - src (come sub/cmp: con_x = 1 anche X) */
void flag_sub(uint32_t dst, uint32_t src, int bit, int con_x) {   /* anche per game/zool_ecs.c */
    uint32_t m = bit == 32 ? 0xFFFFFFFFu : (1u << bit) - 1u, s = 1u << (bit - 1);
    dst &= m; src &= m;
    uint32_t r = (dst - src) & m;
    uint16_t sr = g_cpu.SR & (uint16_t)~(SR_N | SR_Z | SR_V | SR_C | (con_x ? SR_X : 0));
    if (r & s) sr |= SR_N;
    if (!r) sr |= SR_Z;
    if (((dst ^ src) & (dst ^ r)) & s) sr |= SR_V;
    if (src > dst) sr |= SR_C | (con_x ? SR_X : 0);
    g_cpu.SR = sr;
}

/* ------------------------------------------------------------ agganci */

static int s_senza_smc = -1;          /* ZOOL_SENZA_SMC=1: senza le correzioni degli immediati (prove) */

/* ------------------------------------------------------------ schermo largo (16:9)
 * Scelto nel menu (Formato), anche mentre si gioca: nello schermo di gioco la riga del primo piano
 * passa da 176 a 224 byte (tabella LARGO: costanti che il C generato legge dalla memoria) e il
 * runner legge ogni riga da 3 parole prima del puntatore per 28 parole.  Qui le routine del motore dei tile disegnano le colonne da -3 a 24
 * (il gioco: da 0 a 21), con indirizzi a 32 bit; fuori dalla mappa un tile vuoto.  Il singolo
 * tile lo disegna sempre il gioco: $1C798 (nei tre buffer) e $1C852 (in uno). */
#define LARGO_PX        48                 /* pixel in piu' per lato */
#define COL_SX          (-(LARGO_PX / 16)) /* -3 */
#define COL_DX          (21 + LARGO_PX / 16) /* 24 */
#define RIGA_BYTE       224
#define TILE_VUOTO      0x000C80u          /* un byte a zero (nella ExecBase finta) */

static uint32_t s_salva_d[8], s_salva_a[8];
static void salva_registri(void) { memcpy(s_salva_d, g_cpu.D, sizeof s_salva_d); memcpy(s_salva_a, g_cpu.A, sizeof s_salva_a); }
static void rimetti_registri(void) { memcpy(g_cpu.D, s_salva_d, sizeof s_salva_d); memcpy(g_cpu.A, s_salva_a, sizeof s_salva_a); }

/* una chiamata a una routine del gioco, come jsr */
static void chiama(uint32_t addr) {
    g_cpu.A[7] -= 4;
    m68k_write32(g_cpu.A[7], 0);
    uint32_t slot = g_cpu.A[7];
    call_by_address(addr);
    if (g_cpu.A[7] == slot) g_cpu.A[7] += 4;
}

static uint32_t mappa_w(void) { return m68k_read32(0x218CAu); }           /* tile per colonna */
static long mappa_colonna(void) { uint32_t w = mappa_w(); return w ? (long)(m68k_read32(0x1A26u) / w) : 0; }
/* colonne della mappa: il limite dello scroll a destra (immediato di $1C4D8) + 22 */
static long mappa_colonne(void) { uint32_t w = mappa_w(); return w ? (long)(m68k_read32(0x1C4DAu) / w) + 22 : 0; }

/* il puntatore alla mappa per la colonna c dello schermo (0 = la prima del gioco) e la riga r */
static uint32_t tile_mappa(long c, int r) {
    long col = mappa_colonna() + c;
    if (col < 0 || col >= mappa_colonne()) return TILE_VUOTO;
    return m68k_read32(0x2341Cu) + 12u + m68k_read32(0x1A26u) + m68k_read32(0x1A2Au) + (uint32_t)(c * (long)mappa_w()) + (uint32_t)r;
}

/* una colonna di 18 tile (c = COL_SX o COL_DX): $1C614, $1C65E */
static void colonna_larga(long c) {
    salva_registri();
    g_cpu.D[0] = 0; g_cpu.D[1] = 0;
    chiama(0x1C72Eu);                          /* A0 = colonna 0 della riga in cima, D6 = riga, blitter */
    uint32_t a0 = g_cpu.A[0] + (uint32_t)(c * 2);
    int riga = (int)(g_cpu.D[6] & 0xFFFF);
    for (int r = 0; r < 18; r++) {
        g_cpu.A[0] = a0;
        g_cpu.A[6] = tile_mappa(c, r);
        chiama(0x1C798u);
        a0 += 16u * RIGA_BYTE;
        riga += 16;
        if (riga >= 288) { riga = 0; a0 -= 288u * RIGA_BYTE; }
    }
    rimetti_registri();
}

/* una riga di 28 tile (r = 0 in cima, 17 in fondo): $1C6F6, $1C6AE */
static void riga_larga(int r) {
    salva_registri();
    g_cpu.D[0] = 0; g_cpu.D[1] = (uint32_t)r;
    chiama(0x1C72Eu);
    uint32_t a0 = g_cpu.A[0] + (uint32_t)(COL_SX * 2);
    for (long c = COL_SX; c <= COL_DX; c++, a0 += 2) {
        g_cpu.A[0] = a0;
        g_cpu.A[6] = tile_mappa(c, r);
        chiama(0x1C798u);
    }
    rimetti_registri();
}

/* la schermata intera in un buffer (D7 = la sua base): $1CC4A */
static void schermata_larga(void) {
    salva_registri();
    uint32_t base = g_cpu.D[7];
    for (int r = 17; r >= 0; r--)
        for (long c = COL_DX; c >= COL_SX; c--) {
            g_cpu.D[0] = 0; g_cpu.D[1] = (uint32_t)r;
            /* $1C852 toglie 2 e aggiunge la riga: la colonna c sta a +2c */
            g_cpu.A[0] = base + m68k_read32(0x1522u) + (uint32_t)(c * 2) + 2u;
            g_cpu.A[6] = tile_mappa(c, r);
            chiama(0x1C852u);
        }
    rimetti_registri();
}

/* Il giro dell'anello verticale ($1CBB8, dopo il WAIT): il gioco scrive solo la meta' bassa dei
 * puntatori dei piani (BPLxPTL), perche' i suoi buffer da $C600 byte non passano mai un confine di
 * 64 KB.  Con righe da 224 byte un buffer occupa $FC00 byte e lo passa ($52700 -> $62300): con la
 * sola meta' bassa lo schermo pescava nel buffer dopo (oggetti che sparivano saltando).  Qui si
 * scrivono i puntatori interi (4 MOVE in piu': dopo la lista ci sono ~600 byte liberi). */
static void giro_anello(void) {
    uint32_t p = m68k_read32(0x1A42u) + m68k_read32(0x1522u);
    p = (p & 0xFFFF0000u) | (uint16_t)(p + 1u);             /* addq.w #1,D1 */
    uint32_t a5 = g_cpu.A[5], q = p;
    for (int i = 0; i < 4; i++, q += 0x38u) {
        m68k_write16(a5, (uint16_t)(0xE0u + 8u * i)); m68k_write16(a5 + 2, (uint16_t)(q >> 16));
        m68k_write16(a5 + 4, (uint16_t)(0xE2u + 8u * i)); m68k_write16(a5 + 6, (uint16_t)q);
        a5 += 8;
    }
    g_cpu.A[5] = a5;
    g_cpu.D[1] = p;
    g_cpu.D[0] = p + 3u * 0x38u;
}

/* Le costanti della larghezza: indirizzo (dell'immediato o del dato), byte, valore 4:3, valore 16:9.
 * Gli immediati li legge dalla memoria il C generato (immediato_variabile in
 * amigarecomp/recompiler/src/salti_calcolati.h).  All'avvio si controlla che l'immagine abbia i
 * valori 4:3. */
static const struct { uint32_t a; uint8_t n; uint16_t stretto, largo; } LARGO[] = {
    /* riga di 176 byte -> 224: mulu.w #$B0 (tile, copper, oggetti) */
    { 0x1C75E, 2, 0xB0, 0xE0 }, { 0x1C87A, 2, 0xB0, 0xE0 }, { 0x1C9CC, 2, 0xB0, 0xE0 },
    { 0xB7AC, 2, 0xB0, 0xE0 }, { 0xB7C6, 2, 0xB0, 0xE0 }, { 0xB7DE, 2, 0xB0, 0xE0 },
    /* piani del primo piano nel copper ($1C9DE...) e al giro del buffer ($1CC24...): +44 -> +56 */
    { 0x1C9E0, 4, 0x2C, 0x38 }, { 0x1C9F2, 4, 0x58, 0x70 }, { 0x1CA04, 4, 0x84, 0xA8 },
    { 0x1CC26, 4, 0x2C, 0x38 }, { 0x1CC32, 4, 0x2C, 0x38 }, { 0x1CC3E, 4, 0x2C, 0x38 },
    /* lista copper del gioco: BPL1MOD 224-56 = 168, BPL2MOD (sfondo da 80 byte) 80-56 = 24 */
    { 0xC4CA, 2, 0x84, 0xA8 }, { 0xC4CE, 2, 0x24, 0x18 },
    /* blit dei tile: modulo D (righe di piano interlacciate) 44-2 -> 56-2 */
    { 0x1C778, 2, 0x2A, 0x36 }, { 0x1C8A0, 2, 0x2A, 0x36 },
    /* oggetti: posizione (+352/8 + $84 = una riga) e moduli D 170/172 -> 218/220 */
    { 0xB6B6, 2, 0x84, 0xB4 },
    { 0xB5BE, 2, 0xAA, 0xDA }, { 0xB5C6, 2, 0xAA, 0xDA },
    { 0xB5F4, 2, 0xAC, 0xDC }, { 0xB5FC, 2, 0xAC, 0xDC }, { 0xB684, 2, 0xAC, 0xDC }, { 0xB68C, 2, 0xAC, 0xDC },
    /* ritaglio degli oggetti: 48 px in piu' per lato (D6 = x + $160 - telecamera) */
    { 0xB63C, 4, 0x150, 0x120 }, { 0xB646, 4, 0x160, 0x130 }, { 0xB656, 4, 0x2C0, 0x2F0 }, { 0xB660, 4, 0x2B0, 0x2E0 },
    /* ripristino dello sfondo sotto gli oggetti: per righe di piano (44 -> 56 byte), dal modulo
     * salvato ($DA/$DC) - $A8 = 50/52 */
    { 0xBAE4, 2, 0x84, 0xA8 }, { 0xBAF2, 2, 0x84, 0xA8 },
    /* oggetti: una riga indietro ($B814 subi.w #$B0,D7) e il piano dopo ($B9D8 addi.l #$2C,D2) */
    { 0xB816, 2, 0xB0, 0xE0 }, { 0xB9DA, 4, 0x2C, 0x38 },
    /* oggetti vivi vicino alla telecamera ($1AB8A): 48 px in piu' per lato */
    { 0x12070, 2, 0xFA, 0x12A }, { 0x12078, 2, 0x1F4, 0x254 }, { 0x12086, 2, 0x64, 0x94 },
    { 0x1208E, 2, 0xC8, 0x128 }, { 0x1AB96, 2, 0x64, 0x94 }, { 0x1ABA4, 2, 0xC8, 0x128 },
};
#define N_LARGO ((int)(sizeof LARGO / sizeof LARGO[0]))

/* Lo stato: s_formato e' il formato in uso (la scelta del runner, presa a un momento sicuro);
 * s_tabella dice quali valori sono in memoria: quelli larghi solo nello schermo di gioco, perche'
 * la routine degli oggetti ($B55C) e il ripristino ($BAD0) disegnano anche nell'intro e nel
 * titolo (Zool appeso al logo), in schermi da 176 byte.  Lo schermo di gioco comincia con la
 * schermata intera ($1CC4A) e finisce quando la lista copper non e' piu' $C334. */
static int s_formato, s_tabella, s_in_gioco, s_attesa_gioco;

static void scrivi_tabella(int largo) {
    for (int i = 0; i < N_LARGO; i++) {
        uint32_t v = largo ? LARGO[i].largo : LARGO[i].stretto;
        if (LARGO[i].n == 4) m68k_write32(LARGO[i].a, v); else m68k_write16(LARGO[i].a, (uint16_t)v);
    }
    s_tabella = largo;
}

static void controlla_tabella(void) {
    for (int i = 0; i < N_LARGO; i++) {
        uint32_t v = LARGO[i].n == 4 ? m68k_read32(LARGO[i].a) : m68k_read16(LARGO[i].a);
        if (v != LARGO[i].stretto) {
            fprintf(stderr, "[zool] schermo largo: a $%X c'e' $%X, atteso $%X: 16:9 spento\n",
                    LARGO[i].a, v, LARGO[i].stretto);
            g_amiga_formato_possibile = 0;
            return;
        }
    }
    g_amiga_formato_possibile = 1;
}

/* le righe larghe: quelle del gioco (lista copper $C334, dalla riga $3C) */
uint16_t amiga_hw_registro(uint32_t off);
static int lista_del_gioco(void) {
    return ((uint32_t)amiga_hw_registro(0x80) << 16 | amiga_hw_registro(0x82)) == 0xC334u;
}
static int riga_del_gioco(int riga) { return s_tabella && riga >= 0x3C && lista_del_gioco(); }

/* il formato del runner, fuori dallo schermo di gioco (a fine quadro) */
static void prendi_formato(void) {
    s_formato = g_amiga_formato_possibile && g_amiga_formato_largo;
    g_amiga_largo = s_formato ? LARGO_PX : 0;
}

/* Cambio di formato mentre si gioca: all'inizio del disegno degli oggetti ($BA1C, ogni quadro di
 * gioco), dopo il ripristino dello sfondo e lo scroll.  Si scrivono le costanti, si ridisegna la
 * schermata nei tre buffer (con il passo nuovo) e si buttano i ripristini degli oggetti, che
 * hanno il passo vecchio: gli oggetti si ridisegnano da soli. */
static void cambia_formato_in_gioco(void) {
    prendi_formato();
    scrivi_tabella(s_formato);
    salva_registri();
    static const uint32_t buffer[3] = { 0x52700u, 0x62700u, 0x72700u };
    for (int i = 0; i < 3; i++) {
        g_cpu.D[7] = buffer[i];
        chiama(0x1CC4Au);
    }
    rimetti_registri();
    m68k_write32(0x5C68u, 0);
    m68k_write32(0x6208u, 0);
}

/* a fine quadro: uscita dallo schermo di gioco e cambio di formato fuori dal gioco */
static void stato_formato(void) {
    /* ZOOL_CAMBIA_FORMATO=q1,q2,...: a quei quadri si inverte il formato (prove senza finestra) */
    const char *cambi = getenv("ZOOL_CAMBIA_FORMATO");
    for (const char *c = cambi; c && *c; c += strcspn(c, ",") + (c[strcspn(c, ",")] ? 1 : 0))
        if ((uint64_t)atol(c) == g_os_quadri) g_amiga_formato_largo = !g_amiga_formato_largo;
    if (lista_del_gioco()) s_attesa_gioco = 0;
    else if (!s_attesa_gioco && s_in_gioco) {
        s_in_gioco = 0;
        if (s_tabella) scrivi_tabella(0);
    }
    if (!s_in_gioco) prendi_formato();
}

/* ------------------------------------------------------------ musica ed effetti insieme
 * $14FC (opzioni del titolo): 0 = effetti, 1-4 = un brano (tabella a $8778: 14 byte, il nome del file
 * del disco 1).  A $8714, all'inizio della partita, il gioco carica il modulo a $2D920 e lascia i suoni:
 * qui il brano lo suona game/zool_musica.c e il gioco va in modalita' effetti ($14FC = 0).  Al titolo
 * ($7CC8) la musica si ferma e $14FC torna il brano scelto.  Gli effetti ci sono sempre, quindi nelle
 * opzioni "MUSIC ... EFFECTS" non c'e' piu': prima del disegno della riga ($9DCC) uno 0 diventa il brano
 * dall'altra parte del giro (da ROCK indietro: FUNK; da FUNK avanti: ROCK). */
static int s_brano, s_brano_opzioni;          /* l'ultimo brano mostrato nelle opzioni (0 = nessuno) */
static int s_scelto = 1, s_rimetti_14fc;       /* il brano della partita (di partenza ROCK); $14FC da rimettere */
int zool_musica_avvia(const uint8_t *mod, size_t n);
void zool_musica_ferma(void);
void zool_musica_mixa(int16_t *buf, int n, int volume);

/* ZOOL_SENZA=scritta,oggetti,musica: spegne quelle aggiunte (per cercare differenze con l'interprete) */
static int senza(const char *cosa) { const char *e = getenv("ZOOL_SENZA"); return e && strstr(e, cosa); }

/* $9DCC, le opzioni: niente EFFECTS, solo i brani */
static void opzione_brano(void) {
    int b = m68k_read16(0x14FCu);
    if (b < 1 || b > 4) b = !s_brano_opzioni ? s_scelto : s_brano_opzioni == 1 ? 4 : 1;
    m68k_write16(0x14FCu, (uint16_t)b);
    s_brano_opzioni = s_scelto = b;
}

static int avvia_brano(int brano);
static void musica_partita(void) {
    if (senza("musica")) return;
    if (getenv("ZOOL_BRANO")) m68k_write16(0x14FCu, (uint16_t)atoi(getenv("ZOOL_BRANO")));   /* prove */
    int brano = m68k_read16(0x14FCu);
    s_rimetti_14fc = brano;
    if (brano < 1 || brano > 4) brano = s_scelto;        /* mai solo effetti: il brano scelto, di partenza ROCK */
    if (avvia_brano(brano)) m68k_write16(0x14FCu, 0);
}

/* suona il brano 1-4 (il file del disco 1 dalla tabella $8778); 1 = fatto */
static int avvia_brano(int brano) {
    if (!s_trk[1]) return 0;
    char nome[11] = { 0 };
    for (int i = 0; i < 10; i++) nome[i] = (char)m68k_read8(0x8778u + 14u * (uint32_t)brano + (uint32_t)i);
    const uint8_t *dir = s_trk[1] + 3 * TRACCIA;        /* la directory: voci da 24 byte */
    for (int v = 0; v < TRACCIA / 24; v++) {
        const uint8_t *e = dir + v * 24;
        if (strncmp((const char *)e, nome, 16)) continue;
        uint32_t pos = (uint32_t)e[16] << 24 | e[17] << 16 | e[18] << 8 | e[19];
        uint32_t lun = (uint32_t)e[20] << 24 | e[21] << 16 | e[22] << 8 | e[23];
        if (pos + lun > N_TRACCE * TRACCIA || !zool_musica_avvia(s_trk[1] + pos, lun)) return 0;
        s_brano = brano;
        fprintf(stderr, "[musica] %s con gli effetti\n", nome);
        return 1;
    }
    return 0;
}

static void musica_titolo(void) {
    if (!s_brano) return;
    m68k_write16(0x14FCu, (uint16_t)s_rimetti_14fc);
    s_brano = 0;
    zool_musica_ferma();
}

/* ------------------------------------------------------------ il pulsante del salto
 * Nel gioco il salto e' il joystick in su: tenendolo, Zool salta di continuo (all'atterraggio riparte
 * nello stesso tick), e quanto lo si tiene in salita decide l'altezza (6 quadri: 66 pixel, 26 o piu': 100).
 * Attaccato a una parete ($1E4DC = $FF; fotogramma $67AC $2F/$30 parete a destra, $31/$32 a sinistra) si
 * stacca con la direzione opposta: da sola un saltino, con il su un salto corto o lungo.
 * Col pulsante Salto una pressione e' un salto, e solo se comincia a terra o attaccato a una parete (in aria
 * non conta, neanche all'atterraggio): il "su" resta tenuto finche' il pulsante e' premuto, e quando Zool,
 * dopo essere salito, comincia a scendere si spegne fino al rilascio (in discesa non serve, e all'atterraggio
 * farebbe ripartire).  Dalla parete si aggiunge la direzione opposta solo finche' Zool se ne e' staccato
 * (8 pixel o 10 quadri): poi la direzione e' di nuovo del giocatore, che puo' girarsi in volo.  Premuto in
 * aria poco prima di attaccarsi (20 quadri), il salto parte quando Zool e' sulla parete.
 * Sulla parete la croce opposta da sola non stacca piu' (si stacca solo saltando); il su della tastiera
 * conta come un salto (gli si aggiunge la direzione opposta).  Fuori dal gioco il pulsante passa com'e'. */
int zool_in_gioco(void);
static int s_zool_aria;

/* a ogni quadro di gioco (dopo_il_quadro) */
static void stato_zool(void) {
    s_zool_aria = m68k_read8(0x1E49Du) != 0;
}

static int zool_parete(void) { return m68k_read8(0x1E4DCu) != 0; }
/* lato della parete: 1 a destra, -1 a sinistra */
static int zool_lato_parete(void) { return m68k_read16(0x67ACu) <= 0x30 ? 1 : -1; }

static int filtro_salto(int premuto, int su, int *verso) {
    static int stato, salito, y_prima, via, x_parete, quadri, attesa, su_prima;
    /* stato: 0 libero, 1 salto, 2 aspetta il rilascio, 3 premuto in aria: aspetta la parete */
    if (!zool_in_gioco()) { stato = 0; return premuto; }
    int parete = zool_parete();
    int su_nuovo = su && !su_prima;
    su_prima = su;
    if (su_nuovo && parete && stato == 0) premuto = 1;   /* il su della tastiera sulla parete: un salto */
    if (!premuto && !(stato == 1 && su)) {
        stato = 0;
        if (parete) *verso = 2 * zool_lato_parete();     /* sulla parete: la croce opposta non stacca */
        return 0;
    }
    int y = (int16_t)m68k_read16(0x150Au) + (int16_t)m68k_read16(0x1A30u);
    int x = (int16_t)m68k_read16(0x1508u) + (int16_t)m68k_read16(0x1A2Eu);
    if (stato == 3) {                                    /* premuto poco prima di attaccarsi alla parete */
        if (!s_zool_aria || ++attesa > 20) { stato = 2; return 0; }   /* atterrato o troppo tardi: non conta */
        if (!parete) return 0;
        stato = 0;
    }
    if (stato == 0) {
        if (s_zool_aria && !parete) { stato = 3; attesa = 0; return 0; }   /* in aria: vale solo per la parete */
        stato = 1; salito = 0; y_prima = y;
        via = parete ? -zool_lato_parete() : 0;          /* dalla parete: verso il lato opposto */
        x_parete = x; quadri = 0;
    }
    if (stato == 1) {
        if (y < y_prima) salito = 1;                     /* sale: il salto e' partito */
        int scende = y > y_prima;
        y_prima = y;
        if (salito && scende) { stato = 2; return 0; }   /* in discesa: basta, niente salto a ripetizione */
        if (via && (abs(x - x_parete) >= 8 || ++quadri > 10)) via = 0;   /* staccato: comanda il giocatore */
        *verso = via;
        return 1;
    }
    if (parete) *verso = 2 * zool_lato_parete();
    return 0;
}

/* nello schermo di gioco (per i trucchi) */
int zool_in_gioco(void) { return s_in_gioco && lista_del_gioco(); }

/* ------------------------------------------------------------ oggetti a 50 al secondo
 * Il gioco scorre gia' a 50 al secondo: ogni giro del ciclo ($6DB0-$723C, due VBlank) fa due mezzi passi
 * di telecamera e Zool (sprite), salva il primo in $1520/$151E/$1526/$152A/$152C (a $6E22) e nel secondo
 * VBlank $F75E rifa' la lista copper con quelli ($14EF).  Gli oggetti invece (bob, lista da $1B8C, x/y a
 * $0/$2 della struttura) si muovono e si disegnano una volta per giro ($BA1C nel buffer nascosto $1A3E).
 * Nel secondo quadro del giro (il gioco aspetta gia' a $6DB0 col giro dopo pronto) qui, prima del disegno,
 * su una copia della memoria: si cancellano gli oggetti dal buffer mostrato ($BA94 con $1A42/$1A3E
 * scambiati: la lista dei suoi ripristini), si mettono lo scorrimento del mezzo passo e gli oggetti a meta'
 * strada fra la posizione disegnata e quella nuova, si ridisegnano ($BA1C) nel buffer mostrato; dopo il
 * disegno la memoria torna com'era. */
#define MAX_OGG 128
static struct { uint32_t a; int16_t x, y; } s_ogg_prima[MAX_OGG], s_ogg_ora[MAX_OGG];
static int s_n_prima, s_n_ora, s_aspetta_scambio, s_rimetti, s_dentro;
static uint8_t *s_copia_mem;
int g_zool_oggetti_50 = 1;                     /* la scelta (zool_trucchi.c: menu e trucchi.ini) */

/* a $BA1C, ogni giro: le posizioni con cui il gioco disegna gli oggetti */
static void registra_oggetti(void) {
    memcpy(s_ogg_prima, s_ogg_ora, sizeof s_ogg_ora);
    s_n_prima = s_n_ora;
    s_n_ora = 0;
    uint32_t a = m68k_read32(0x1B8Cu);
    while (a != 0xFFFFFFFFu && a < 0x100000u && s_n_ora < MAX_OGG) {
        s_ogg_ora[s_n_ora].a = a;
        s_ogg_ora[s_n_ora].x = (int16_t)m68k_read16(a);
        s_ogg_ora[s_n_ora].y = (int16_t)m68k_read16(a + 2);
        s_n_ora++;
        a = m68k_read32(a + 0xE);
    }
}

/* una routine del gioco fuori dal conto dei cicli (siamo dentro la fine del quadro) */
static void chiama_fuori_tempo(uint32_t addr) {
    uint32_t cicli = g_cycle_accumulator, soglia = g_vblank_threshold;
    g_vblank_threshold = 0xFFFFFFFFu;
    salva_registri();
    chiama(addr);
    rimetti_registri();
    g_cycle_accumulator = cicli;
    g_vblank_threshold = soglia;
}

static void prima_del_disegno(void) {
    if (senza("oggetti")) return;
    if (!g_zool_oggetti_50 || !s_aspetta_scambio || !zool_in_gioco() || !s_n_ora) return;
    if (!s_copia_mem) s_copia_mem = malloc(g_amiga_mem_size);
    if (!s_copia_mem) return;
    memcpy(s_copia_mem, g_amiga_mem, g_amiga_mem_size);
    s_rimetti = s_dentro = 1;
    uint32_t mostrato = m68k_read32(0x1A42u), nascosto = m68k_read32(0x1A3Eu);
    /* via gli oggetti dal buffer mostrato: $BA94 sceglie la lista secondo $1A42 */
    m68k_write32(0x1A42u, nascosto);
    m68k_write32(0x1A3Eu, mostrato);
    chiama_fuori_tempo(0xBA94u);
    /* lo scorrimento che il VBlank ha messo su questo quadro (il mezzo passo) */
    m68k_write16(0x151Cu, m68k_read16(0x1520u));
    m68k_write8(0x151Au, m68k_read8(0x151Eu));
    m68k_write32(0x1522u, m68k_read32(0x1526u));
    m68k_write16(0x1A2Eu, m68k_read16(0x152Au));
    m68k_write16(0x1A30u, m68k_read16(0x152Cu));
    /* gli oggetti a meta' strada (quelli nuovi, o che saltano lontano, dove sono) */
    for (int i = 0; i < s_n_ora; i++)
        for (int j = 0; j < s_n_prima; j++) {
            if (s_ogg_prima[j].a != s_ogg_ora[i].a) continue;
            int dx = s_ogg_ora[i].x - s_ogg_prima[j].x, dy = s_ogg_ora[i].y - s_ogg_prima[j].y;
            if (dx > -48 && dx < 48 && dy > -48 && dy < 48) {
                m68k_write16(s_ogg_ora[i].a, (uint16_t)(s_ogg_prima[j].x + dx / 2));
                m68k_write16(s_ogg_ora[i].a + 2, (uint16_t)(s_ogg_prima[j].y + dy / 2));
            }
            break;
        }
    chiama_fuori_tempo(0xBA1Cu);
    s_dentro = 0;
}

/* La barra in alto (punti, %, tempo, vite) resta larga 320 pixel anche in 16:9: le sue righe non sono
 * righe larghe del primo piano.  Dopo il disegno, nelle righe della barra (margini neri, motivo viola ai due
 * bordi) i 48 pixel per lato si riempiono ripetendo le 8 colonne di solo motivo del bordo (passo 8, lo stesso
 * del motivo, allineato: continua senza stacchi). */
static int viola(uint32_t c) {
    return c == 0xFF660099u || c == 0xFF7700FFu || c == 0xFF440055u || c == 0xFF8800CCu;
}

static void barra_larga(void) {
    int L = g_amiga_largo;
    if (!s_tabella || L <= 0 || L % 8) return;
    uint32_t *fb = (uint32_t *)amiga_hw_framebuffer();
    for (int y = 0; y < 40; y++) {
        uint32_t *r = fb + (size_t)y * AMIGA_LARGHEZZA;
        int ok = r[0] == 0xFF000000u && r[2 * L + 319] == 0xFF000000u;
        for (int k = 0; ok && k < 8; k++) ok = viola(r[L + k]) && viola(r[L + 312 + k]);
        if (!ok) continue;
        for (int x = 0; x < L; x++) {
            r[x] = r[L + x % 8];
            r[L + 320 + x] = r[L + 312 + (L + 320 + x) % 8];
        }
    }
}

static void dopo_il_disegno(void) {
    if (!senza("barra")) barra_larga();
    if (!s_rimetti) return;
    memcpy(g_amiga_mem, s_copia_mem, g_amiga_mem_size);
    s_rimetti = 0;
}

static int agganci_largo(uint32_t pc) {
    switch (pc) {
    case 0x01CC4Au:                          /* la schermata intera: comincia lo schermo di gioco */
        if (!s_in_gioco) {
            s_in_gioco = s_attesa_gioco = 1;
            if (s_formato != s_tabella) scrivi_tabella(s_formato);
        }
        if (!s_tabella) return 0;
        schermata_larga();
        return 1;
    case 0x00BA1Cu:
        if (s_dentro) return 0;                  /* il ridisegno del quadro di mezzo (oggetti a 50) */
        registra_oggetti();
        if (s_in_gioco && g_amiga_formato_possibile &&
            (g_amiga_formato_largo != 0) != (s_formato != 0)) cambia_formato_in_gioco();
        return 0;
    }
    if (!s_tabella) return 0;
    switch (pc) {
    case 0x01C614u: colonna_larga(COL_SX); return 1;
    case 0x01C65Eu: colonna_larga(COL_DX); return 1;
    case 0x01C6F6u: riga_larga(0); return 1;
    case 0x01C6AEu: riga_larga(17); return 1;
    case 0x01CC0Eu: giro_anello(); return 1;
    }
    return 0;
}

/* la versione ECS: game/zool_ecs.c */
int zool_ecs(void);
int zool_ecs_istruzione(uint32_t pc);
void zool_ecs_quadro(uint64_t quadro);
void zool_ecs_avvia(void);

/* la versione CD32: game/zool_cd32.c */
int zool_cd32(void);
int zool_cd32_istruzione(uint32_t pc);
void zool_cd32_quadro(uint64_t quadro);
void zool_cd32_avvia(void);
int zool_cd32_sistema(uint32_t addr);

static int prima_istruzione(uint32_t pc) {
    if (zool_ecs()) return zool_ecs_istruzione(pc);
    if (zool_cd32()) return zool_cd32_istruzione(pc);
    if (agganci_largo(pc)) return 1;
    if (s_senza_smc < 0) s_senza_smc = getenv("ZOOL_SENZA_SMC") != NULL;
    if (s_senza_smc && (pc == 0xB82Cu || pc == 0x1AB98u || pc == 0x1ABA6u || pc == 0x1C4E2u)) return 0;
    switch (pc) {
    case 0x0148ECu: return lavoro_del_quadro();
    case 0x006CAEu: zool_trucchi_titolo(); return 0;     /* partita nuova: il mondo da $67B4 */
    case 0x008714u: musica_partita(); return 0;          /* inizio partita: musica ed effetti */
    case 0x007CC8u: musica_titolo(); return 0;           /* il titolo: di nuovo il brano nelle opzioni */
    case 0x009DCCu: opzione_brano(); return 0;           /* opzioni: solo i brani */
    case 0x006DB0u:                                      /* il giro dopo e' pronto (oggetti a 50) */
        if (amiga_stato_in_attesa()) amiga_stato_esegui();   /* savestate: qui lo stack del C e' sempre uguale */
        s_aspetta_scambio = 1;
        return 0;
    case 0x006DB6u: s_aspetta_scambio = 0; return 0;     /* lo scambio dei buffer */
    case 0x01AB98u:                          /* dopo addi.w #$64,D1 */
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[1] - FINESTRA_X + m68k_read16(0x1AB96u));
        return 0;
    case 0x01ABA6u: {                        /* dopo subi.w #$C8,D1, prima di bmi */
        uint16_t prima = (uint16_t)(g_cpu.D[1] + FINESTRA_X2), n = m68k_read16(0x1ABA4u);
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(prima - n);
        flag_sub(prima, n, 16, 1);
        return 0;
    }
    case 0x01C4E2u:                          /* dopo cmpi.l #n,$1A26, prima di bpl */
        flag_sub(m68k_read32(0x1A26u), m68k_read32(0x1C4DAu), 32, 0);
        return 0;
    case 0x00B82Cu:
        g_cpu.D[0] = (g_cpu.D[0] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[0] - 3u + m68k_read16(0xB82Au));
        return 0;
    case 0x00521Cu: leggi_traccia(); return 1;
    case 0x0054CAu: scrivi_traccia(); return 1;
    case 0x0088A8u: cerca_disco(); return 0;     /* poi la routine vera */
    }
    return 0;
}
/* ------------------------------------------------------------ savestate
 * Si salva e si carica a $6DB0 (jsr dell'attesa del VBlank nel ciclo di gioco): oltre a memoria e chip,
 * le variabili degli agganci.  Il brano: se ne suona un altro, riparte quello dello stato. */
static void stato_gioco(amiga_stato_t *st) {
    int brano = s_brano;
    AMIGA_STATO_VAR(st, s_disco);
    AMIGA_STATO_VAR(st, s_formato); AMIGA_STATO_VAR(st, s_tabella);
    AMIGA_STATO_VAR(st, s_in_gioco); AMIGA_STATO_VAR(st, s_attesa_gioco);
    AMIGA_STATO_VAR(st, brano); AMIGA_STATO_VAR(st, s_rimetti_14fc);
    AMIGA_STATO_VAR(st, s_zool_aria);
    AMIGA_STATO_VAR(st, s_ogg_prima); AMIGA_STATO_VAR(st, s_ogg_ora);
    AMIGA_STATO_VAR(st, s_n_prima); AMIGA_STATO_VAR(st, s_n_ora);
    if (!st->carica || brano == s_brano) return;
    zool_musica_ferma();
    s_brano = 0;
    if (brano) avvia_brano(brano);
}
static int stato_possibile(void) { return zool_in_gioco(); }

/* ------------------------------------------------------------ codice non tradotto */

#define MAX_MISS 2048
static uint32_t s_miss[MAX_MISS];
static int s_n_miss;

static int registra_miss(uint32_t a) {
    for (int i = 0; i < s_n_miss; i++) if (s_miss[i] == a) return 0;
    if (s_n_miss < MAX_MISS) s_miss[s_n_miss++] = a;
    return 1;
}

static int al_miss(uint32_t addr) {
    addr &= 0xFFFFFFu;
    if (zool_cd32() && zool_cd32_sistema(addr)) return 1;     /* le librerie finte del CD32 */
    if (registra_miss(addr))
        fprintf(stderr, "[miss $%06X] quadro %llu, ritorno $%06X, D0=%08X A0=%06X\n", addr,
                (unsigned long long)g_os_quadri, (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu,
                g_cpu.D[0], g_cpu.A[0] & 0xFFFFFFu);
    zool_scoperta(addr, 1);
    zool_interpreta_fino_al_ritorno(addr);
    return 1;
}

void zool_stampa_miss(void) {
    for (int i = 0; i < s_n_miss; i++) fprintf(stderr, "[miss %3d] $%06X\n", i, s_miss[i]);
    fprintf(stderr, "totale miss: %d\n", s_n_miss);
    zool_stampa_interprete();
}

/* ------------------------------------------------------------ diagnostica */

uint16_t amiga_hw_registro(uint32_t off);

/* ZOOL_COPPER=quadro: a quel quadro la lista copper attiva (COP1LC) decodificata e i
 * registri video, su stderr */
static void dopo_il_quadro(uint64_t quadro) {
    if (zool_ecs()) { zool_ecs_quadro(quadro); return; }
    if (zool_cd32()) { zool_cd32_quadro(quadro); return; }
    stato_formato();
    if (zool_in_gioco()) stato_zool();
    zool_trucchi_quadro(zool_in_gioco());
    if (!senza("scritta")) zool_scritta_titolo();                     /* "SPACE OR SELECT FOR OPTIONS" (game/zool_scritta.c) */
    static long q = -2;
    if (q == -2) q = getenv("ZOOL_COPPER") ? atol(getenv("ZOOL_COPPER")) : -1;
    if (q < 0 || (long)quadro != q) return;
    uint32_t pc = (uint32_t)amiga_hw_registro(0x80) << 16 | amiga_hw_registro(0x82);
    fprintf(stderr, "[copper] q%llu COP1LC $%06X DMACON %04X BPLCON0 %04X\n", (unsigned long long)quadro, pc,
            amiga_hw_registro(0x02), amiga_hw_registro(0x100));
    for (int i = 0; i < 1000; i++, pc += 4) {
        uint16_t a = m68k_read16(pc), b = m68k_read16(pc + 2);
        fprintf(stderr, "[copper]   $%06X %04X %04X%s\n", pc, a, b, a & 1 ? (b & 1 ? "  SKIP" : "  WAIT") : "");
        if (a == 0xFFFF && b == 0xFFFE) break;
    }
}

/* ZOOL_SMC=quadro: da quel quadro, ogni scrittura (della CPU) sul primo word di un'istruzione tradotta, una volta
 * per indirizzo, con il ritorno dell'ultima chiamata.  Serve istruzioni.bin accanto all'exe
 * (bitmap degli indirizzi delle istruzioni, dai commenti del C generato). */
extern int (*g_amiga_osserva_scrittura)(uint32_t a, int blitter);
extern uint32_t g_amiga_ultimo_ritorno;
static uint8_t *s_istruzioni, *s_smc_visti;
static long s_smc_da;

static int osserva_smc(uint32_t a, int blitter) {
    if (blitter || a >= 0x100000u || (long)g_os_quadri < s_smc_da || !(s_istruzioni[a >> 3] >> (a & 7) & 1)) return 0;
    if (s_smc_visti[a >> 3] >> (a & 7) & 1) return 0;
    s_smc_visti[a >> 3] |= (uint8_t)(1u << (a & 7));
    fprintf(stderr, "[smc] q%llu scrittura su codice $%06X (era %04X) rit $%06X\n", (unsigned long long)g_os_quadri,
            a, m68k_read16(a & ~1u), g_amiga_ultimo_ritorno);
    return 0;
}

/* ZOOL_OSSERVA=indirizzo (esadecimale): ogni scrittura della CPU su quel byte, col ritorno
 * dell'ultima chiamata (per trovare chi cambia una variabile) */
static uint32_t s_osserva = 0xFFFFFFFFu;
static int osserva_byte(uint32_t a, int blitter) {
    if (!blitter && a == s_osserva)
        fprintf(stderr, "[osserva] q%llu scrive $%06X (era %02X) rit $%06X\n", (unsigned long long)g_os_quadri,
                a, m68k_read8(a), g_amiga_ultimo_ritorno);
    return 0;
}

static void prepara_smc(void) {
    if (getenv("ZOOL_OSSERVA")) {
        s_osserva = (uint32_t)strtoul(getenv("ZOOL_OSSERVA"), NULL, 16);
        g_amiga_osserva_scrittura = osserva_byte;
        return;
    }
    if (!getenv("ZOOL_SMC")) return;
    s_smc_da = atol(getenv("ZOOL_SMC"));
    FILE *f = fopen("istruzioni.bin", "rb");
    if (!f) { fprintf(stderr, "[smc] manca istruzioni.bin\n"); return; }
    s_istruzioni = calloc(1, 0x100000 / 8);
    s_smc_visti = calloc(1, 0x100000 / 8);
    if (fread(s_istruzioni, 1, 0x100000 / 8, f) == 0x100000 / 8) g_amiga_osserva_scrittura = osserva_smc;
    fclose(f);
}

/* ------------------------------------------------------------ avvio */

static void avvia_gioco(void) {
    if (zool_ecs()) { prepara_smc(); zool_ecs_avvia(); return; }
    if (zool_cd32()) { prepara_smc(); zool_cd32_avvia(); return; }
    s_trk[1] = leggi_trk(1);
    s_trk[2] = leggi_trk(2);
    prepara_smc();
    m68k_write32(4, EXECBASE_FINTA);
    zool_trucchi_avvia();
    g_amiga_prima_del_disegno = prima_del_disegno;
    g_amiga_audio_extra = zool_musica_mixa;
    if (!senza("salto")) {
        g_amiga_filtro_salto = filtro_salto;
        g_amiga_in_gioco = zool_in_gioco;
    }
    g_amiga_dopo_il_disegno = dopo_il_disegno;
    g_amiga_stato_gioco = stato_gioco;
    g_amiga_stato_possibile = stato_possibile;
    controlla_tabella();
    prendi_formato();
    g_amiga_riga_larga = riga_del_gioco;
    g_amiga_pf2_riga = 80;                     /* lo sfondo: righe da 80 byte, si ripete ogni 40 */
    g_amiga_pf2_periodo = 40;
    g_cpu.A[7] = 0x14EC;
    g_cpu.SR = 0x2700;
    /* ZOOL_INTERPRETA=1: tutto il gioco con Musashi (stesso hardware): per capire se un errore
     * e' del C tradotto o del runner */
    if (getenv("ZOOL_INTERPRETA_IRQ")) {   /* solo i gestori di interrupt con Musashi */
        extern void (*g_amiga_esegui)(uint32_t pc);
        extern int g_zool_interprete_puro;
        g_zool_interprete_puro = 1;
        g_amiga_esegui = zool_interpreta_fino_al_ritorno;
    }
    if (getenv("ZOOL_INTERPRETA")) {
        extern int g_zool_interprete_puro;
        extern void (*g_amiga_esegui)(uint32_t pc);
        g_zool_interprete_puro = 1;
        g_amiga_esegui = zool_interpreta_fino_al_ritorno;
        g_cpu.A[7] = 0xFFF00u; m68k_write32(g_cpu.A[7], 0);
        zool_interpreta_fino_al_ritorno(0x1002u);
    } else
    call_by_address(0x1002u);
    fprintf(stderr, "[zool] il gioco e' tornato da $1002\n");
}

const GameSpec g_game_spec = {
    .display_name      = "Zool",
    .short_name        = "Zool",
    .call_entry_point  = avvia_gioco,
    .instruction_hook  = prima_istruzione,
    .dispatch_override = al_miss,
    .on_frame_post     = dopo_il_quadro,
    .mods              = zool_trucchi_mods,
};

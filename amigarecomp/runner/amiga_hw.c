/* amiga_hw.c - chip custom, CIA-A e video di un A500 (OCS), quanto basta ai
 * giochi che prendono la macchina.
 *
 * Video: a fine quadro il copper (MOVE e WAIT) viene eseguito riga per riga
 * e i bitplane producono i pixel nella finestra di visualizzazione
 * DIWSTRT/DIWSTOP, con il fetch DDFSTRT/DDFSTOP, lo scroll BPLCON1 e i modi
 * EHB e HAM.
 * Blitter: istantaneo alla scrittura di BLTSIZE (area, riempimento, linee).
 * Tastiera: un codice per quadro nel registro seriale del CIA-A, come fa il
 * controller della tastiera dell'Amiga, con l'interrupt PORTS.
 */
#include "amiga_hw.h"
#include "amiga_debug.h"
#include "amiga_paula.h"
#include "amiga_cia.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "genesis_runtime.h"     /* g_cycle_accumulator: posizione del pennello */

uint8_t *g_amiga_mem;
uint32_t g_amiga_mem_size;
uint64_t g_amiga_letture_vhpos;     /* diagnostica: letture di VHPOSR */

static uint16_t s_custom[0x100];
static void scrivi_colore(int n, uint16_t v);
static void sprite_puntatore(uint32_t reg);
static void sprite_registro(uint32_t off, uint16_t v);
extern int g_amiga_aga;
static uint16_t s_dmacon, s_intena, s_intreq;
static uint32_t s_quadro[AMIGA_LARGHEZZA * AMIGA_ALTEZZA];
uint32_t *g_amiga_marchi, g_amiga_marchio_ora;
int (*g_amiga_osserva_scrittura)(uint32_t a, int blitter);
void (*g_amiga_osserva_blit)(void);
static uint32_t s_marchi_quadro[AMIGA_LARGHEZZA * AMIGA_ALTEZZA];
static uint32_t s_riga_piano0[AMIGA_ALTEZZA];          /* indirizzo del primo bitplane a ogni riga mostrata */
static int s_altezza_visibile = AMIGA_ALTEZZA_GIOCO;   /* righe della finestra video (DIWSTRT-DIWSTOP) */
static int s_larghezza_visibile = AMIGA_LARGHEZZA_GIOCO;
static int s_blit_zero = 1;                            /* BZERO di DMACONR */
static unsigned long s_quadri;

static uint8_t s_tasti[64];
static int s_n_tasti;

static int s_fuoco1, s_fuoco2, s_su, s_giu, s_sx, s_dx, s_mx, s_my, s_destro;
static int s_pot_x = 128, s_pot_y = 128;       /* joystick analogico, 0-255 */

static uint16_t leggi_mem16(uint32_t a) {
    a &= 0xFFFFFEu;
    return a + 1 < g_amiga_mem_size ? (uint16_t)(g_amiga_mem[a] << 8 | g_amiga_mem[a + 1]) : 0;
}

/* istante attuale in cicli CPU dall'avvio: quadri completati + posizione nel quadro */
static uint64_t adesso(void) {
    return (uint64_t)s_quadri * AMIGA_CICLI_QUADRO + g_cycle_accumulator / g_amiga_cpu_x;
}

/* ------------------------------------------------------------ blitter */

static uint32_t reg_pt(uint32_t off) {
    return ((uint32_t)s_custom[off / 2] << 16 | s_custom[off / 2 + 1]) & 0xFFFFFEu;
}
static void metti_pt(uint32_t off, uint32_t v) {
    s_custom[off / 2] = (uint16_t)(v >> 16);
    s_custom[off / 2 + 1] = (uint16_t)v;
}
static void scrivi_mem16(uint32_t a, uint16_t v) {
    a &= 0xFFFFFEu;
    if (a + 1 < g_amiga_mem_size) {
        if (g_amiga_osserva_scrittura && g_amiga_osserva_scrittura(a, 1)) return;
        g_amiga_mem[a] = (uint8_t)(v >> 8); g_amiga_mem[a + 1] = (uint8_t)v;
        if (g_amiga_marchi) g_amiga_marchi[a] = g_amiga_marchi[a + 1] = g_amiga_marchio_ora;
    }
}
static uint16_t minterm(uint8_t lf, uint16_t a, uint16_t b, uint16_t c) {
    uint16_t r = 0;
    if (lf & 0x80) r |= a & b & c;
    if (lf & 0x40) r |= a & b & ~c;
    if (lf & 0x20) r |= a & ~b & c;
    if (lf & 0x10) r |= a & ~b & ~c;
    if (lf & 0x08) r |= ~a & b & c;
    if (lf & 0x04) r |= ~a & b & ~c;
    if (lf & 0x02) r |= ~a & ~b & c;
    if (lf & 0x01) r |= ~a & ~b & ~c;
    return r;
}

static void blit_area(uint16_t size) {
    uint16_t con0 = s_custom[0x40 / 2], con1 = s_custom[0x42 / 2];
    uint32_t pa = reg_pt(0x50), pb = reg_pt(0x4C), pc = reg_pt(0x48), pd = reg_pt(0x54);
    int16_t ma = (int16_t)(s_custom[0x64 / 2] & 0xFFFE), mb = (int16_t)(s_custom[0x62 / 2] & 0xFFFE);
    int16_t mc = (int16_t)(s_custom[0x60 / 2] & 0xFFFE), md = (int16_t)(s_custom[0x66 / 2] & 0xFFFE);
    int alto = size >> 6, largo = size & 63;
    int discesa = (con1 & 2) != 0, usa_a = con0 & 0x800, usa_b = con0 & 0x400, usa_c = con0 & 0x200, usa_d = con0 & 0x100;
    int sa = con0 >> 12, sb = con1 >> 12, passo = discesa ? -2 : 2;
    int riempi = discesa && (con1 & 0x18), esclusivo = (con1 & 0x10) != 0;
    uint16_t ad = s_custom[0x74 / 2], bd = s_custom[0x72 / 2], cd = s_custom[0x70 / 2];
    uint16_t a_prima = 0, b_prima = 0;
    uint8_t lf = (uint8_t)con0;
    if (!alto) alto = 1024;
    if (!largo) largo = 64;
    s_blit_zero = 1;
    for (int y = 0; y < alto; y++) {
        int riporto = (con1 & 4) != 0;     /* FCI */
        for (int x = 0; x < largo; x++) {
            if (usa_a) { ad = leggi_mem16(pa); pa += (uint32_t)passo; }
            if (usa_b) { bd = leggi_mem16(pb); pb += (uint32_t)passo; }
            if (usa_c) { cd = leggi_mem16(pc); pc += (uint32_t)passo; }
            uint16_t am = ad;
            if (x == 0) am &= s_custom[0x44 / 2];
            if (x == largo - 1) am &= s_custom[0x46 / 2];
            uint16_t as, bs;
            if (discesa) {
                as = (uint16_t)(((uint32_t)am << 16 | a_prima) >> (16 - sa));
                bs = (uint16_t)(((uint32_t)bd << 16 | b_prima) >> (16 - sb));
            } else {
                as = (uint16_t)(((uint32_t)a_prima << 16 | am) >> sa);
                bs = (uint16_t)(((uint32_t)b_prima << 16 | bd) >> sb);
            }
            a_prima = am;
            b_prima = bd;
            uint16_t d = minterm(lf, as, bs, cd);
            if (riempi) {
                uint16_t f = 0;
                for (int b = 0; b < 16; b++) {
                    int pieno = (d >> b) & 1, esce;
                    if (esclusivo) { riporto ^= pieno; esce = riporto; }
                    else { esce = pieno | riporto; riporto ^= pieno; }
                    f |= (uint16_t)(esce << b);
                }
                d = f;
            }
            if (d) s_blit_zero = 0;
            if (usa_d) { scrivi_mem16(pd, d); pd += (uint32_t)passo; }
        }
        if (discesa) {
            pa -= (uint32_t)(int32_t)ma; pb -= (uint32_t)(int32_t)mb;
            pc -= (uint32_t)(int32_t)mc; pd -= (uint32_t)(int32_t)md;
        } else {
            pa += (uint32_t)(int32_t)ma; pb += (uint32_t)(int32_t)mb;
            pc += (uint32_t)(int32_t)mc; pd += (uint32_t)(int32_t)md;
        }
    }
    metti_pt(0x50, pa); metti_pt(0x4C, pb); metti_pt(0x48, pc); metti_pt(0x54, pd);
}

static void blit_linea(uint16_t size) {
    uint16_t con0 = s_custom[0x40 / 2], con1 = s_custom[0x42 / 2];
    uint32_t pc = reg_pt(0x48);
    int32_t pa = (int16_t)s_custom[0x52 / 2];   /* l'errore di Bresenham sta in BLTAPTL */
    int16_t ma = (int16_t)s_custom[0x64 / 2], mb = (int16_t)s_custom[0x62 / 2], mc = (int16_t)s_custom[0x60 / 2];
    int alto = size >> 6, sh = con0 >> 12, sb = con1 >> 12;
    int segno = (con1 & 0x40) != 0, singolo = (con1 & 2) != 0, punto_fatto = 0;
    uint16_t adat = s_custom[0x74 / 2] & s_custom[0x44 / 2], bdat = s_custom[0x72 / 2];
    uint8_t lf = (uint8_t)con0;
    if (!alto) alto = 1024;
    s_blit_zero = 1;
    for (int i = 0; i < alto; i++) {
        uint16_t c = leggi_mem16(pc), b = (bdat >> sb) & 1 ? 0xFFFF : 0;
        uint16_t d = minterm(lf, (uint16_t)(adat >> sh), b, c);
        if (d) s_blit_zero = 0;
        if (!singolo || !punto_fatto) scrivi_mem16(pc, d);
        punto_fatto = 1;
        sb = (sb - 1) & 15;
#define PIU_X() do { if (++sh == 16) { sh = 0; pc += 2; } } while (0)
#define MENO_X() do { if (sh-- == 0) { sh = 15; pc -= 2; } } while (0)
#define PIU_Y() do { pc += (uint32_t)(int32_t)mc; punto_fatto = 0; } while (0)
#define MENO_Y() do { pc -= (uint32_t)(int32_t)mc; punto_fatto = 0; } while (0)
        pa = (int16_t)(pa + (segno ? mb : ma));
        if (!segno) {
            if (con1 & 0x10) { if (con1 & 8) MENO_X(); else PIU_X(); }
            else { if (con1 & 8) MENO_Y(); else PIU_Y(); }
        }
        if (con1 & 0x10) { if (con1 & 4) MENO_Y(); else PIU_Y(); }
        else { if (con1 & 4) MENO_X(); else PIU_X(); }
        segno = pa < 0;
    }
    s_custom[0x52 / 2] = (uint16_t)pa;
    metti_pt(0x48, pc);
    metti_pt(0x54, pc);
    s_custom[0x40 / 2] = (uint16_t)((con0 & 0x0FFF) | sh << 12);
}

/* AMIGA_CONTA_REG=quadro: le scritture a ogni registro custom in quel quadro (CPU e copper),
 * stampate all'inizio del quadro dopo */
static uint32_t s_conta_reg[0x100];
static long s_conta_quadro = -2;

/* la prossima scrittura del registro off prende il valore v: per il codice automodificante
 * che scrive l'immediato di un `move.w #imm,$DFFxxx` (game/zool_spec.c) */
static uint32_t s_sost_off = 0xFFFF;
static uint16_t s_sost_v;
void amiga_hw_sostituisci_scrittura(uint32_t off, uint16_t v) { s_sost_off = off & 0x1FE; s_sost_v = v; }

static void scrivi_custom(uint32_t off, uint16_t v) {
    g_dstat.custom_s++;
    off &= 0x1FE;
    if (off == s_sost_off) { v = s_sost_v; s_sost_off = 0xFFFF; }
    if (s_conta_quadro == -2) s_conta_quadro = getenv("AMIGA_CONTA_REG") ? atol(getenv("AMIGA_CONTA_REG")) : -1;
    if ((long)s_quadri == s_conta_quadro) s_conta_reg[off / 2]++;
    if (off == 0x058 && g_amiga_osserva_blit) { s_custom[0x58 / 2] = v; g_amiga_osserva_blit(); }
    if (off == 0x058) {                               /* BLTSIZE: parte e finisce subito */
        static long log_da = -2, log_a;               /* AMIGA_LOG_BLIT=quadro[:fino]: i blit di quei quadri */
        if (log_da == -2) {
            const char *e = getenv("AMIGA_LOG_BLIT");
            char *fine = NULL;
            log_da = e ? strtol(e, &fine, 10) : -1;
            log_a = fine && *fine == ':' ? strtol(fine + 1, NULL, 10) : log_da;
        }
        if (log_da >= 0 && (long)s_quadri >= log_da && (long)s_quadri <= log_a)
            fprintf(stderr, "[blit] q%lu con %04X %04X A %06X B %06X C %06X D %06X mod %d %d %d %d alto %d largo %d prima %04X ultima %04X dati %04X %04X rit %06X\n",
                    s_quadri, s_custom[0x40 / 2], s_custom[0x42 / 2], reg_pt(0x50), reg_pt(0x4C), reg_pt(0x48), reg_pt(0x54),
                    (int16_t)s_custom[0x64 / 2], (int16_t)s_custom[0x62 / 2], (int16_t)s_custom[0x60 / 2], (int16_t)s_custom[0x66 / 2],
                    v >> 6 ? v >> 6 : 1024, v & 63 ? v & 63 : 64, s_custom[0x44 / 2], s_custom[0x46 / 2],
                    s_custom[0x74 / 2], s_custom[0x72 / 2], g_amiga_ultimo_ritorno);
        if (s_custom[0x42 / 2] & 1) blit_linea(v); else blit_area(v);
        s_intreq |= 0x0040;                           /* BLIT */
        amiga_interrupt_presto();
        return;
    }
    if (off >= 0x0A0 && off < 0x0E0) {                /* audio: prima si genera fin qui */
        amiga_paula_avanza(adesso());
        amiga_paula_registro(off, v);
    }
    switch (off) {
    case 0x096: {
        uint16_t prima = s_dmacon;
        s_dmacon = (v & 0x8000) ? (uint16_t)(s_dmacon | (v & 0x7FFF)) : (uint16_t)(s_dmacon & ~v);
        if ((prima ^ s_dmacon) & 0x020F) {
            amiga_paula_avanza(adesso());
            amiga_paula_dmacon(prima, s_dmacon);
        }
        return;
    }
    case 0x09A:
        {   /* AMIGA_LOG_INTENA=1: ogni scrittura, con il ritorno dell'ultima chiamata */
            static int log = -1;
            extern uint32_t g_amiga_ultimo_ritorno;
            if (log < 0) log = getenv("AMIGA_LOG_INTENA") != NULL;
            if (log) fprintf(stderr, "[intena] q%lu scrive %04X (era %04X) rit $%06X\n", s_quadri, v, s_intena,
                             g_amiga_ultimo_ritorno);
        }
        s_intena = (v & 0x8000) ? (uint16_t)(s_intena | (v & 0x7FFF)) : (uint16_t)(s_intena & ~v);
        amiga_interrupt_presto();
        return;
    case 0x09C:
        s_intreq = (v & 0x8000) ? (uint16_t)(s_intreq | (v & 0x7FFF)) : (uint16_t)(s_intreq & ~v);
        amiga_interrupt_presto();
        return;
    case 0x088: return;                  /* COPJMP1: il copper riparte da COP1LC a ogni quadro */
    }
    s_custom[off / 2] = v;
    if (off >= 0x180 && off < 0x1C0) scrivi_colore((int)(off - 0x180) / 2, v);
    else if (off >= 0x120 && off < 0x140) sprite_puntatore(off & ~2u);
    else if (off >= 0x140 && off < 0x180) sprite_registro(off, v);
}

static uint16_t joydat(int su, int giu, int sx, int dx) {
    int b1 = dx, b9 = sx, b0 = giu ^ dx, b8 = su ^ sx;
    return (uint16_t)(b9 << 9 | b8 << 8 | b1 << 1 | b0);
}

static uint16_t leggi_custom(uint32_t off) {
    off &= 0x1FE;
    g_dstat.custom_l++;
    uint32_t t = g_cycle_accumulator / g_amiga_cpu_x;      /* tempo dei chip, non della CPU */
    uint32_t riga = t / AMIGA_CICLI_RIGA, h = (t % AMIGA_CICLI_RIGA) / 2;
    switch (off) {
    case 0x002: return (uint16_t)(s_dmacon | (s_blit_zero ? 0x2000 : 0));
    /* VPOSR: quadro lungo, id di Agnus (Alice AGA $23, ECS 8372 $20; NTSC $33/$30) */
    case 0x004: return (uint16_t)(0x8000u | (g_amiga_aga ? 0x2300u : 0x2000u) | (g_amiga_ntsc ? 0x1000u : 0u) |
                                  ((riga >> 8) & 1));
    case 0x07C: return g_amiga_aga ? 0x00F8 : 0x00FC;            /* DENISEID: Lisa o ECS Denise */
    case 0x006: g_amiga_letture_vhpos++; return (uint16_t)((riga & 0xFF) << 8 | (h & 0xFF));
    case 0x00A: return (uint16_t)((s_my & 0xFF) << 8 | (s_mx & 0xFF));
    case 0x00C: return joydat(s_su, s_giu, s_sx, s_dx);
    case 0x014: return (uint16_t)(s_pot_x << 8 | s_pot_y);   /* POT1DAT */
    case 0x016: return (uint16_t)(0xFF00 & ~(s_destro ? 0x0400 : 0));   /* POTGOR: DATLY = destro porta 0 */
    case 0x01C: return s_intena;
    case 0x01E: return s_intreq;
    }
    return s_custom[off / 2];
}

/* AMIGA_LOG_LETTURE=da:a  le letture di chip custom e CIA fra quei quadri (con il ritorno
 * dell'ultima chiamata), per capire su cosa aspetta un ciclo del gioco */
static void log_lettura(uint32_t a, int largo) {
    static long da = -2, fino;
    if (da == -2) {
        const char *e = getenv("AMIGA_LOG_LETTURE");
        char *f = NULL;
        da = e ? strtol(e, &f, 10) : -1;
        fino = f && *f == ':' ? strtol(f + 1, NULL, 10) : da;
    }
    if (da >= 0 && (long)s_quadri >= da && (long)s_quadri <= fino)
        fprintf(stderr, "[lettura] q%lu %s $%06X rit $%06X\n", s_quadri, largo ? "w" : "b", a, g_amiga_ultimo_ritorno);
}

uint8_t amiga_hw_read8(uint32_t a) {
    log_lettura(a, 0);
    if (a >= 0xBF0000 && a < 0xC00000) g_dstat.cia++;
    if (a >= 0xDFF000 && a < 0xDFF200) {
        uint16_t v = leggi_custom(a & ~1u);
        return (a & 1) ? (uint8_t)v : (uint8_t)(v >> 8);
    }
    if ((a & 0xFFF000) == 0xBFE000 && (a & 1)) {           /* CIA-A, registri dispari */
        int reg = (a >> 8) & 15;
        uint8_t v = amiga_cia_leggi(0, reg, adesso(), (uint32_t)s_quadri);
        /* PRA: OVL e LED come scritti; il drive (attivi bassi): /CHNG 1 = disco dentro,
         * /WPRO 0 = protetto, /TK0 0 = testina sulla traccia 0, /RDY 0 = pronto (il disco vero
         * lo fa l'aggancio del trackloader, game/zool_spec.c); fuoco dei due joystick */
        if (reg == 0) return (uint8_t)((v & 0x03) | 0x04 | (s_fuoco1 ? 0 : 0x40) | (s_fuoco2 ? 0 : 0x80));
        return v;
    }
    if ((a & 0xFFF000) == 0xBFD000 && !(a & 1)) {          /* CIA-B, registri pari */
        uint32_t riga = (uint32_t)(adesso() / AMIGA_CICLI_RIGA);
        return amiga_cia_leggi(1, (a >> 8) & 15, adesso(), riga);
    }
    return 0xFF;
}
uint16_t amiga_hw_read16(uint32_t a) {
    if (a >= 0xDFF000 && a < 0xDFF200) { log_lettura(a, 1); return leggi_custom(a); }
    return (uint16_t)(amiga_hw_read8(a) << 8 | amiga_hw_read8(a + 1));
}

void amiga_hw_write8(uint32_t a, uint8_t v) {
    if (a >= 0xDFF000 && a < 0xDFF200) { scrivi_custom(a & ~1u, (uint16_t)(v << 8 | v)); return; }
    if ((a & 0xFFF000) == 0xBFE000 && (a & 1)) amiga_cia_scrivi(0, (a >> 8) & 15, v, adesso());
    else if ((a & 0xFFF000) == 0xBFD000 && !(a & 1)) amiga_cia_scrivi(1, (a >> 8) & 15, v, adesso());
}
void amiga_hw_write16(uint32_t a, uint16_t v) {
    if (a >= 0xDFF000 && a < 0xDFF200) { scrivi_custom(a, v); return; }
    amiga_hw_write8(a, (uint8_t)(v >> 8));
    amiga_hw_write8(a + 1, (uint8_t)v);
}

int amiga_hw_livello_interrupt(void) {
    if (!(s_intena & 0x4000)) return 0;
    uint16_t att = s_intena & s_intreq & 0x3FFF;
    if (att & 0x2000) return 6;
    if (att & 0x1800) return 5;
    if (att & 0x0780) return 4;
    if (att & 0x0070) return 3;
    if (att & 0x0008) return 2;
    if (att & 0x0007) return 1;
    return 0;
}

static uint32_t rgb(uint16_t c) {
    uint32_t r = (c >> 8) & 15, g = (c >> 4) & 15, b = c & 15;
    return 0xFF000000u | (r * 17) << 16 | (g * 17) << 8 | (b * 17);
}

/* ------------------------------------------------------------ tavolozza
 * AGA (Lisa): 256 colori a 24 bit.  Il registro COLORnn scrive il colore banco*32 + nn
 * (banco = BPLCON3 bit 15-13); con LOCT (bit 9) a 0 scrive i 4 bit alti di R, G e B e li
 * copia nei bassi, con LOCT a 1 solo i bassi.  ECS: 32 colori a 12 bit. */
static uint32_t s_tavolozza[256];
/* per-line colour overrides (24-bit sky, game/zool_cielo.c): called at the start of the picture with the copper list
 * it runs, then before drawing each line; it fills up to max (colour index, ARGB) pairs used for that line only */
void (*g_amiga_colori_inizio)(uint32_t cop1lc);
int (*g_amiga_colori_riga)(int riga, int *indice, uint32_t *valore, int max);
int g_amiga_aga = 1;                 /* Zool AGA: Alice e Lisa; AMIGA_ECS=1 per l'A500 */

static void scrivi_colore(int n, uint16_t v) {
    uint16_t con3 = s_custom[0x106 / 2];
    int i = g_amiga_aga ? ((con3 >> 13) & 7) * 32 + n : n;
    uint32_t r = (v >> 8) & 15, g = (v >> 4) & 15, b = v & 15, c = s_tavolozza[i];
    if (g_amiga_aga && (con3 & 0x0200))
        c = (c & 0xFFF0F0F0u) | r << 16 | g << 8 | b;
    else
        c = 0xFF000000u | (r * 17) << 16 | (g * 17) << 8 | (b * 17);
    s_tavolozza[i] = c;
}

static uint32_t mezza_luce(uint32_t c) { return 0xFF000000u | ((c >> 1) & 0x7F7F7F); }

/* ------------------------------------------------------------ sprite
 * 8 canali da 16 pixel lowres.  Ogni canale legge da SPRxPT due parole di controllo (POS,
 * CTL), poi DATA/DATB per ogni riga fino a VSTOP, poi le parole di controllo successive
 * (riuso del canale piu' in basso) finche' POS e CTL sono 0.  Si leggono riga per riga
 * mentre il copper va avanti, cosi' contano i puntatori e i colori cambiati a meta' schermo.
 * Un canale dispari con il bit ATTACH (CTL bit 7) si unisce al pari: 15 colori.
 * Sprite "manuali" (senza DMA: Zool ECS fa lo sfondo cosi'): il copper o la CPU scrivono SPRxPOS/CTL/DATA/DATB.
 * DATA arma il canale, CTL lo spegne; armato, ripete DATA/DATB a HSTART su ogni riga.  Riusato nella
 * stessa riga (POS di nuovo dopo DATA): ogni coppia POS+DATA e' una copia in un altro punto della riga. */
#define SPRITE_COPIE 12
typedef struct {
    uint32_t pt;
    int ha_ctl, fine;
    int vstart, vstop, hstart, attaccato;
    int attivo;                     /* questa riga: dati letti */
    uint16_t a, b;
    int man, man_dati, man_h, n_copie;              /* manuale: armato, DATA scritto dopo POS, HSTART */
    uint16_t man_a, man_b;
    uint32_t man_col[3];            /* i colori 1-3 quando e' stato scritto DATA (il punto della riga) */
    int man_tardi;                  /* scritto quando il pennello aveva gia' passato HSTART: dalla riga dopo */
    struct { int h, tardi; uint16_t a, b; uint32_t col[3]; } copie[SPRITE_COPIE];
} canale_sprite_t;
static canale_sprite_t s_spr[8];
/* dove e' il pennello in questa riga, in pixel lores (2 per unita' di HP), dall'ultimo WAIT del copper
 * piu' 8 per ogni MOVE dopo:
 * uno sprite manuale armato a sinistra di qui si vede solo dalla riga dopo (Zool ECS: a fine riga il
 * copper prepara le prime cifre del punteggio per la riga seguente) */
static int s_pennello;

static void sprite_inizio_quadro(void) {
    for (int n = 0; n < 8; n++) {
        memset(&s_spr[n], 0, sizeof s_spr[n]);
        s_spr[n].pt = ((uint32_t)s_custom[(0x120 + n * 4) / 2] << 16 | s_custom[(0x122 + n * 4) / 2]) & 0xFFFFFEu;
    }
}

/* I colori 1-3 di uno sprite manuale adesso: il copper li cambia spesso piu' avanti nella stessa riga,
 * dopo che lo sprite e' passato (Zool ECS: le cifre del punteggio, poi i colori del gioco a fine riga).
 * Si prendono quando si scrive DATA e, per lo sprite che resta armato, all'inizio di ogni riga. */
static void sprite_colori_attuali(canale_sprite_t *s, int n) {
    uint16_t con4 = g_amiga_aga ? s_custom[0x10C / 2] : 0x0011;
    int base = (n & 1) ? (con4 & 15) * 16 : ((con4 >> 4) & 15) * 16;
    for (int c = 0; c < 3; c++) s->man_col[c] = s_tavolozza[(base + (n / 2) * 4 + c + 1) & 255];
}

/* il copper o la CPU hanno scritto SPRxPOS/CTL/DATA/DATB (sprite manuali) */
static void sprite_registro(uint32_t off, uint16_t v) {
    canale_sprite_t *s = &s_spr[(off - 0x140) / 8];
    switch (off & 7) {
    case 4:
        /* DATA quando il pennello ha gia' passato lo sprite armato: quello che c'era si e' visto */
        if (s->man && !s->man_tardi && s_pennello > s->man_h + 16 && s->n_copie < SPRITE_COPIE) {
            s->copie[s->n_copie].h = s->man_h;
            s->copie[s->n_copie].a = s->man_a;
            s->copie[s->n_copie].b = s->man_b;
            s->copie[s->n_copie].tardi = 0;
            memcpy(s->copie[s->n_copie].col, s->man_col, sizeof s->man_col);
            s->n_copie++;
        }
        s->man_a = v; s->man = 1; s->man_dati = 1;
        s->man_tardi = s_pennello > s->man_h;
        sprite_colori_attuali(s, (int)(off - 0x140) / 8);
        break;
    case 0:                                          /* POS: la copia di prima resta in questa riga */
        if (s->man && s->man_dati && s->n_copie < SPRITE_COPIE) {
            s->copie[s->n_copie].h = s->man_h;
            s->copie[s->n_copie].a = s->man_a;
            s->copie[s->n_copie].b = s->man_b;
            s->copie[s->n_copie].tardi = s->man_tardi;
            memcpy(s->copie[s->n_copie].col, s->man_col, sizeof s->man_col);
            s->n_copie++;
        }
        s->man_dati = 0;
        s->man_h = ((v & 0xFF) << 1) | (s->man_h & 1);
        s->man_tardi = s_pennello > s->man_h;
        break;
    case 2: s->man_h = (s->man_h & ~1) | (v & 1); s->man = 0; s->man_dati = 0; break;   /* CTL: spento */
    case 6: s->man_b = v; break;
    }
}

/* una nuova riga: le copie della riga prima sono gia' disegnate */
static void sprite_nuova_riga(void) {
    for (int n = 0; n < 8; n++) {
        /* armato troppo tardi nella riga prima: in questa si vede, ed e' una copia se il copper lo sposta */
        s_spr[n].n_copie = 0;
        s_spr[n].man_dati = s_spr[n].man && s_spr[n].man_tardi;
        s_spr[n].man_tardi = 0;
        if (s_spr[n].man) sprite_colori_attuali(&s_spr[n], n);
    }
}

/* il copper o la CPU hanno scritto SPRxPTH/L: il canale riparte da li' */
static void sprite_puntatore(uint32_t reg) {
    int n = (int)(reg - 0x120) / 4;
    s_spr[n].pt = ((uint32_t)s_custom[(0x120 + n * 4) / 2] << 16 | s_custom[(0x122 + n * 4) / 2]) & 0xFFFFFEu;
    s_spr[n].ha_ctl = 0;
    s_spr[n].fine = 0;
}

static void sprite_riga(int riga) {
    int dma = (s_dmacon & 0x0220) == 0x0220;
    for (int n = 0; n < 8; n++) {
        canale_sprite_t *s = &s_spr[n];
        s->attivo = 0;
        if (!dma || s->fine || !s->pt) continue;
        if (!s->ha_ctl) {
            uint16_t pos = leggi_mem16(s->pt), ctl = leggi_mem16(s->pt + 2);
            s->pt += 4;
            if (pos == 0 && ctl == 0) { s->fine = 1; continue; }
            s->vstart = (pos >> 8) | ((ctl & 4) << 6);
            s->vstop = (ctl >> 8) | ((ctl & 2) << 7);
            s->hstart = ((pos & 0xFF) << 1) | (ctl & 1);
            s->attaccato = (ctl & 0x80) != 0;
            s->ha_ctl = 1;
        }
        if (riga >= s->vstart && riga < s->vstop) {
            s->a = leggi_mem16(s->pt);
            s->b = leggi_mem16(s->pt + 2);
            s->pt += 4;
            s->attivo = 1;
            if (riga + 1 >= s->vstop) s->ha_ctl = 0;      /* dopo l'ultima riga: il controllo seguente */
        } else if (riga >= s->vstop && s->vstop > s->vstart) {
            s->ha_ctl = 0;
        }
    }
}

/* strato di ogni pixel della riga: 0 sfondo, 1 PF1, 2 PF2 davanti */
static uint8_t s_strato_mem[AMIGA_LARGHEZZA];
static uint8_t *s_strato = s_strato_mem;   /* spostato di g_amiga_largo: indice = x del gioco */

/* ------------------------------------------------------------ schermo largo (16:9)
 * g_amiga_largo = pixel in piu' per lato (0 = spento).  Tutte le righe si spostano a destra di
 * g_amiga_largo nel framebuffer (le schermate normali restano al centro); sulle righe per cui
 * g_amiga_riga_larga() dice 1 i bitplane si leggono da g_amiga_largo/16 parole prima del
 * puntatore e per altrettante parole in piu' dopo, e la finestra si allarga dai due lati.
 * Il gioco deve aver preparato i dati (riga piu' lunga, modulo giusto).  PF2 con
 * g_amiga_pf2_riga > 0: i piani pari si leggono a giro dentro la loro riga (sfondo che si ripete
 * ogni g_amiga_pf2_periodo byte; le righe sono allineate a g_amiga_pf2_riga da g_amiga_pf2_base). */
int g_amiga_largo;
int (*g_amiga_riga_larga)(int riga);
int g_amiga_pf2_riga, g_amiga_pf2_periodo;
uint32_t g_amiga_pf2_base;           /* where the first of those lines starts (CD32: not a multiple of the line) */
static uint8_t s_masc_sprite[AMIGA_ALTEZZA_VIDEO * AMIGA_LARGHEZZA];   /* zoom: the pixels drawn by sprites (2: written by the copper, not by DMA) */
const uint8_t *amiga_hw_maschera_sprite(void) { return s_masc_sprite; }
static int s_solo_pf;                /* AMIGA_SOLO_PF=1 o 2: si vede un playfield solo */

static void sprite_disegna(uint32_t *out, int h0, int dbl) {
    uint16_t con2 = s_custom[0x104 / 2], con4 = g_amiga_aga ? s_custom[0x10C / 2] : 0x0011;
    int pf1p = con2 & 7, pf2p = (con2 >> 3) & 7;
    int base_pari = ((con4 >> 4) & 15) * 16, base_dispari = (con4 & 15) * 16;
    for (int coppia = 3; coppia >= 0; coppia--) {
        canale_sprite_t *p = &s_spr[coppia * 2], *d = &s_spr[coppia * 2 + 1];
        int unito = d->attaccato && d->attivo && p->attivo;
        for (int lato = 1; lato >= 0; lato--) {
            canale_sprite_t *s = lato ? d : p;
            if (!s->attivo || (unito && lato == 0)) continue;
            for (int i = 0; i < 16; i++) {
                int x = s->hstart + i - h0;
                if (x < -g_amiga_largo || x >= AMIGA_LARGHEZZA - g_amiga_largo) continue;
                int c, indice;
                if (unito) {
                    c = ((p->a >> (15 - i)) & 1) | ((p->b >> (15 - i)) & 1) << 1;
                    int xd = x + h0 - d->hstart;
                    if (xd >= 0 && xd < 16)
                        c |= ((d->a >> (15 - xd)) & 1) << 2 | ((d->b >> (15 - xd)) & 1) << 3;
                    if (!c) continue;
                    indice = base_dispari + c;
                } else {
                    c = ((s->a >> (15 - i)) & 1) | ((s->b >> (15 - i)) & 1) << 1;
                    if (!c) continue;
                    indice = (lato ? base_dispari : base_pari) + coppia * 4 + c;
                }
                int strato = s_strato[x];
                if (strato == 1 && coppia >= (dbl ? pf1p : pf2p)) continue;
                if (strato == 2 && coppia >= pf2p) continue;
                out[x] = s_tavolozza[indice & 255];
                s_masc_sprite[out + x - s_quadro] = 1;
            }
        }
    }
    /* gli sprite manuali (non attaccati): le copie della riga e lo stato attuale */
    for (int n = 7; n >= 0; n--) {
        canale_sprite_t *s = &s_spr[n];
        if (s->attivo || (!s->man && !s->n_copie)) continue;
        int coppia = n / 2;
        for (int k = 0; k <= s->n_copie; k++) {
            int h; uint16_t a, b;
            const uint32_t *col;
            if (k < s->n_copie) {
                if (s->copie[k].tardi) continue;
                h = s->copie[k].h; a = s->copie[k].a; b = s->copie[k].b; col = s->copie[k].col;
            } else if (s->man && !s->man_tardi) { h = s->man_h; a = s->man_a; b = s->man_b; col = s->man_col; }
            else break;
            for (int i = 0; i < 16; i++) {
                int x = h + i - h0;
                if (x < -g_amiga_largo || x >= AMIGA_LARGHEZZA - g_amiga_largo) continue;
                int c = ((a >> (15 - i)) & 1) | ((b >> (15 - i)) & 1) << 1;
                if (!c) continue;
                int strato = s_strato[x];
                if (strato == 1 && coppia >= (dbl ? pf1p : pf2p)) continue;
                if (strato == 2 && coppia >= pf2p) continue;
                out[x] = col[c - 1];
                s_masc_sprite[out + x - s_quadro] = 2;
            }
        }
    }
}

/* ------------------------------------------------------------ bitplane e copper */

/* AMIGA_LOG_COPPER=quadro: ogni MOVE del copper di quel quadro con la sua riga */
static int s_log_copper;

static amiga_riga_t s_righe[AMIGA_ALTEZZA_VIDEO];
static int s_vista_w, s_vista_h;                 /* zoom: the composed picture (0 = the game's) */
const amiga_riga_t *amiga_hw_riga(int y) { return y >= 0 && y < AMIGA_ALTEZZA_VIDEO && s_righe[y].valida ? &s_righe[y] : NULL; }
uint32_t *amiga_hw_quadro_scrivibile(void) { return s_quadro; }
void amiga_hw_vista(int colonne, int righe) { s_vista_w = colonne; s_vista_h = righe; }

static void disegna(void) {
    s_vista_w = s_vista_h = 0;
    for (int y = 0; y < AMIGA_ALTEZZA_VIDEO; y++) s_righe[y].valida = 0;
    { static long q = -2; if (q == -2) q = getenv("AMIGA_LOG_COPPER") ? atol(getenv("AMIGA_LOG_COPPER")) : -1; s_log_copper = (long)s_quadri == q; }
    uint32_t pc = (uint32_t)s_custom[0x80 / 2] << 16 | s_custom[0x82 / 2];
    /* le righe fuori dalla finestra video restano nere (bordo) */
    for (int i = 0; i < AMIGA_LARGHEZZA * AMIGA_ALTEZZA; i++) s_quadro[i] = 0xFF000000u;
    if (g_amiga_zoom > 100) memset(s_masc_sprite, 0, sizeof s_masc_sprite);
    if (g_amiga_colori_inizio) g_amiga_colori_inizio(pc);
    int attesa = -1, fermo = 0;
    uint32_t pt[8] = {0};
    sprite_inizio_quadro();
    /* L'origine dei pixel e' la finestra della prima riga mostrata: DIWSTRT cambiato a meta' schermo fa
     * solo da maschera (come sull'hardware: la posizione la decidono fetch e scroll) */
    int v0_rif = -1, h0_rif = 0;
    for (int riga = 0; riga < (int)AMIGA_RIGHE_QUADRO; riga++) {
        sprite_nuova_riga();
        s_pennello = 0;
        while (!fermo) {
            if (attesa >= 0) { if (riga < attesa) break; attesa = -1; }
            uint16_t i1 = leggi_mem16(pc), i2 = leggi_mem16(pc + 2);
            pc += 4;
            if (!(i1 & 1)) {                                   /* MOVE */
                uint32_t reg = i1 & 0x1FE;
                /* registri protetti: senza CDANG (COPCON bit 1) sotto $80, con CDANG sotto $40 (OCS/ECS; l'AGA
                 * con CDANG li scrive tutti).  Una MOVE li' ferma il copper fino al quadro dopo (Zool ECS SPS 2426:
                 * la lista del loader azzerata dal gioco, poi i buffer del disco) */
                if (reg < 0x80 && (!(s_custom[0x2E / 2] & 2) || (reg < 0x40 && !g_amiga_aga))) { fermo = 1; break; }
                if (s_log_copper) fprintf(stderr, "[cop] q%lu riga %d $%06X %03X=%04X\n", s_quadri, riga, pc - 4, reg, i2);
                scrivi_custom(reg, i2);
                s_pennello += 8;                                   /* una MOVE: 4 colour clock */
                if (reg >= 0xE0 && reg < 0x100) {
                    int p = (int)(reg - 0xE0) / 4;
                    pt[p] = (uint32_t)s_custom[(0xE0 + p * 4) / 2] << 16 | s_custom[(0xE2 + p * 4) / 2];
                }
            } else if (!(i2 & 1)) {                            /* WAIT */
                if (i1 == 0xFFFF && i2 == 0xFFFE) { fermo = 1; break; }
                int v = i1 >> 8;
                if (riga > 255 && v < 0x80) v += 256;
                /* il copper qui va a righe intere: un WAIT a una posizione orizzontale oltre la
                 * fine della riga (da $D4: la riga finisce a $E2, e il bit 0 di HP non conta) cambia
                 * i registri dopo i pixel di quella riga: conta dalla riga dopo (Zool: `WAIT $3AD7`,
                 * `WAIT $FFD7` prima delle righe oltre la 255) */
                if ((i1 & 0xFE) >= 0xD4) v++;
                attesa = v;
                if (riga < attesa) break;
                attesa = -1;
                if (v == riga) s_pennello = (i1 & 0xFE) * 2;           /* il WAIT di questa riga e' passato */
            }
        }
        sprite_riga(riga);
        uint16_t diw = s_custom[0x8E / 2], diwstop = s_custom[0x90 / 2];
        int v0 = diw >> 8, v1 = (diwstop >> 8) | ((diwstop & 0x8000) ? 0 : 0x100);
        int h0 = diw & 0xFF, h1 = (diwstop & 0xFF) | 0x100;
        /* in NTSC il quadro finisce alla riga 262: una finestra da PAL (il CD32 americano: DIWSTOP $2C, riga 300)
         * mostra solo le righe fino a li', il resto sarebbe nero in fondo e rimpicciolirebbe l'immagine */
        int v1_vis = g_amiga_ntsc && v1 > (int)AMIGA_RIGHE_QUADRO ? (int)AMIGA_RIGHE_QUADRO : v1;
        if (v1_vis - v0 >= 64) s_altezza_visibile = v1_vis - v0 < AMIGA_ALTEZZA_VIDEO ? v1_vis - v0 : AMIGA_ALTEZZA_VIDEO;
        if (h1 - h0 >= 64) s_larghezza_visibile = h1 - h0 < AMIGA_LARGHEZZA - 2 * g_amiga_largo ? h1 - h0 : AMIGA_LARGHEZZA - 2 * g_amiga_largo;
        if (riga < v0 || riga >= v1) continue;
        if (v0_rif < 0) { v0_rif = v0; h0_rif = h0; }
        /* la finestra di questa riga: un inizio prima del sincronismo ($18) non apre mai la finestra
         * (Zool: la scritta del titolo lampeggia con DIWSTRT $3001 / $3081) */
        int apre = h0 < 0x18 ? 0x7FFF : h0 - h0_rif;
        h0 = h0_rif;
        int y = riga - v0_rif;
        uint16_t con0 = s_custom[0x100 / 2], con1 = s_custom[0x102 / 2], con2 = s_custom[0x104 / 2];
        uint16_t con3 = s_custom[0x106 / 2];
        int piani = (con0 >> 12) & 7;
        int hires = (con0 & 0x8000) != 0, ham = (con0 & 0x0800) != 0;
        int dbl = (con0 & 0x0400) != 0, pf2pri = (con2 & 0x40) != 0;
        int piani_dma = piani;
        uint16_t dat_fisso[2] = { s_custom[0x118 / 2], s_custom[0x11A / 2] };
        if (g_amiga_aga) {
            if (con0 & 0x0010) piani = piani_dma = 8;          /* BPU3: 8 piani */
        } else if (piani == 7) {
            /* BPU = 7 su OCS/ECS: Agnus legge 4 piani, Denise ne mostra 6 e i piani 5 e 6
             * sono il valore fisso di BPL5DAT/BPL6DAT */
            piani = 6; piani_dma = 4;
        }
        if ((s_dmacon & 0x0300) != 0x0300) piani = piani_dma = 0;
        int ehb = piani == 6 && !ham && !dbl && !(g_amiga_aga && (con2 & 0x0200));   /* KILLEHB */
        static const int offset_pf2[8] = { 0, 2, 4, 8, 16, 32, 64, 128 };
        int pf2_base = g_amiga_aga ? offset_pf2[(con3 >> 10) & 7] : 8;
        int16_t mod1 = (int16_t)s_custom[0x108 / 2], mod2 = (int16_t)s_custom[0x10A / 2];
        /* quanti byte legge il fetch per riga, e da quale colonna */
        int ds = s_custom[0x92 / 2] & 0xFC, de = s_custom[0x94 / 2] & 0xFC;
        if (de <= ds) { ds = 0x38; de = 0xD0; }
        int parole = hires ? (de - ds) / 4 + 2 : (de - ds) / 8 + 1;
        int bit_riga = parole * 16;
        int primo = ds * 2 + 17 - h0;      /* colonna del framebuffer del primo pixel letto */
        if (y >= 0 && y < AMIGA_ALTEZZA_VIDEO) {
            s_riga_piano0[y] = pt[0];
            int n_sost = 0, sost_i[32];
            uint32_t sost_v[32], sost_prima[32];
            if (g_amiga_colori_riga) {
                n_sost = g_amiga_colori_riga(riga, sost_i, sost_v, 32);
                for (int k = 0; k < n_sost; k++) { sost_prima[k] = s_tavolozza[sost_i[k] & 255]; s_tavolozza[sost_i[k] & 255] = sost_v[k]; }
            }
            if (g_amiga_zoom > 100) {
                amiga_riga_t *r = &s_righe[y];
                memcpy(r->pt, pt, sizeof r->pt);
                memcpy(r->tavolozza, s_tavolozza, sizeof r->tavolozza);
                r->con1 = con1; r->primo = primo; r->pf2_base = pf2_base; r->valida = 1;
            }
            uint32_t *out = &s_quadro[y * AMIGA_LARGHEZZA];
            int largo = h1 - h0 < AMIGA_LARGHEZZA - 2 * g_amiga_largo ? h1 - h0 : AMIGA_LARGHEZZA - 2 * g_amiga_largo;
            /* schermo largo: le colonne in piu' di questa riga e i byte letti prima del puntatore */
            int lr = g_amiga_largo && g_amiga_riga_larga && g_amiga_riga_larga(riga) ? g_amiga_largo : 0;
            int extra_byte = lr / 8, extra_bit = extra_byte * 8;
            int bit_riga_l = bit_riga + 2 * extra_bit;
            out += g_amiga_largo;
            uint16_t tenuto = s_custom[0x180 / 2];
            uint32_t *marchi = &s_marchi_quadro[y * AMIGA_LARGHEZZA];
            memset(s_strato_mem, 0, sizeof s_strato_mem);
            s_strato = s_strato_mem + g_amiga_largo;
            marchi += g_amiga_largo;
            for (int x = -lr; x < largo + lr; x++) {
                int col = 0;
                uint32_t marchio = 0;
                for (int p = 0; p < piani; p++) {
                    int scroll = (p & 1) ? (con1 >> 4) & 15 : con1 & 15;
                    int i = (hires ? (x - primo) * 2 - scroll : x - primo - scroll) + extra_bit;
                    if (i < 0 || i >= bit_riga_l) continue;
                    if (p >= piani_dma) {                    /* piano senza DMA: BPLxDAT */
                        col |= ((dat_fisso[p - 4] >> (15 - (i & 15))) & 1) << p;
                        continue;
                    }
                    uint32_t a = (pt[p] & ~1u) - (uint32_t)extra_byte + (uint32_t)(i >> 3);   /* i puntatori sono a parole */
                    if (lr && dbl && (p & 1) && g_amiga_pf2_riga > 0) {   /* PF2 a giro nella sua riga */
                        uint32_t fase = g_amiga_pf2_base % (uint32_t)g_amiga_pf2_riga;
                        uint32_t base = (((pt[p] & ~1u) - fase) / (uint32_t)g_amiga_pf2_riga) * (uint32_t)g_amiga_pf2_riga + fase;
                        int o = (int)((pt[p] & ~1u) - base) - extra_byte + (i >> 3);
                        while (o < 0) o += g_amiga_pf2_periodo;
                        while (o >= g_amiga_pf2_riga) o -= g_amiga_pf2_periodo;
                        a = base + (uint32_t)o;
                    }
                    uint8_t b = a < g_amiga_mem_size ? g_amiga_mem[a] : 0;
                    col |= ((b >> (7 - (i & 7))) & 1) << p;
                    if (g_amiga_marchi && a < g_amiga_mem_size && g_amiga_marchi[a] > marchio) marchio = g_amiga_marchi[a];
                }
                marchi[x] = marchio;
                if (dbl) {
                    /* dual playfield: PF1 = piani dispari 1, 3, 5, 7, PF2 = pari 2, 4, 6, 8 (colori da
                     * pf2_base: 8 su ECS, PF2OF su AGA); 0 e' trasparente, PF2PRI mette PF2 davanti */
                    int c1 = (col & 1) | (col >> 1 & 2) | (col >> 2 & 4) | (col >> 3 & 8);
                    int c2 = (col >> 1 & 1) | (col >> 2 & 2) | (col >> 3 & 4) | (col >> 4 & 8);
                    if (s_solo_pf == 1) c2 = 0; else if (s_solo_pf == 2) c1 = 0;   /* AMIGA_SOLO_PF: diagnostica */
                    int c;
                    if (pf2pri) { if (c2) { c = pf2_base + c2; s_strato[x] = 2; } else { c = c1; s_strato[x] = c1 ? 1 : 0; } }
                    else { if (c1) { c = c1; s_strato[x] = 1; } else if (c2) { c = pf2_base + c2; s_strato[x] = 2; } else c = 0; }
                    out[x] = s_tavolozza[c & 255];
                } else if (ham) {
                    switch (col >> 4) {
                    case 0: tenuto = s_custom[0x180 / 2 + (col & 15)]; break;
                    case 1: tenuto = (uint16_t)((tenuto & 0xFF0) | (col & 15)); break;
                    case 2: tenuto = (uint16_t)((tenuto & 0x0FF) | (col & 15) << 8); break;
                    default: tenuto = (uint16_t)((tenuto & 0xF0F) | (col & 15) << 4); break;
                    }
                    out[x] = rgb(tenuto);
                    s_strato[x] = col ? 1 : 0;
                } else if (ehb && col >= 32) {     /* Extra Half-Brite */
                    out[x] = mezza_luce(s_tavolozza[col - 32]);
                    s_strato[x] = 1;
                } else {
                    out[x] = s_tavolozza[col & 255];
                    s_strato[x] = col ? 1 : 0;
                }
            }
            sprite_disegna(out, h0, dbl);
            if (apre > 0)                                  /* finestra aperta piu' a destra o chiusa */
                for (int x = -lr; x < largo + lr && x < apre; x++) out[x] = s_tavolozza[0];
            for (int k = n_sost - 1; k >= 0; k--) s_tavolozza[sost_i[k] & 255] = sost_prima[k];
        }
        {   /* sulle righe larghe il fetch e' di 2*extra parole in piu' (il gioco ha il modulo giusto) */
            int extra_parole = g_amiga_largo && g_amiga_riga_larga && riga >= v0 && riga < v1 && g_amiga_riga_larga(riga) ? g_amiga_largo / 16 * 2 : 0;
            for (int p = 0; p < piani_dma; p++) pt[p] += (uint32_t)((parole + extra_parole) * 2 + ((p & 1) ? mod2 : mod1));
        }
    }
}

uint64_t g_amiga_cambi_schermo;

int g_amiga_ritmo_pal;

uint32_t amiga_hw_tavolozza(int i) { return s_tavolozza[i & 255]; }
uint16_t amiga_hw_colore(int i) { return s_custom[0x180 / 2 + (i & 31)]; }

void amiga_hw_init(void) {
    if (getenv("AMIGA_ECS")) g_amiga_aga = 0;
    if (getenv("AMIGA_SOLO_PF")) s_solo_pf = atoi(getenv("AMIGA_SOLO_PF"));
    s_custom[0x10C / 2] = 0x0011;                  /* BPLCON4 dopo il reset: sprite dal colore 16 */
    for (int i = 0; i < 256; i++) s_tavolozza[i] = 0xFF000000u;
    amiga_paula_init(&s_intreq);
    amiga_cia_init(&s_intreq, amiga_interrupt_presto);
}

/* i timer dei CIA fino a adesso; i cicli (della CPU, come g_cycle_accumulator) al prossimo */
uint64_t amiga_hw_eventi(void) {
    uint64_t ora = adesso();
    amiga_cia_avanza(ora);
    uint64_t p = amiga_cia_prossimo(ora);
    return p == UINT64_MAX ? p : p * g_amiga_cpu_x;
}

int amiga_hw_audio(int16_t **campioni) { return amiga_paula_prendi(campioni); }

void amiga_hw_fine_quadro(void) {
    amiga_paula_avanza((uint64_t)(s_quadri + 1) * AMIGA_CICLI_QUADRO);   /* audio del quadro finito */
    s_quadri++;
    if ((long)s_quadri == s_conta_quadro + 1)
        for (int r = 0; r < 0x100; r++)
            if (s_conta_reg[r]) fprintf(stderr, "[registri] q%ld $%03X: %u scritture\n", s_conta_quadro, r * 2, s_conta_reg[r]);
    disegna();

    {   /* i quadri veri del gioco: quante volte cambia lo schermo mostrato */
        static uint32_t prima;
        uint32_t ora = (uint32_t)s_custom[0xE0 / 2] << 16 | s_custom[0xE2 / 2];
        if (ora != prima) { prima = ora; g_amiga_cambi_schermo++; }
    }
    if (s_n_tasti && amiga_cia_seriale_abilitata()) {      /* un codice tastiera per quadro */
        uint8_t k = s_tasti[0];
        memmove(s_tasti, s_tasti + 1, (size_t)--s_n_tasti);
        amiga_cia_seriale((uint8_t)~((k << 1) | (k >> 7)));
    }
    /* intro e menu sono scritti per i 50 Hz e contano i VBlank (musica, cursore, animazioni):
     * li' a 60 Hz se ne consegnano 5 su 6 */
    static unsigned turno_pal;
    if (!g_amiga_ritmo_pal || ++turno_pal % 6) s_intreq |= 0x0020;   /* vertical blank */
}

const uint32_t *amiga_hw_framebuffer(void) { return s_quadro; }
uint16_t amiga_hw_registro(uint32_t off) { return s_custom[(off & 0x1FEu) / 2]; }
uint32_t amiga_hw_piano0(int y) { return y >= 0 && y < AMIGA_ALTEZZA ? s_riga_piano0[y] : 0; }

/* la riga mostrata che comincia all'indirizzo a del primo bitplane, -1 se nessuna */
int amiga_hw_riga_di(uint32_t a) {
    for (int y = 0; y < s_altezza_visibile && y < AMIGA_ALTEZZA; y++) if ((s_riga_piano0[y] & 0xFFFFFEu) == (a & 0xFFFFFEu)) return y;
    return -1;
}

const uint32_t *amiga_hw_marchi_quadro(void) { return g_amiga_marchi ? s_marchi_quadro : NULL; }
int amiga_hw_altezza_visibile(void) { return s_vista_h ? s_vista_h : s_altezza_visibile; }
int amiga_hw_larghezza_visibile(void) { return s_vista_w ? s_vista_w : s_larghezza_visibile + 2 * g_amiga_largo; }

void amiga_hw_tasto(uint8_t raw, int rilasciato) {
    if (s_n_tasti < (int)sizeof s_tasti) s_tasti[s_n_tasti++] = (uint8_t)(raw | (rilasciato ? 0x80 : 0));
}

void amiga_hw_pot(int x, int y) { s_pot_x = x; s_pot_y = y; }

void amiga_hw_joystick(int su, int giu, int sx, int dx, int fuoco) {
    s_su = su; s_giu = giu; s_sx = sx; s_dx = dx; s_fuoco2 = fuoco;
}

void amiga_hw_mouse(int dx, int dy, int sinistro, int destro) {
    s_mx += dx; s_my += dy; s_fuoco1 = sinistro; s_destro = destro;
}

/* per la finestra di debug */
void amiga_hw_stato(uint16_t *dmacon, uint16_t *intena, uint16_t *intreq, uint8_t *icr) {
    *dmacon = s_dmacon; *intena = s_intena; *intreq = s_intreq;
    uint8_t m, cra, crb; uint16_t ta, tb;
    amiga_cia_stato(0, &m, icr, &cra, &crb, &ta, &tb);
}

/* ------------------------------------------------------------ savestate */
#include "amiga_stato.h"
void amiga_hw_stato_dati(amiga_stato_t *s) {
    AMIGA_STATO_VAR(s, s_custom);
    AMIGA_STATO_VAR(s, s_dmacon); AMIGA_STATO_VAR(s, s_intena); AMIGA_STATO_VAR(s, s_intreq);
    AMIGA_STATO_VAR(s, s_quadri);
    AMIGA_STATO_VAR(s, s_blit_zero);
    AMIGA_STATO_VAR(s, s_altezza_visibile); AMIGA_STATO_VAR(s, s_larghezza_visibile);
    AMIGA_STATO_VAR(s, s_tavolozza);
    AMIGA_STATO_VAR(s, s_spr);
    AMIGA_STATO_VAR(s, g_amiga_largo);
    AMIGA_STATO_VAR(s, g_amiga_pf2_riga); AMIGA_STATO_VAR(s, g_amiga_pf2_periodo);
    if (s->carica) s_n_tasti = 0;
}

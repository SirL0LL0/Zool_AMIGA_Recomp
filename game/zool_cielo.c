/* zool_cielo.c - 24-bit sky (as in Zool 2, game/z2_sky.c there): the colours the game's copper changes in bands (a 12-bit
 * step every 16 lines) drawn as a 24-bit gradient, one step per line.
 *
 * At the start of each picture (runner g_amiga_colori_inizio) the copper list it runs is read: every colour MOVE
 * with the line of its WAIT (COPJMP1/2 followed, AGA banks and LOCT kept).  Two successive values of one colour
 * make a gradient segment when they are 4..40 lines apart and close (each channel within 3 steps of 12 bits): the
 * lines between get the colour interpolated in 24 bits (runner g_amiga_colori_riga, for that line only).  Big
 * changes (palette splits, flashes) stay as they are.  Only in a level.  The bands cut by the top and the bottom of
 * the screen keep their slope, so the gradient does not pulse while scrolling.  Option in the menu, saved in trucchi.ini
 * (ZOOL_CIELO=0/1 in tests). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genesis_runtime.h"
#include "amiga_hw.h"
#include "zool_cielo.h"

extern void (*g_amiga_colori_inizio)(uint32_t cop1lc);
extern int (*g_amiga_colori_riga)(int riga, int *indice, uint32_t *valore, int max);
extern int g_amiga_aga;
int zool_cd32(void);
int zool_cd32_us(void);

int g_zool_cielo = 1;
static uint32_t s_frame;   /* pictures read (seen[] marks the colours already set in this one) */

#define MAX_EV 2048
static struct { int line, idx; uint32_t c; } s_ev[MAX_EV];
static int s_n_ev;
#define MAX_SEG 1024
/* lines first..to-1 change; from = where the colour would start (a band cut by the top of the screen) */
static struct { int from, first, to, idx; uint32_t a, b; } s_seg[MAX_SEG];
static int s_n_seg;

int zool_cielo_vicini(uint32_t a, uint32_t b) {
    for (int sh = 0; sh <= 16; sh += 8) {
        int d = (int)((a >> sh) & 255) - (int)((b >> sh) & 255);
        if (d < -51 || d > 51) return 0;
    }
    return a != b;
}

/* the next value of the same colour, -1 if none */
static int prossimo(int i) {
    for (int j = i + 1; j < s_n_ev; j++) if (s_ev[j].idx == s_ev[i].idx) return j;
    return -1;
}

int zool_in_gioco(void);
/* in a level, or in the CD32's pause (its own copper list, PAL and NTSC discs) */
static int in_livello(uint32_t lista) {
    return zool_in_gioco() || (zool_cd32() && lista == (zool_cd32_us() ? 0x2F608u : 0x2F5E0u));
}

static void picture_start(uint32_t pc) {
    s_n_ev = s_n_seg = 0;
    if (!g_zool_cielo || !in_livello(pc)) return;
    uint32_t cop1 = pc, cop2 = (uint32_t)amiga_hw_registro(0x84) << 16 | amiga_hw_registro(0x86);
    uint16_t con3 = amiga_hw_registro(0x106);
    static uint32_t pal[256], seen[256];
    s_frame++;
    int line = 0;
    for (int i = 0; i < 6000 && s_n_ev < MAX_EV; i++) {
        uint16_t w1 = m68k_read16(pc), w2 = m68k_read16(pc + 2);
        pc += 4;
        if (w1 & 1) {
            if (w1 == 0xFFFF && w2 == 0xFFFE) break;      /* end of the list */
            if (w2 & 1) continue;                         /* SKIP */
            /* the line it waits for, as the runner's copper does it (amiga_hw.c disegna): past line 255 a small
             * vertical position is in the next 256; a horizontal position from $D4 counts from the next line; a WAIT
             * for a line already passed does not move back */
            int v = w1 >> 8;
            if (line > 255 && v < 0x80) v += 256;
            if ((w1 & 0xFE) >= 0xD4) v++;
            if (v > line) line = v;
            if (line > 312) break;
            continue;
        }
        uint16_t reg = w1 & 0x1FE;
        if (reg == 0x080) cop1 = (cop1 & 0xFFFF) | (uint32_t)w2 << 16;
        else if (reg == 0x082) cop1 = (cop1 & 0xFFFF0000u) | w2;
        else if (reg == 0x084) cop2 = (cop2 & 0xFFFF) | (uint32_t)w2 << 16;
        else if (reg == 0x086) cop2 = (cop2 & 0xFFFF0000u) | w2;
        else if (reg == 0x088) pc = cop1;
        else if (reg == 0x08A) pc = cop2;
        else if (reg == 0x106) con3 = w2;
        else if (reg >= 0x180 && reg < 0x1C0) {
            int n = (reg - 0x180) / 2;
            int idx = g_amiga_aga ? ((con3 >> 13) & 7) * 32 + n : n;
            uint32_t r = (w2 >> 8) & 15, g = (w2 >> 4) & 15, b = w2 & 15, c = pal[idx];
            if (g_amiga_aga && (con3 & 0x0200)) c = (c & 0xF0F0F0u) | r << 16 | g << 8 | b;
            else c = (r * 17) << 16 | (g * 17) << 8 | (b * 17);
            /* the same value written again (the list sets the colours again after line 255): no change, and it would
             * cut the gradient in two at a place that moves with the scroll (one half flat) */
            if (seen[idx] == s_frame && pal[idx] == c) continue;
            seen[idx] = s_frame;
            pal[idx] = c;
            s_ev[s_n_ev].line = line; s_ev[s_n_ev].idx = idx; s_ev[s_n_ev].c = c; s_n_ev++;
        }
    }
    int passo = g_amiga_aga ? 16 : 26;                    /* lines of a band (ECS version: 26) */
    /* segments: successive values of one colour, close and a few lines apart */
    for (int i = 0; i < s_n_ev && s_n_seg < MAX_SEG; i++) {
        int j = prossimo(i), da = s_ev[i].line;
        uint32_t b;
        int a;
        if (j < 0) {                                      /* the last band: it goes on as the one before */
            int p = i - 1;
            while (p >= 0 && s_ev[p].idx != s_ev[i].idx) p--;
            if (p < 0 || s_ev[i].line - s_ev[p].line != passo || !zool_cielo_vicini(s_ev[p].c, s_ev[i].c)) continue;
            a = da + passo;
            b = 0xFF000000u;
            for (int sh = 0; sh <= 16; sh += 8) {
                int v = 2 * (int)((s_ev[i].c >> sh) & 255) - (int)((s_ev[p].c >> sh) & 255);
                b |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << sh;
            }
        } else {
            a = s_ev[j].line;
            b = s_ev[j].c;
            int gap = a - da, k = prossimo(j);
            if (gap < 1 || gap > (passo == 16 ? 40 : 60) || !zool_cielo_vicini(s_ev[i].c, b)) continue;
            /* a first band shorter than the others started above the screen (ECS: its colour is set at the
             * top of the list, so it looks longer) */
            if ((gap < passo || (passo == 26 && gap > passo)) && k >= 0 && s_ev[k].line - a == passo &&
                zool_cielo_vicini(b, s_ev[k].c)) da = a - passo;
            else if (gap < 4) continue;
        }
        s_seg[s_n_seg].from = da; s_seg[s_n_seg].first = s_ev[i].line > da ? s_ev[i].line : da; s_seg[s_n_seg].to = a;
        s_seg[s_n_seg].idx = s_ev[i].idx; s_seg[s_n_seg].a = s_ev[i].c; s_seg[s_n_seg].b = b;
        s_n_seg++;
    }
}

uint32_t zool_cielo_fra(uint32_t a, uint32_t b, int t, int n) {
    uint32_t c = 0xFF000000u;
    for (int sh = 0; sh <= 16; sh += 8) {
        int x = (int)((a >> sh) & 255), y = (int)((b >> sh) & 255);
        c |= (uint32_t)(x + (y - x) * t / n) << sh;
    }
    return c;
}

static int line_colours(int riga, int *idx, uint32_t *val, int max) {
    int n = 0;
    for (int i = 0; i < s_n_seg && n < max; i++) {
        if (riga < s_seg[i].first || riga >= s_seg[i].to) continue;
        /* only where the copper did what the list says: inside the segment the colour is still its start */
        if ((amiga_hw_tavolozza(s_seg[i].idx) & 0xFFFFFFu) != (s_seg[i].a & 0xFFFFFFu)) continue;
        idx[n] = s_seg[i].idx;
        val[n] = zool_cielo_fra(s_seg[i].a, s_seg[i].b, riga - s_seg[i].from, s_seg[i].to - s_seg[i].from);
        n++;
    }
    return n;
}

void zool_cielo_avvia(void) {
    if (getenv("ZOOL_CIELO")) g_zool_cielo = atoi(getenv("ZOOL_CIELO")) != 0;
    g_amiga_colori_inizio = picture_start;
    g_amiga_colori_riga = line_colours;
}

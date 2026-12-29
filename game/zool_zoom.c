/* zool_zoom.c — zoom out (all versions).
 *
 * The game keeps drawing its own picture (4:3 or 16:9) exactly as before.  Around it this file draws the
 * rest of a larger view: tiles from the level map, objects from the game's object list, the background from
 * its bitplanes, with the colours of each line.  The view does not leave the map: near its edges the game's
 * picture moves inside the view instead (but it follows the game into the pits below the last row).
 *
 * AGA and CD32 are the same engine at other addresses.  ECS: no background playfield, the sky is colour 9 of the
 * tiles (bands of 26 lines), the level starts on the first line and the score is made of sprites over the picture,
 * moved here to the top and the bottom of the view.
 *
 * Coordinates: "screen" = pixels of the game's 320x256 screen (AGA, CD32: the score bar covers lines 0-15);
 * map = screen + (MX, MY).  From the game's own arithmetic:
 *   tiles    MX = column*16 + 16 - fine x      MY = row*16 + 1 + (($11F - $151C) & 15)
 *   objects  screen x = x - camera x - 17      screen y = y + frame offset - camera y
 * (ECS: the same with every line 16 higher).
 * The game's vertical buffers (288 lines of level, 256 of background) skip their last line where they start
 * again, so below that point its picture is one line further on: the surroundings follow it.  Not in the ECS version.
 * Near the edges of the map the view stops while the game's camera goes on: background and sky are drawn for the
 * camera the view would have there (virtual camera), so they stop with the level instead of sliding behind it.
 * Enemies: the game creates them one cell (32x32) line at a time as the camera scrolls, and drops them when
 * far from its own screen.  With the zoom both follow the edges of the view.
 * Bosses: the camera stops where it is when the boss is created, and Zool cannot leave the game's own 320 pixels: a boss is
 * created where the game would (otherwise the arena is another one), and during the fight the view closes on the
 * game's picture, then opens again. */
#include "zool_zoom.h"
#include "zool_cielo.h"
#include "amiga_hw.h"
#include "genesis_runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FOTO   192
#define MARGINE    64                 /* enemies wake this far outside the view */

extern uint64_t g_os_quadri;
int zool_ecs(void);
int zool_cd32(void);

/* the game's variables, tables and routines in each version (AGA studied; the others found with tools/mappa_build.py) */
typedef struct {
    int barra;                                        /* lines of the score bar above the level */
    struct { uint32_t pos, riga, scroll, fine, y_anello, cam_x, cam_y, cielo, cielo_fase; } ora, mezzo;
    uint32_t mondo, buf_mostrato, buf_nascosto, oggetti, w, mappa, passo;
    uint32_t tile, lampo, lampo4;                     /* tile graphics, white flash tables (lampo4: world 5) */
    uint32_t pagina, fogli, speciale;                 /* object sheets: see leggi_oggetto */
    uint32_t sfondo;                                  /* long: the background is $60000 after it (0 = none) */
    uint32_t senza_cielo, cielo;                      /* AGA, CD32: byte $35 = no gradient; its table */
    uint32_t celle, nascita, scansioni[4];            /* map of the enemies, their creation, the scans at the edges */
    uint32_t vicino, vicino_n;                        /* "near enough" and its window */
    uint32_t finestre[4];                             /* rising platform and another object: their windows */
    uint32_t fermo, tipi;                             /* byte: a boss holds the camera; long: table of the cell types */
} dati_t;
static const dati_t s_aga = {
    16, { 0x1A26, 0x1A2A, 0x1522, 0x151A, 0x151C, 0x1A2E, 0x1A30, 0, 0 },
    { 0x150C, 0x1510, 0x1526, 0x151E, 0x1520, 0x152A, 0x152C, 0, 0 },
    0x14F7, 0x1A42, 0x1A3E, 0x1B8C, 0x218CA, 0x2341C, 0x1C9CC, 0x25920, 0x218C2, 0x218C6, 0x9881, 0x231FC, 0x23164,
    0x1A62, 0x2122C, 0x257FE, 0x1B04, 0xF9E2, { 0xF954, 0xF978, 0xF8DE, 0xF918 }, 0x1AB8A, 0x1AB96,
    { 0x1087A, 0x10888, 0x18056, 0x18064 }, 0x24D77, 0x1ED58,
};
static const dati_t s_cd32 = {
    16, { 0x209B4, 0x209B8, 0x20480, 0x20478, 0x2047A, 0x209BC, 0x209BE, 0, 0 },
    { 0x2046A, 0x2046E, 0x20484, 0x2047C, 0x2047E, 0x20488, 0x2048A, 0, 0 },
    0x20451, 0x209D0, 0x209CC, 0x20B1A, 0x42A5A, 0x4461C, 0x3D224, 0x46B20, 0x42A52, 0x42A56, 0x293FF, 0x443FC, 0x44360,
    0x209F0, 0x423B2, 0x469FE, 0x20A92, 0x30718, { 0x3065A, 0x3067A, 0x305E4, 0x3061E }, 0x3B302, 0x3B30C,
    { 0x3158A, 0x31598, 0x38912, 0x38920 }, 0x45F77, 0x40310,
};
static const dati_t s_cd32us = {
    16, { 0x209B4, 0x209B8, 0x20480, 0x20478, 0x2047A, 0x209BC, 0x209BE, 0, 0 },
    { 0x2046A, 0x2046E, 0x20484, 0x2047C, 0x2047E, 0x20488, 0x2048A, 0, 0 },
    0x20451, 0x209D0, 0x209CC, 0x20B1A, 0x42A96, 0x44658, 0x3D260, 0x46B5C, 0x42A8E, 0x42A92, 0x29419, 0x44438, 0x4439C,
    0x209F0, 0x423EE, 0x46A3A, 0x20A92, 0x30754, { 0x30696, 0x306B6, 0x30620, 0x3065A }, 0x3B33E, 0x3B348,
    { 0x315C6, 0x315D4, 0x3894E, 0x3895C }, 0x45FB3, 0x4034C,
};
/* ECS: camera and map position of the half step are copied past the first megabyte by game/zool_ecs.c ($75A6) */
static const dati_t s_ecs = {
    0, { 0x211C, 0x2120, 0x14A2, 0x149A, 0x149C, 0x2124, 0x2126, 0x1EE7A, 0x1EE78 },
    { 0x1FFF04, 0x1FFF08, 0x14A6, 0x149E, 0x14A0, 0x1FFF00, 0x1FFF02, 0x1EE80, 0x1EE7E },
    0x1481, 0x2136, 0x2132, 0x2280, 0x22090, 0x23B7E, 0x1CBFE, 0x24E0C, 0x22088, 0x2208C, 0x96D4, 0x236A4, 0x23608,
    0, 0, 0, 0x21F8, 0xFFB2, { 0xFF24, 0xFF48, 0xFEAE, 0xFEE8 }, 0x1ADFE, 0x1AE0A,
    { 0x10DD6, 0x10DE4, 0x183BA, 0x183C8 }, 0x241BD, 0x1F576,
};
int zool_cd32_us(void);
static const dati_t *D(void) { return zool_ecs() ? &s_ecs : zool_cd32_us() ? &s_cd32us : zool_cd32() ? &s_cd32 : &s_aga; }
#define BARRA (D()->barra)

int zool_zoom_attivo(void) { return g_amiga_zoom > 100 && zool_schermo_di_gioco() && m68k_read8(D()->mondo) != 6; }

/* ------------------------------------------------------------ objects */

typedef struct {
    uint32_t a;
    int16_t x, y;
    uint32_t dati, maschera;          /* planes (4, one after the other) and mask */
    int piano, largo, passo, alto;    /* bytes per plane, width in bytes, row step, rows */
    int lampo;                        /* white flash: the mask instead of the planes */
} oggetto_t;
static struct { oggetto_t o[MAX_FOTO]; int n; uint32_t buffer; } s_foto[3];   /* the two buffers, in-between frame */

/* what $B55C would draw */
static int leggi_oggetto(uint32_t a, oggetto_t *o) {
    const dati_t *d = D();
    int16_t x = (int16_t)m68k_read16(a);
    if (x < 0x20 || !m68k_read8(a + 0x19) || m68k_read8(a + 5) == 0xFF) return 0;
    uint32_t foglio = m68k_read32(a + 6);
    if (!m68k_read8(d->pagina) && foglio < d->fogli) foglio = m68k_read32(foglio);
    if (foglio + 16 >= g_amiga_mem_size) return 0;
    uint32_t f = (uint32_t)(int32_t)(int16_t)m68k_read16(a + 4);
    int alto_foglio = m68k_read8(foglio + m68k_read32(foglio) + f);
    int parole = m68k_read8(foglio + m68k_read32(foglio + 4) + f) ? 2 : 1;
    int alto = m68k_read8(a + 0x19) == 0xFF ? alto_foglio : m68k_read8(a + 0x19);
    uint32_t inizio = foglio + m68k_read32(foglio + m68k_read32(foglio + 12) + (f & 0xFFFF) * 4u);
    o->a = a;
    o->x = x;
    o->y = (int16_t)(m68k_read16(a + 2) + m68k_read8(foglio + m68k_read32(foglio + 8) + f));
    o->largo = parole * 2;
    o->passo = o->largo;
    o->piano = alto_foglio * o->largo;
    o->alto = alto;
    o->lampo = m68k_read8(a + 0x18) != 0;
    uint8_t tipo = m68k_read8(a + 0x16);
    if (m68k_read8(a + 0x17) == 0x78) {              /* a short pattern repeated (ropes) */
        inizio = foglio;
        o->passo = o->largo - 2;
    } else if (tipo == 0x69 || tipo == 0x4B || m68k_read32(d->speciale) == m68k_read32(a + 6))
        inizio += m68k_read32(a + 0x1E);
    o->dati = inizio;
    o->maschera = inizio + 4u * (uint32_t)o->piano;
    return alto > 0;
}

void zool_zoom_foto_oggetti(int mezzo) {              /* also with the zoom off: it can be switched on at any time */
    uint32_t buffer = m68k_read32(mezzo ? D()->buf_mostrato : D()->buf_nascosto);
    int k = mezzo ? 2 : buffer == zool_buffer(1);
    s_foto[k].n = 0;
    s_foto[k].buffer = buffer;
    uint32_t a = m68k_read32(D()->oggetti);
    for (int i = 0; i < 1000 && a != 0xFFFFFFFFu && a + 0x20 < g_amiga_mem_size && s_foto[k].n < MAX_FOTO; i++) {
        if (leggi_oggetto(a, &s_foto[k].o[s_foto[k].n])) s_foto[k].n++;
        a = m68k_read32(a + 0xE);
    }
}

/* ZOOL_ZOOM_PROVA: objects appearing well inside the view */
static void comparse(int k, int x0, int y0, int x1, int y1) {
    static uint32_t prima[MAX_FOTO]; static int np;
    for (int i = 0; i < s_foto[k].n; i++) {
        const oggetto_t *o = &s_foto[k].o[i];
        int c = 0;
        for (int j = 0; j < np && !c; j++) c = prima[j] == o->a;
        if (!c && np && o->x + o->largo * 8 > x0 && o->x < x1 && o->y + o->alto > y0 && o->y < y1)
            fprintf(stderr, "[zoom] q%llu appears $%05X type %02X at %d,%d (view %d,%d-%d,%d)\n", (unsigned long long)g_os_quadri,
                    o->a, m68k_read8(o->a + 0x16), o->x, o->y, x0, y0, x1, y1);
    }
    for (np = 0; np < s_foto[k].n; np++) prima[np] = s_foto[k].o[np].a;
}

/* ------------------------------------------------------------ camera of the frame on screen */

typedef struct { uint32_t pos, riga, scroll, cielo; int cielo_fase; int fine, y_anello, cam_x, cam_y; int mx, my; int foto; } vista_t;

static void leggi_vista(vista_t *v, int mezzo) {     /* mezzo: the values saved at the first half step (AGA $6E22) */
    const dati_t *d = D();
    #define DI(c) (mezzo ? d->mezzo.c : d->ora.c)
    v->pos      = m68k_read32(DI(pos));
    v->riga     = m68k_read32(DI(riga));
    v->scroll   = m68k_read32(DI(scroll));
    v->fine     = m68k_read8(DI(fine)) & 15;
    v->y_anello = m68k_read16(DI(y_anello));
    v->cam_x    = (int16_t)m68k_read16(DI(cam_x));
    v->cam_y    = (int16_t)m68k_read16(DI(cam_y));
    v->cielo      = DI(cielo) ? m68k_read32(DI(cielo)) : 0;
    v->cielo_fase = DI(cielo) ? (int16_t)m68k_read16(DI(cielo_fase)) : 0;
    #undef DI
    uint32_t w = m68k_read32(d->w);
    v->mx = (int)(w ? v->pos / w : 0) * 16 + 16 - v->fine;
    v->my = (int)v->riga * 16 + 1 + ((0x11F - v->y_anello) & 15) + 16 - d->barra;
}

/* which values, and which buffer, the hardware is showing */
static vista_t s_scambio;                             /* the camera when the buffers were swapped (AGA $6DB6) */
void zool_zoom_scambio(void) { leggi_vista(&s_scambio, 0); }

static int trova_vista(vista_t *v, int mezzo) {
    const amiga_riga_t *r = amiga_hw_riga(BARRA);
    if (!r) return 0;
    uint32_t passo = m68k_read16(D()->passo);           /* bytes per line: 176 or 224 */
    for (int m = 0; m < 3; m++) {                    /* swap, saved half step, current */
        int quale = mezzo ? (m + 1) % 3 : m;
        if (quale == 0) *v = s_scambio; else leggi_vista(v, quale == 1);
        if ((r->con1 & 15) != v->fine) continue;
        int d7 = v->y_anello - 0x11;
        if (d7 < 0) d7 += 0x120;
        /* 0: the ring starts again on the first line (ECS: on the second) */
        uint32_t riga = d7 || !BARRA ? (uint32_t)(0x11F - d7) * passo : 0;
        for (int b = 0; b < 2; b++)
            if ((r->pt[0] & ~1u) == ((zool_buffer(b) + v->scroll + riga) & ~1u)) {
                v->foto = b;
                return 1;
            }
    }
    return 0;
}

/* ------------------------------------------------------------ the picture */

/* frame at which the scan created the object at an address (the pool is smaller than $4000 bytes).  Some come out of the
 * ground in their first steps: they are not drawn around the game's picture until they have settled */
static uint64_t s_nato[0x4000 / 2];
#define POSTO(a) (((a) & 0x3FFF) / 2)
#define ASSESTATO 10

static uint8_t s_pf1[AMIGA_ALTEZZA + 1][AMIGA_LARGHEZZA];
static int s_alto = AMIGA_ALTEZZA_GIOCO;                /* lines of the game's picture (NTSC: 218) */
static uint32_t s_centro[AMIGA_ALTEZZA_GIOCO][AMIGA_LARGHEZZA];

static int limita(int v, int da, int a) { return a < da ? da : v < da ? da : v > a ? a : v; }

/* the view in map pixels, for a camera (MX, MY).  Lines from BARRA on */
#define CHIUSURA 50                                   /* frames to close the view on a boss */
static int s_boss, s_chiusa;                          /* a boss holds the camera; 0 = open ... CHIUSURA = closed */
static int zoom_ora(void) {                           /* the zoom of this frame */
    int t = s_chiusa * 100 / CHIUSURA;
    t = t * t * (300 - 2 * t) / 10000;                /* 0-100, slow at both ends */
    return g_amiga_zoom - (g_amiga_zoom - 100) * t / 100;
}
static int s_dx, s_dy;                                /* how far the edges of the map moved the view */
static void rettangolo(int zoom, int mx, int my, int *vx, int *vy, int *vw, int *vh) {
    int cw = AMIGA_LARGHEZZA_GIOCO + 2 * g_amiga_largo, ch = s_alto - BARRA;
    *vw = (cw * zoom / 100) & ~1;
    *vh = s_alto * zoom / 100 - BARRA;
    /* two thirds of the extra lines above: below the ground the maps have gaps nobody was meant to see */
    int ux = mx - g_amiga_largo - (*vw - cw) / 2, uy = my + BARRA - (*vh - ch) * 2 / 3;
    *vx = limita(ux, 0, zool_mappa_colonne() * 16 - *vw);
    *vy = limita(uy, 0, (int)m68k_read32(D()->w) * 16 - *vh);
    /* some pits go below the last row of the map (the game reads on, into the next column): the view follows its picture */
    if (*vy < my + s_alto - *vh) *vy = my + s_alto - *vh;
    s_dx = *vx - ux; s_dy = *vy - uy;
}

static void disegna_tile(int vx, int vy, int vw, int vh) {
    uint32_t w = m68k_read32(D()->w), mappa = m68k_read32(D()->mappa) + 12, grafica = D()->tile;
    int nc = zool_mappa_colonne();
    memset(s_pf1, 0, sizeof s_pf1);
    for (int c = vx >> 4; c <= (vx + vw - 1) >> 4; c++)
        for (int r = vy >> 4; r <= (vy + vh - 1) >> 4; r++) {
            if (c < 0 || c >= nc || r < 0 || c * (int)w + r >= nc * (int)w) continue;   /* r >= w: see rettangolo */
            const uint8_t *g = g_amiga_mem + grafica + m68k_read8(mappa + (uint32_t)c * w + (uint32_t)r) * 128u;
            for (int y = 0; y < 16; y++, g += 8) {
                int py = r * 16 + y - vy;
                if (py < 0 || py >= vh) continue;
                for (int x = 0; x < 16; x++) {
                    int px = c * 16 + x - vx;
                    if (px < 0 || px >= vw) continue;
                    int b = 7 - (x & 7), k = x >> 3;
                    s_pf1[py][px] = (uint8_t)((g[k] >> b & 1) | (g[2 + k] >> b & 1) << 1 |
                                              (g[4 + k] >> b & 1) << 2 | (g[6 + k] >> b & 1) << 3);
                }
            }
        }
}

static void disegna_oggetti(const vista_t *v, int foto, int vx, int vy, int vw, int vh) {
    uint32_t tab = m68k_read8(D()->mondo) == 4 ? D()->lampo4 : D()->lampo;
    int colore = 0;                                  /* flash: a zero in the table keeps the plane set */
    for (int p = 0; p < 4; p++) if (!m68k_read8(tab + 3u - (uint32_t)p)) colore |= 1 << p;
    for (int i = 0; i < s_foto[foto].n; i++) {
        const oggetto_t *o = &s_foto[foto].o[i];
        if (g_os_quadri - s_nato[POSTO(o->a)] < ASSESTATO && s_nato[POSTO(o->a)]) continue;
        int x0 = o->x - v->cam_x - 17 + v->mx - vx, y0 = o->y - v->cam_y + v->my - (16 - BARRA) - vy;
        if (x0 >= vw || x0 + o->largo * 8 <= 0 || y0 >= vh || y0 + o->alto <= 0) continue;
        if (o->maschera + (uint32_t)(o->alto * o->largo) >= g_amiga_mem_size) continue;
        for (int y = 0; y < o->alto; y++) {
            int py = y0 + y;
            if (py < 0 || py >= vh) continue;
            const uint8_t *m = g_amiga_mem + o->maschera + y * o->passo, *d = g_amiga_mem + o->dati + y * o->passo;
            for (int x = 0; x < o->largo * 8; x++) {
                int px = x0 + x, b = 7 - (x & 7), k = x >> 3;
                if (px < 0 || px >= vw || !(m[k] >> b & 1)) continue;
                int c = colore;
                if (!o->lampo)
                    c = (d[k] >> b & 1) | (d[k + o->piano] >> b & 1) << 1 |
                        (d[k + 2 * o->piano] >> b & 1) << 2 | (d[k + 3 * o->piano] >> b & 1) << 3;
                s_pf1[py][px] = (uint8_t)c;
            }
        }
    }
}

/* one line of background colours (0-7) for screen x from sx: 640x256 image, repeats every 320 pixels and 256 lines */
static void riga_sfondo(uint8_t *out, int n, const amiga_riga_t *r, int sx, int sy, int giro) {
    uint32_t base = m68k_read32(D()->sfondo) + 0x60000;
    uint32_t p1 = (r->pt[1] & ~1u) - base;
    int riga = (int)(p1 / 80) + sy - BARRA;
    if (riga >= 255 && 255 - (int)(p1 / 80) != giro) riga++;   /* line 255 is skipped, unless both buffers restart together */
    uint32_t a = base + (uint32_t)(riga & 255) * 80u;
    if (a + 0xA000 + 80 >= g_amiga_mem_size) { memset(out, 0, (size_t)n); return; }
    const uint8_t *m = g_amiga_mem + a;
    int i = (sx - r->primo - (r->con1 >> 4 & 15) + (int)(p1 % 80) * 8) % 320;
    if (i < 0) i += 320;
    for (int x = 0; x < n; x++) {
        int o = i >> 3, b = 7 - (i & 7);
        out[x] = (uint8_t)((m[o] >> b & 1) | (m[o + 0x5000] >> b & 1) << 1 | (m[o + 0xA000] >> b & 1) << 2);
        if (++i == 320) i = 0;
    }
}

/* the same background for a virtual camera.  It moves at half the camera's speed: first pixel (mx + 1) / 2 of the
 * image at screen x 0, line (my + 15) / 2 at screen line 16 */
static int modulo(int a, int m) { a %= m; return a < 0 ? a + m : a; }
static int vicini(int a, int b, int m) { int d = modulo(a - b, m); return d <= 1 || d >= m - 1; }
static void riga_sfondo_vista(uint8_t *out, int n, const amiga_riga_t *r, int mx, int my, int sx, int sy) {
    uint32_t base = m68k_read32(D()->sfondo) + 0x60000;
    uint32_t p1 = (r->pt[1] & ~1u) - base;
    int ox = (mx + s_dx + 1) >> 1, oy = (my + s_dy + 15) >> 1;
    /* the hardware says otherwise (a screen with another law): its position, moved by half of what the view moved */
    int hx = (int)(p1 % 80) * 8 - r->primo - (r->con1 >> 4 & 15), hy = (int)(p1 / 80);
    if (!vicini(hx, (mx + 1) >> 1, 320)) ox = hx + s_dx / 2;
    if (!vicini(hy, (my + 15) >> 1, 256)) oy = hy + s_dy / 2;
    uint32_t a = base + (uint32_t)modulo(oy + sy - BARRA, 256) * 80u;
    if (a + 0xA000 + 80 >= g_amiga_mem_size) { memset(out, 0, (size_t)n); return; }
    const uint8_t *m = g_amiga_mem + a;
    int i = modulo(ox + sx, 320);
    for (int x = 0; x < n; x++) {
        int o = i >> 3, b = 7 - (i & 7);
        out[x] = (uint8_t)((m[o] >> b & 1) | (m[o + 0x5000] >> b & 1) << 1 | (m[o + 0xA000] >> b & 1) << 2);
        if (++i == 320) i = 0;
    }
}

static uint32_t rgb12(uint32_t c) {
    return 0xFF000000u | (c >> 8 & 15) * 0x110000u | (c >> 4 & 15) * 0x1100u | (c & 15) * 0x11u;
}
/* sky colour of screen line sy for the camera of v, moved by dy.  Smooth: one 24-bit step per line between two bands.
 * AGA, CD32: the game changes COLOR00 every 16 lines, from a table, scrolling at a quarter of the camera's speed
 * (AGA $1CA12).  ECS: COLOR09 every 26 lines ($1CCFA), at half speed; the table ends with $FFFF on both sides */
static uint32_t cielo(const vista_t *v, int dy, int sy, uint32_t colore, int sfuma) {
    uint32_t c, d;
    int t, alto;
    if (v->cielo) {
        alto = 26;
        t = sy - 1 + dy / 2 - (v->cielo_fase >> 1);     /* each band starts at the end of a line */
        int i = t >= 0 ? t / alto : -((alto - 1 - t) / alto);
        t -= i * alto;
        uint32_t a = v->cielo, b;
        for (int k = 0; k <= abs(i); k++) {          /* as far as the table goes */
            if (k) a = b;
            b = i < 0 ? a - 2 : a + 2;
            if (m68k_read16(b) == 0xFFFF) break;
        }
        c = m68k_read16(a);
        d = m68k_read16(a + 2);
        if (d == 0xFFFF) d = c;
    } else {
        if (m68k_read8(D()->senza_cielo) == 0x35) return colore;  /* no gradient in this level */
        alto = 16;
        t = ((v->cam_y + dy) >> 2) + sy - 15;
        int i = t >> 4;
        if (t < 0) t = i = 0;
        t &= 15;
        c = m68k_read16(D()->cielo + (uint32_t)i * 2u);
        d = m68k_read16(D()->cielo + 2u + (uint32_t)i * 2u);
    }
    uint32_t e = rgb12(c), f = rgb12(d);
    if (!sfuma || !zool_cielo_vicini(e, f)) return e;
    return zool_cielo_fra(e, f, t, alto);
}

void zool_zoom_componi(int mezzo) {
    static int prova = -1;                           /* ZOOL_ZOOM_PROVA=1: my picture against the game's */
    if (prova < 0) prova = getenv("ZOOL_ZOOM_PROVA") ? atoi(getenv("ZOOL_ZOOM_PROVA")) : 0;
    static const char *cambi; static int letto;      /* ZOOL_CAMBIA_ZOOM=q:zoom,...  (tests) */
    if (!letto) { letto = 1; cambi = getenv("ZOOL_CAMBIA_ZOOM"); }
    for (const char *c = cambi; c && *c; c += strcspn(c, ",") + (c[strcspn(c, ",")] ? 1 : 0)) {
        unsigned long long q; int z;
        if (sscanf(c, "%llu:%d", &q, &z) == 2 && q == g_os_quadri) g_amiga_zoom = z;
    }
    s_alto = limita(amiga_hw_altezza_visibile(), 64, AMIGA_ALTEZZA_GIOCO);
    if (!zool_zoom_attivo()) return;
    if (s_boss && s_chiusa < CHIUSURA) s_chiusa++;
    if (!s_boss && s_chiusa > 0) s_chiusa--;
    if (zoom_ora() <= 100) return;
    const dati_t *d = D();
    vista_t v;
    if (!trova_vista(&v, mezzo)) {
        if (prova) {
            const amiga_riga_t *r = amiga_hw_riga(BARRA);
            fprintf(stderr, "[zoom] q%llu camera not found: pt %06X con1 %02X, swap %06X/%d/%X\n", (unsigned long long)g_os_quadri,
                    r ? r->pt[0] : 0, r ? r->con1 : 0, s_scambio.scroll, s_scambio.y_anello, s_scambio.fine);
        }
        return;
    }
    int L = g_amiga_largo, cw = AMIGA_LARGHEZZA_GIOCO + 2 * L;
    int vx, vy, vw, vh;
    rettangolo(zoom_ora(), v.mx, v.my, &vx, &vy, &vw, &vh);
    if (vw > AMIGA_LARGHEZZA || vh + BARRA > AMIGA_ALTEZZA) return;
    disegna_tile(vx, vy, vw, vh + 1);
    disegna_oggetti(&v, mezzo ? 2 : v.foto, vx, vy, vw, vh + 1);
    int giro = v.y_anello - 0x11;                    /* lines before the level buffer starts again */
    if (giro < 0) giro += 0x120;
    if (!d->barra) giro = 1 << 20;                   /* the ECS version does not skip a line there */
    int altezza = (int)m68k_read32(D()->w) * 16;

    uint32_t *fb = amiga_hw_quadro_scrivibile();
    for (int y = 0; y < s_alto; y++) memcpy(s_centro[y], fb + y * AMIGA_LARGHEZZA, sizeof s_centro[y]);
    const amiga_riga_t *prima = amiga_hw_riga(BARRA);
    const uint8_t *sprite = amiga_hw_maschera_sprite();
    long diversi = 0, visti = 0;
    for (int y = 0; y < vh; y++) {
        int sy = y + vy - v.my;
        const amiga_riga_t *r = amiga_hw_riga(limita(sy, BARRA, s_alto - 1));
        if (!r) r = prima;
        uint32_t *out = fb + (y + BARRA) * AMIGA_LARGHEZZA;
        int py = y + (sy - BARRA >= giro);
        if (vy + vh <= altezza && py + vy >= altezza) py = altezza - 1 - vy;
        int riga_gioco = sy >= BARRA && sy < s_alto, sx0 = vx - v.mx;
        uint32_t vuoto = cielo(&v, s_dy, sy - s_dy, r->tavolozza[0], g_zool_cielo);
        uint8_t fondo[AMIGA_LARGHEZZA], fondo_gioco[AMIGA_LARGHEZZA];
        if (d->sfondo) {
            riga_sfondo_vista(fondo, vw, prima, v.mx, v.my, sx0 - s_dx, sy - s_dy);
            if (riga_gioco) riga_sfondo(fondo_gioco, vw, prima, sx0, sy, giro);
        }
        for (int x = 0; x < vw; x++) {
            int sx = x + sx0, c = s_pf1[py][x];
            uint32_t mio = !d->sfondo ? c == 9 ? vuoto : r->tavolozza[c] :
                           c ? r->tavolozza[c] : fondo[x] ? r->tavolozza[r->pf2_base + fondo[x]] : vuoto;
            if (riga_gioco && sx >= -L && sx < AMIGA_LARGHEZZA_GIOCO + L) {
                /* the game's picture: what is not level, objects or background (sprites, anything unknown) is kept */
                uint32_t suo = s_centro[sy][sx + L];
                uint32_t atteso = !d->sfondo ? r->tavolozza[c] : c ? mio : r->tavolozza[fondo_gioco[x] ? r->pf2_base + fondo_gioco[x] : 0];
                int spr = sprite[sy * AMIGA_LARGHEZZA + sx + L];
                visti++;
                if (suo != atteso && (spr != 2 || d->barra)) diversi++;
                if (spr == 2 && !d->barra) {         /* ECS: the score, drawn below */
                    if (prova > 1) mio = 0xFF00FF00;
                } else if (suo != atteso || spr) mio = suo;
                if (prova > 1 && spr != 2) mio = suo != atteso ? 0xFFFF00FF : (mio >> 1 & 0x7F7F7F) | 0xFF000000u;
            }
            out[x] = mio;
        }
    }
    if (prova) {
        int ox = v.cam_x + 17 - v.mx, oy = v.cam_y - v.my + 16 - BARRA;
        if (!mezzo) comparse(v.foto, vx + ox, vy + oy, vx + ox + vw, vy + oy + vh);
        int male = 0;
        int ci = d->sfondo ? 0 : 9;
        for (int y = BARRA + 1; y < s_alto; y++) {
            const amiga_riga_t *r = amiga_hw_riga(y);
            if (r && !g_zool_cielo && cielo(&v, 0, y, r->tavolozza[ci], 0) != r->tavolozza[ci]) male++;
        }
        if (male) fprintf(stderr, "[zoom] q%llu sky: %d lines differ\n", (unsigned long long)g_os_quadri, male);
    }
    if (prova) fprintf(stderr, "[zoom] q%llu %s view %d,%d in %d,%d: %ld of %ld pixels differ, %d objects\n",
                       (unsigned long long)g_os_quadri, mezzo ? "half" : "full", v.mx, v.my, vx, vy, diversi, visti,
                       s_foto[mezzo ? 2 : v.foto].n);
    /* score bar: centred, its border pattern (8 pixels) repeated to the sides */
    int cx = (vw - cw) / 2;
    for (int y = 0; y < BARRA; y++) {
        uint32_t *out = fb + y * AMIGA_LARGHEZZA;
        for (int x = 0; x < vw; x++) {
            int s = x - cx;
            if (s < 0) s = ((s % 8) + 8) % 8;
            else if (s >= cw) s = cw - 8 + (s - cw) % 8;
            out[x] = s_centro[y][s];
        }
    }
    if (!d->barra)                                   /* ECS: the score is made of sprites, at the top and at the bottom */
        for (int y = 0; y < s_alto; y++)
            for (int x = 0; x < cw; x++)
                if (sprite[y * AMIGA_LARGHEZZA + x] == 2)
                    fb[(y < s_alto / 2 ? y : y + vh - s_alto) * AMIGA_LARGHEZZA + x + cx] = s_centro[y][x];
    amiga_hw_vista(vw, vh + BARRA);
}

/* ------------------------------------------------------------ enemies */

static int leggi_lista(uint32_t *a, int n) {
    int k = 0;
    for (uint32_t o = m68k_read32(D()->oggetti); o != 0xFFFFFFFFu && o + 0x20 < g_amiga_mem_size && k < n; o = m68k_read32(o + 0xE)) a[k++] = o;
    return k;
}

static struct { int c0, c1, r0, r1, valido; } s_celle;       /* cells already scanned (32x32) */
/* where the view would be without the edges of the map (cells), and the game's own camera, at the previous scan */
static struct { int c0, c1, r0, r1; } s_libera;
static vista_t s_camera;
static struct { int c, r; } s_attesa[8];                     /* bosses in the view, not yet to be created */
static int s_n_attesa;

/* object types: the same in every version */
#define MARTELLO 0x81                 /* the hammer that raises the platform: without it the level cannot go on */
static int tipo_cella(uint32_t cella) {
    uint32_t t = m68k_read32(m68k_read32(D()->tipi) + (m68k_read8(cella) & 0x3Fu) * 4u);
    return t + 8 < g_amiga_mem_size ? m68k_read8(t + 8) : 0;
}
static int e_boss(uint32_t cella) {                          /* the six bosses */
    switch (tipo_cella(cella)) {
        case 0x18: case 0x4C: case 0x86: case 0x87: case 0x8A: case 0x8B: return 1;
    }
    return 0;
}
/* would the game's own scans (AGA $F978 and the others) have reached this cell? */
static int nella_zona_del_gioco(const vista_t *v, int c, int r) {
    int w = (int)m68k_read32(D()->w), c0 = (int)(v->pos / (uint32_t)w) / 2, r0 = (int)v->riga / 2;
    int destra = zool_cd32() && !g_amiga_largo ? 10 : 12;
    return c >= c0 - 2 && c <= c0 + destra && r >= r0 - 2 && r <= r0 + 11;
}

void zool_zoom_azzera(void) {
    s_celle.valido = 0;
    s_n_attesa = 0;
    s_boss = m68k_read8(D()->fermo) != 0;
    s_chiusa = s_boss ? CHIUSURA : 0;
    memset(s_nato, 0, sizeof s_nato);
    if (m68k_read32(D()->w)) leggi_vista(&s_scambio, 0);     /* also after loading a state */
}

static void nasci(uint32_t a, int c, int r) {              /* the game creates the enemy of a cell */
    uint32_t salva = g_cpu.A[4];
    g_cpu.A[4] = a;
    uint32_t prima[128], dopo[128];
    int np = leggi_lista(prima, 128);
    zool_chiama(D()->nascita);
    g_cpu.A[4] = salva;
    int nd = leggi_lista(dopo, 128);
    for (int i = 0; i < nd; i++) {
        int vecchio = 0;
        for (int j = 0; j < np && !vecchio; j++) vecchio = prima[j] == dopo[i];
        if (!vecchio) s_nato[POSTO(dopo[i])] = g_os_quadri;
    }
    if (getenv("ZOOL_ZOOM_PROVA"))
        fprintf(stderr, "[zoom] q%llu cell %d,%d type $%02X %s\n", (unsigned long long)g_os_quadri, c, r,
                m68k_read8(a) & 0x3F, m68k_read8(a) & 0x80 ? "born" : "NOT born");
}

static void boss_in_attesa(void) {                    /* at the game's own scans: the camera has just moved by a cell */
    vista_t v;
    leggi_vista(&v, 0);
    for (int i = 0; i < s_n_attesa; i++) {
        int c = s_attesa[i].c, r = s_attesa[i].r;
        if (!nella_zona_del_gioco(&v, c, r)) continue;
        s_attesa[i--] = s_attesa[--s_n_attesa];
        uint32_t a = m68k_read32(D()->celle) + (uint32_t)(c * (int)(m68k_read32(D()->w) / 2) + r);
        if (!(m68k_read8(a) & 0x80)) nasci(a, c, r);
    }
}

/* An enemy killed comes back when its cell leaves the scanned area and enters it again.  At the edges of the map the view
 * stands still and may hold a cell for good, where the game would have scrolled it away: there the cell counts as gone when
 * it is out of the view as it would be without the edge.  The hammer comes back at the latest where the game does it. */
static int rinasce(const vista_t *v, uint32_t a, int c, int r, int c0, int c1, int r0, int r1, int visibile) {
    int entra = c >= c0 && c <= c1 && r >= r0 && r <= r1 &&
                !(c >= s_libera.c0 && c <= s_libera.c1 && r >= s_libera.r0 && r <= s_libera.r1);
    if (tipo_cella(a) == MARTELLO)
        return entra || (nella_zona_del_gioco(v, c, r) && !nella_zona_del_gioco(&s_camera, c, r));
    return entra && !visibile;
}

void zool_zoom_nascite(void) {
    static int piattaforme;
    if (!zool_zoom_attivo()) {
        s_celle.valido = 0;
        s_boss = s_chiusa = 0;
        if (piattaforme) { piattaforme = 0; zool_tabella_riscrivi(); }
        return;
    }
    int boss = m68k_read8(D()->fermo) != 0;
    if (s_boss && !boss) s_celle.valido = 0;                 /* the enemies dropped during the fight */
    s_boss = boss;
    vista_t v;
    int vx, vy, vw, vh;
    leggi_vista(&v, 0);
    rettangolo(g_amiga_zoom, v.mx, v.my, &vx, &vy, &vw, &vh);
    /* the rising platform (AGA $10878) and another object ($18054) have their own window around the camera */
    piattaforme = 1;
    int a_sx = v.mx - vx - 17 + 100, a_dx = vx + vw - v.mx + 17 - 320 + 100;
    for (int i = 0; i < 4; i += 2) {
        m68k_write16(D()->finestre[i], (uint16_t)a_sx);
        m68k_write16(D()->finestre[i + 1], (uint16_t)(a_sx + a_dx));
    }
    int w2 = (int)m68k_read32(D()->w) / 2, nc = zool_mappa_colonne() / 2;
    int c0 = limita((vx - MARGINE) >> 5, 0, nc - 1), c1 = limita((vx + vw + MARGINE) >> 5, 0, nc - 1);
    int r0 = limita((vy - MARGINE) >> 5, 0, w2 - 1), r1 = limita((vy + vh + MARGINE) >> 5, 0, w2 - 1);
    int lx = vx - s_dx, ly = vy - s_dy;                      /* the view without the edges of the map */
    int l0 = (lx - MARGINE) >> 5, l1 = (lx + vw + MARGINE) >> 5, m0 = (ly - MARGINE) >> 5, m1 = (ly + vh + MARGINE) >> 5;
    if (!s_celle.valido) s_n_attesa = 0;
    for (int c = c0; c <= c1; c++)
        for (int r = r0; r <= r1; r++) {
            uint32_t a = m68k_read32(D()->celle) + (uint32_t)(c * w2 + r);
            if (!(m68k_read8(a) & 0x3F) || (m68k_read8(a) & 0x80)) continue;
            if (s_celle.valido && c >= s_celle.c0 && c <= s_celle.c1 && r >= s_celle.r0 && r <= s_celle.r1) {
                int visibile = c * 32 + 48 > vx && c * 32 - 16 < vx + vw && r * 32 + 48 > vy && r * 32 - 32 < vy + vh;
                if (!rinasce(&v, a, c, r, l0, l1, m0, m1, visibile)) continue;
            }
            if (e_boss(a) && !nella_zona_del_gioco(&v, c, r)) {
                if (s_n_attesa < 8) { s_attesa[s_n_attesa].c = c; s_attesa[s_n_attesa++].r = r; }
                continue;
            }
            nasci(a, c, r);
        }
    s_celle.c0 = c0; s_celle.c1 = c1; s_celle.r0 = r0; s_celle.r1 = r1; s_celle.valido = 1;
    s_libera.c0 = l0; s_libera.c1 = l1; s_libera.r0 = m0; s_libera.r1 = m1;
    s_camera = v;
}

int zool_zoom_aggancio(uint32_t pc) {
    if (!zool_zoom_attivo()) return 0;
    const dati_t *d = D();
    for (int i = 0; i < 4; i++) if (pc == d->scansioni[i]) { boss_in_attesa(); return 1; }     /* the game's own scans, at its edges */
    if (pc == d->vicino && !s_boss) {                            /* D0 = 0: the object at A6 is near enough */
        vista_t v;
        int vx, vy, vw, vh;
        leggi_vista(&v, 0);
        rettangolo(g_amiga_zoom, v.mx, v.my, &vx, &vy, &vw, &vh);
        int mx = m68k_read16(d->vicino_n) >= 0xFA ? 250 : 100, my = 150;
        if (mx <= MARGINE + 32) mx = MARGINE + 32;
        int x = (int16_t)m68k_read16(g_cpu.A[6]) - v.cam_x + v.mx, y = (int16_t)m68k_read16(g_cpu.A[6] + 2) - v.cam_y + v.my - (16 - BARRA);
        int vicino = x >= vx - mx && x < vx + vw + mx && y >= vy - my && y < vy + vh + my;
        g_cpu.D[0] = (g_cpu.D[0] & 0xFFFFFF00u) | (vicino ? 0 : 0xFF);
        g_cpu.SR = (uint16_t)(vicino ? g_cpu.SR | 4 : g_cpu.SR & ~4);   /* some callers test Z */
        return 1;
    }
    return 0;
}

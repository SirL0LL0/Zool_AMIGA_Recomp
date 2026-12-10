/* zool_scritta.c - "PRESS SPACE FOR OPTIONS" sotto il logo del titolo diventa
 * "SPACE OR SELECT FOR OPTIONS" (Select del joypad: azione Opzioni, amiga_ingressi.h).
 *
 * La scritta fa parte del disegno del logo (lista copper del titolo $8580: 4 piani da righe di 40
 * byte, puntatori nella lista a $85AA/$85AE...), righe 83-91, lettere di 3 pixel + 1 di spazio: il
 * colore 6 e' la lettera, il 4 l'ombra sotto, intorno la fascia (colori E/F).  Niente grafica del gioco
 * qui: a ogni quadro del titolo, se la zona e' quella originale (CRC), si prendono le lettere dalla
 * scritta stessa, si aggiunge una L nello stesso stile e si riscrive la zona.
 * ECS: la stessa grafica (stesso CRC), lista copper del titolo $8862, puntatori a $888C/$8890...
 * (piani contigui da $70000).  Il CD32 non ha la scritta (la lista non e' mai questa). */
#include <stdint.h>
#include <string.h>
#include "genesis_runtime.h"
#include "amiga_disco.h"            /* amiga_crc32 */

#define RIGA0   83
#define RIGHE   9
#define BYTE0   13                  /* x da 104 */
#define NBYTE   15                  /* a 223 */
#define X0      (BYTE0 * 8)
#define LARGO   (NBYTE * 8)
#define CRC_VECCHIA 0xA3A227E8u

uint16_t amiga_hw_registro(uint32_t off);
int zool_ecs(void);

static uint32_t lista(void) { return zool_ecs() ? 0x8862u : 0x8580u; }
static uint32_t piano(int p) {
    uint32_t a = (zool_ecs() ? 0x888Cu : 0x85AAu) + 8u * (uint32_t)p;   /* BPLxPTH, poi BPLxPTL a +4 */
    return (uint32_t)m68k_read16(a) << 16 | m68k_read16(a + 4u);
}

static int testo(int c) { return c == 4 || c == 6; }

void zool_scritta_titolo(void) {
    if (((uint32_t)amiga_hw_registro(0x80) << 16 | amiga_hw_registro(0x82)) != lista()) return;
    uint8_t raw[4 * RIGHE * NBYTE];
    for (int p = 0, k = 0; p < 4; p++)
        for (int r = 0; r < RIGHE; r++)
            for (int b = 0; b < NBYTE; b++)
                raw[k++] = m68k_read8(piano(p) + (uint32_t)(RIGA0 + r) * 40u + BYTE0 + (uint32_t)b);
    if (amiga_crc32(raw, sizeof raw) != CRC_VECCHIA) return;

    uint8_t g[RIGHE][LARGO], nuovo[RIGHE][LARGO];
    for (int r = 0; r < RIGHE; r++)
        for (int x = 0; x < LARGO; x++) {
            int c = 0;
            for (int p = 0; p < 4; p++)
                if (raw[(p * RIGHE + r) * NBYTE + x / 8] >> (7 - x % 8) & 1) c |= 1 << p;
            g[r][x] = (uint8_t)c;
        }
    /* lo sfondo della fascia: sotto le lettere, il pixel non di testo piu' vicino nella riga */
    for (int r = 0; r < RIGHE; r++)
        for (int x = 0; x < LARGO; x++) {
            int v = g[r][x];
            for (int k = 1; testo(v) && k < LARGO; k++) {
                if (x - k >= 0 && !testo(g[r][x - k])) v = g[r][x - k];
                else if (x + k < LARGO && !testo(g[r][x + k])) v = g[r][x + k];
            }
            nuovo[r][x] = (uint8_t)v;
        }
    /* le lettere di "PRESS SPACE FOR OPTIONS" (x della colonna sinistra) e la L */
    static const struct { char c; int x; } lettere[] = {
        { 'P', 119 }, { 'R', 123 }, { 'E', 127 }, { 'S', 131 }, { 'A', 151 }, { 'C', 155 },
        { 'F', 167 }, { 'O', 171 }, { 'T', 191 }, { 'I', 195 }, { 'N', 203 },
    };
    static const char *const elle[RIGHE] = { "4..", "6..", "6..", "6..", "6..", "6..", "6..", "666", "444" };
    static const char frase[] = "SPACE OR SELECT FOR OPTIONS";
    int n = (int)sizeof frase - 1, inizio = (119 + 210) / 2 - (n * 4 - 1) / 2;
    for (int i = 0; i < n; i++) {
        char ch = frase[i];
        if (ch == ' ') continue;
        int sx = -1;
        for (unsigned k = 0; k < sizeof lettere / sizeof lettere[0]; k++) if (lettere[k].c == ch) sx = lettere[k].x;
        for (int r = 0; r < RIGHE; r++)
            for (int c = 0; c < 3; c++) {
                int v = ch == 'L' ? (elle[r][c] == '.' ? -1 : elle[r][c] - '0')
                                  : (sx >= 0 && testo(g[r][sx - X0 + c]) ? g[r][sx - X0 + c] : -1);
                if (v >= 0) nuovo[r][inizio + i * 4 + c - X0] = (uint8_t)v;
            }
    }
    for (int p = 0; p < 4; p++)
        for (int r = 0; r < RIGHE; r++)
            for (int b = 0; b < NBYTE; b++) {
                uint8_t v = 0;
                for (int k = 0; k < 8; k++) if (nuovo[r][b * 8 + k] >> p & 1) v |= (uint8_t)(0x80 >> k);
                m68k_write8(piano(p) + (uint32_t)(RIGA0 + r) * 40u + BYTE0 + (uint32_t)b, v);
            }
}

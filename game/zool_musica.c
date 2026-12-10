/* zool_musica.c - un lettore di moduli ProTracker (M.K., 4 canali, 31 campioni) per avere la musica
 * insieme agli effetti.
 *
 * Sull'Amiga Zool fa scegliere o la musica o gli effetti: il modulo (rock.mod, sonc.mod, zool.mod,
 * rave.mod sul disco 1) si carica a $2D920, dove in modalita' effetti stanno i campioni dei suoni, e il
 * suo lettore occupa i 4 canali di Paula.  Qui il gioco resta in modalita' effetti e il modulo lo suona
 * questo lettore, in C, sommato all'uscita di Paula (amiga_paula.c, g_amiga_audio_extra).
 *
 * Tempo come sull'Amiga col CIA: un tick ogni 2,5/BPM secondi (125 BPM = 50 al secondo), "speed" tick per
 * riga.  Periodi PAL (clock 3.546.895 Hz), canali 0 e 3 a sinistra, 1 e 2 a destra.  Effetti: 0-F ed
 * E0-EF del ProTracker (tranne E0 filtro ed E8). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define FREQ        48000
#define CLOCK_PAL   3546895.0

typedef struct { const int8_t *dati; uint32_t lung, loop, loop_lung; int fine, vol; } campione_t;

typedef struct {
    const campione_t *c;
    double pos, passo;
    int periodo, vol, fine;
    int nota_periodo;                 /* periodo della nota (per arpeggio e vibrato) */
    int porta_dest, porta_vel;        /* 3xx */
    int vib_pos, vib_vel, vib_prof;   /* 4xy */
    int trem_pos, trem_vel, trem_prof;
    int loop_riga, loop_conta;        /* E6x */
    int ritardo, taglio;              /* EDx, ECx */
    int eff, par;
    int offset;
    int nota_attesa, camp_attesa;     /* per EDx */
    int trem_vol;
} canale_t;

static uint8_t *s_mod;
static size_t s_n;
static campione_t s_camp[32];
static canale_t s_ch[4];
static int s_ordini, s_pattern_max, s_attivo;
static int s_ordine, s_riga, s_tick, s_speed, s_bpm;
static int s_salta_ordine, s_salta_riga, s_ritardo_pattern;
static double s_campioni_tick, s_resto;
static int s_pausa;                     /* fermo dove e' (fuori dallo schermo di gioco) */
static int s_volume = 75;              /* percento rispetto a Paula, per non coprire gli effetti */

/* la tabella del vibrato di ProTracker (0-255, mezza onda) */
static const uint8_t s_vib[32] = {
    0, 24, 49, 74, 97, 120, 141, 161, 180, 197, 212, 224, 235, 244, 250, 253,
    255, 253, 250, 244, 235, 224, 212, 197, 180, 161, 141, 120, 97, 74, 49, 24 };

/* periodi di ProTracker per finetune 0 (C-1 .. B-3) */
static const int s_periodi[36] = {
    856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
    428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
    214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113 };

static int periodo_fine(int periodo, int fine) {
    if (!fine || periodo <= 0) return periodo;
    /* finetune -8..7 = ottavi di semitono */
    return (int)lround(periodo * pow(2.0, -fine / 96.0));
}

static int indice_periodo(int periodo) {
    int best = 0;
    for (int i = 1; i < 36; i++) if (abs(s_periodi[i] - periodo) < abs(s_periodi[best] - periodo)) best = i;
    return best;
}

static void imposta_passo(canale_t *c, int periodo) {
    if (periodo < 28) periodo = 28;
    c->passo = CLOCK_PAL / periodo / FREQ;
}

void zool_musica_ferma(void) { s_attivo = 0; free(s_mod); s_mod = NULL; }
int zool_musica_attiva(void) { return s_attivo; }
void zool_musica_volume(int percento) { s_volume = percento; }

/* 1 = modulo valido e partito (i dati vengono copiati) */
void zool_musica_ricomincia(void);
int zool_musica_avvia(const uint8_t *mod, size_t n) {
    zool_musica_ferma();
    if (n < 1084 || memcmp(mod + 1080, "M.K.", 4)) return 0;
    s_mod = malloc(n);
    if (!s_mod) return 0;
    memcpy(s_mod, mod, n);
    s_n = n;
    s_ordini = s_mod[950];
    if (s_ordini < 1 || s_ordini > 128) { zool_musica_ferma(); return 0; }
    s_pattern_max = 0;
    for (int i = 0; i < 128; i++) if (s_mod[952 + i] > s_pattern_max) s_pattern_max = s_mod[952 + i];
    size_t dati = 1084 + (size_t)(s_pattern_max + 1) * 1024;
    memset(s_camp, 0, sizeof s_camp);
    for (int i = 1; i <= 31; i++) {
        const uint8_t *h = s_mod + 20 + 30 * (i - 1);
        campione_t *c = &s_camp[i];
        c->lung = (uint32_t)(h[22] << 8 | h[23]) * 2;
        c->fine = (h[24] & 15) >= 8 ? (h[24] & 15) - 16 : (h[24] & 15);
        c->vol = h[25] > 64 ? 64 : h[25];
        c->loop = (uint32_t)(h[26] << 8 | h[27]) * 2;
        c->loop_lung = (uint32_t)(h[28] << 8 | h[29]) * 2;
        if (dati + c->lung > n) c->lung = dati < n ? (uint32_t)(n - dati) : 0;
        c->dati = (const int8_t *)(s_mod + dati);
        if (c->loop + c->loop_lung > c->lung) c->loop_lung = c->loop < c->lung ? c->lung - c->loop : 0;
        dati += (size_t)(h[22] << 8 | h[23]) * 2;
    }
    zool_musica_ricomincia();
    s_attivo = 1;
    return 1;
}

/* il brano dall'inizio (all'avvio e a ogni inizio di livello) */
void zool_musica_ricomincia(void) {
    memset(s_ch, 0, sizeof s_ch);
    s_ordine = s_riga = 0;
    s_tick = 0;
    s_speed = 6;
    s_bpm = 125;
    s_salta_ordine = s_salta_riga = -1;
    s_ritardo_pattern = 0;
    s_campioni_tick = FREQ * 2.5 / s_bpm;
    s_resto = 0;
}

void zool_musica_pausa(int si) { s_pausa = si; }

static void nota_attacca(canale_t *ch, int camp, int periodo, int eff, int par) {
    if (camp) {
        ch->c = &s_camp[camp];
        ch->vol = ch->c->vol;
        ch->fine = ch->c->fine;
    }
    if (periodo && eff != 3 && eff != 5) {
        if (eff == 0xE && (par >> 4) == 5) ch->fine = (par & 15) >= 8 ? (par & 15) - 16 : (par & 15);
        ch->nota_periodo = periodo_fine(periodo, ch->fine);
        ch->periodo = ch->nota_periodo;
        ch->pos = 0;
        if (eff == 9) {
            if (par) ch->offset = par;
            ch->pos = ch->offset * 256.0;
        }
        if (!(ch->vib_vel & 0x80)) ch->vib_pos = 0;
        ch->trem_pos = 0;
    } else if (periodo) {
        ch->porta_dest = periodo_fine(periodo, ch->fine);
    }
}

static void riga(void) {
    const uint8_t *p = s_mod + 1084 + (size_t)s_mod[952 + s_ordine] * 1024 + (size_t)s_riga * 16;
    for (int n = 0; n < 4; n++, p += 4) {
        canale_t *ch = &s_ch[n];
        int camp = (p[0] & 0xF0) | (p[2] >> 4);
        int periodo = (p[0] & 0x0F) << 8 | p[1];
        int eff = p[2] & 0x0F, par = p[3];
        ch->eff = eff; ch->par = par;
        ch->trem_vol = 0;
        if (camp > 31) camp = 0;
        if (eff == 0xE && (par >> 4) == 0xD && (par & 15)) {      /* EDx: la nota dopo x tick */
            ch->ritardo = par & 15; ch->nota_attesa = periodo; ch->camp_attesa = camp;
            continue;
        }
        ch->ritardo = 0;
        nota_attacca(ch, camp, periodo, eff, par);
        switch (eff) {
        case 0x3: if (par) ch->porta_vel = par; if (periodo) ch->porta_dest = periodo_fine(periodo, ch->fine); break;
        case 0x4: if (par & 0x0F) ch->vib_prof = par & 15; if (par & 0xF0) ch->vib_vel = par >> 4; break;
        case 0x7: if (par & 0x0F) ch->trem_prof = par & 15; if (par & 0xF0) ch->trem_vel = par >> 4; break;
        case 0xB: s_salta_ordine = par; s_salta_riga = 0; break;
        case 0xC: ch->vol = par > 64 ? 64 : par; break;
        case 0xD: s_salta_riga = (par >> 4) * 10 + (par & 15); if (s_salta_ordine < 0) s_salta_ordine = s_ordine + 1; break;
        case 0xE:
            switch (par >> 4) {
            case 0x1: ch->periodo -= par & 15; if (ch->periodo < 113) ch->periodo = 113; break;
            case 0x2: ch->periodo += par & 15; if (ch->periodo > 856) ch->periodo = 856; break;
            case 0x6:
                if (!(par & 15)) ch->loop_riga = s_riga;
                else {
                    if (!ch->loop_conta) ch->loop_conta = par & 15; else ch->loop_conta--;
                    if (ch->loop_conta) { s_salta_ordine = s_ordine; s_salta_riga = ch->loop_riga; }
                }
                break;
            case 0xA: ch->vol += par & 15; if (ch->vol > 64) ch->vol = 64; break;
            case 0xB: ch->vol -= par & 15; if (ch->vol < 0) ch->vol = 0; break;
            case 0xC: ch->taglio = par & 15; if (!ch->taglio) ch->vol = 0; break;
            case 0xE: s_ritardo_pattern = par & 15; break;
            }
            break;
        case 0xF:
            if (par == 0) break;
            if (par < 32) s_speed = par;
            else { s_bpm = par; s_campioni_tick = FREQ * 2.5 / s_bpm; }
            break;
        }
    }
}

static void volume_slide(canale_t *ch, int par) {
    if (par & 0xF0) ch->vol += par >> 4; else ch->vol -= par & 15;
    if (ch->vol < 0) ch->vol = 0;
    if (ch->vol > 64) ch->vol = 64;
}

static void tono(canale_t *ch) {
    if (!ch->porta_dest) return;
    if (ch->periodo < ch->porta_dest) { ch->periodo += ch->porta_vel; if (ch->periodo > ch->porta_dest) ch->periodo = ch->porta_dest; }
    else if (ch->periodo > ch->porta_dest) { ch->periodo -= ch->porta_vel; if (ch->periodo < ch->porta_dest) ch->periodo = ch->porta_dest; }
    ch->nota_periodo = ch->periodo;
}

static int vibrato(canale_t *ch) {
    int d = s_vib[ch->vib_pos & 31] * ch->vib_prof / 128;
    if (ch->vib_pos & 32) d = -d;
    ch->vib_pos = (ch->vib_pos + ch->vib_vel) & 63;
    return d;
}

/* gli effetti dei tick dopo il primo */
static void tick_effetti(void) {
    for (int n = 0; n < 4; n++) {
        canale_t *ch = &s_ch[n];
        int par = ch->par;
        if (ch->ritardo && s_tick == ch->ritardo) {
            nota_attacca(ch, ch->camp_attesa, ch->nota_attesa, 0, 0);
            ch->ritardo = 0;
        }
        switch (ch->eff) {
        case 0x1: ch->periodo -= par; if (ch->periodo < 113) ch->periodo = 113; ch->nota_periodo = ch->periodo; break;
        case 0x2: ch->periodo += par; if (ch->periodo > 856) ch->periodo = 856; ch->nota_periodo = ch->periodo; break;
        case 0x3: tono(ch); break;
        case 0x5: tono(ch); volume_slide(ch, par); break;
        case 0x6: volume_slide(ch, par); break;
        case 0x7: {
            int d = s_vib[ch->trem_pos & 31] * ch->trem_prof / 64;
            ch->trem_vol = (ch->trem_pos & 32) ? -d : d;
            ch->trem_pos = (ch->trem_pos + ch->trem_vel) & 63;
            break;
        }
        case 0xA: volume_slide(ch, par); break;
        case 0xE:
            if ((par >> 4) == 0x9 && (par & 15) && s_tick % (par & 15) == 0) ch->pos = 0;
            if ((par >> 4) == 0xC && s_tick == (par & 15)) ch->vol = 0;
            break;
        }
    }
}

/* il periodo suonato in questo tick (arpeggio e vibrato non cambiano quello della nota) */
static int periodo_suonato(canale_t *ch) {
    int p = ch->periodo;
    if (ch->eff == 0 && ch->par) {
        int k = s_tick % 3, semi = k == 1 ? ch->par >> 4 : k == 2 ? ch->par & 15 : 0;
        if (semi) {
            int i = indice_periodo(ch->nota_periodo) + semi;
            if (i > 35) i = 35;
            p = periodo_fine(s_periodi[i], ch->fine);
        }
    }
    if (ch->eff == 0x4 || ch->eff == 0x6) p += vibrato(ch);
    return p;
}

static void avanza_tick(void) {
    if (s_tick == 0) {
        if (s_ritardo_pattern) { s_ritardo_pattern--; }
        else riga();
    } else tick_effetti();
    for (int n = 0; n < 4; n++) imposta_passo(&s_ch[n], periodo_suonato(&s_ch[n]));
    if (++s_tick >= s_speed) {
        s_tick = 0;
        if (s_ritardo_pattern) return;
        if (s_salta_ordine >= 0) {
            s_ordine = s_salta_ordine;
            s_riga = s_salta_riga >= 0 && s_salta_riga < 64 ? s_salta_riga : 0;
            s_salta_ordine = s_salta_riga = -1;
        } else if (++s_riga >= 64) { s_riga = 0; s_ordine++; }
        if (s_ordine >= s_ordini) s_ordine = 0;           /* il brano ricomincia */
    }
}

/* aggiunge n campioni stereo (48 kHz) a buf; volume_totale = percento del volume del gioco */
void zool_musica_mixa(int16_t *buf, int n, int volume_totale) {
    if (!s_attivo || s_pausa) return;
    for (int k = 0; k < n; k++) {
        if (s_resto <= 0) { avanza_tick(); s_resto += s_campioni_tick; }
        s_resto -= 1.0;
        int sx = 0, dx = 0;
        for (int c = 0; c < 4; c++) {
            canale_t *ch = &s_ch[c];
            if (!ch->c || !ch->c->lung) continue;
            uint32_t i = (uint32_t)ch->pos;
            if (i >= ch->c->lung) {
                if (ch->c->loop_lung > 2) {
                    ch->pos = ch->c->loop + fmod(ch->pos - ch->c->loop, (double)ch->c->loop_lung);
                    i = (uint32_t)ch->pos;
                } else continue;
            }
            int v = ch->vol + ch->trem_vol;
            if (v < 0) v = 0;
            if (v > 64) v = 64;
            int s = ch->c->dati[i] * v;
            if (c == 0 || c == 3) sx += s; else dx += s;
            ch->pos += ch->passo;
        }
        long l = buf[2 * k] + (long)sx * 2 * s_volume / 100 * volume_totale / 100;
        long r = buf[2 * k + 1] + (long)dx * 2 * s_volume / 100 * volume_totale / 100;
        buf[2 * k] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        buf[2 * k + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
}

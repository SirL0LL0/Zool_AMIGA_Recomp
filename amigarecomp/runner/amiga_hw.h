/* amiga_hw.h - l'hardware Amiga (OCS) visto dal runner.
 *
 * Il runner non conosce il gioco: memoria, chip custom, CIA e video sono
 * quelli dell'A500. Cio' che e' del gioco arriva da g_game_spec.
 */
#pragma once
#include <stdint.h>

/* PAL di partenza; NTSC (amiga_imposta_ntsc, il CD32 americano): 7.159.090 Hz, 262 righe, 60 quadri al secondo */
extern uint32_t g_amiga_clock_cpu, g_amiga_righe_quadro;
extern int g_amiga_ntsc;
void amiga_imposta_ntsc(int ntsc);
#define AMIGA_CLOCK_CPU     g_amiga_clock_cpu    /* 68000 dell'Amiga: 7.093.790 Hz PAL */
#define AMIGA_CICLI_RIGA    454u                 /* riga: 227 cicli colore */
#define AMIGA_RIGHE_QUADRO  g_amiga_righe_quadro /* PAL 313 (50 Hz, quadro lungo), NTSC 262 */
#define AMIGA_CICLI_QUADRO  (AMIGA_CICLI_RIGA * AMIGA_RIGHE_QUADRO)
#define AMIGA_LARGHEZZA     640                  /* il framebuffer: overscan, schermo largo e zoom */
#define AMIGA_ALTEZZA       384
#define AMIGA_ALTEZZA_VIDEO 288                  /* le righe che il chip puo' mostrare */
#define AMIGA_LARGHEZZA_GIOCO 320                /* colonne usate di solito (per la finestra) */
#define AMIGA_ALTEZZA_GIOCO 256                  /* righe usate di solito (PAL) */
#define AMIGA_PAR           (4.0 / 3.0 * 256.0 / 320.0)   /* forma del pixel lowres PAL su un 4:3 */
#define AMIGA_PAR_NTSC      (4.0 / 3.0 * 218.0 / 320.0)   /* e NTSC: le righe fino alla fine del quadro (dalla $2C: 218) riempiono il 4:3 */

extern uint8_t *g_amiga_mem;          /* immagine della chip RAM (e oltre) */
extern uint32_t g_amiga_mem_size;
extern uint64_t g_amiga_letture_vhpos;

/* velocita' della CPU rispetto al 68000 a 7,16 MHz (1 = A500, 48 = A4000):
 * il C generato conta cicli 68000, e in un quadro la CPU ne fa
 * AMIGA_CICLI_QUADRO * g_amiga_cpu_x (g_vblank_threshold); pennello, audio e
 * tempo dei chip custom restano quelli veri (cicli / g_amiga_cpu_x) */
extern uint32_t g_amiga_cpu_x;

/* in amiga_glue.c: consegna presto gli interrupt in attesa; salta a fine quadro */
void amiga_interrupt_presto(void);
void amiga_glue_salta_al_quadro(void);

void     amiga_hw_init(void);
/* i timer dei CIA portati a adesso (alzano i loro interrupt); i cicli CPU al prossimo, UINT64_MAX nessuno */
uint64_t amiga_hw_eventi(void);
/* schermo largo (amiga_hw.c): pixel in piu' per lato, righe larghe, PF2 a giro */
extern int g_amiga_largo;
extern int (*g_amiga_riga_larga)(int riga);
extern int g_amiga_pf2_riga, g_amiga_pf2_periodo;
/* formato scelto (menu, impostazioni.ini, AMIGA_FORMATO=1): 1 = 16:9.  Il gioco lo legge e
 * mette g_amiga_formato_possibile = 1 se lo sa fare (amiga_glue.c) */
extern int g_amiga_formato_largo, g_amiga_formato_possibile;
/* Zoom out (percent, 100 = off): the game composes a larger picture around its own after the frame has been
 * drawn (g_amiga_dopo_il_disegno), from the registers of each line, and sets its size with amiga_hw_vista.
 * The game sets g_amiga_zoom_possibile when it can (amiga_glue.c) */
extern int g_amiga_zoom, g_amiga_zoom_possibile;
typedef struct {
    uint32_t pt[8], tavolozza[256];              /* bitplane pointers and palette of the line */
    uint16_t con1;
    int primo, pf2_base, valida;                 /* x of the first pixel fetched, first PF2 colour */
} amiga_riga_t;
const amiga_riga_t *amiga_hw_riga(int y);        /* NULL if the line was not drawn (or the zoom is off) */
uint32_t *amiga_hw_quadro_scrivibile(void);
uint32_t amiga_hw_tavolozza(int i);               /* a colour of the palette now, ARGB */
const uint8_t *amiga_hw_maschera_sprite(void);   /* 1 = the pixel of the framebuffer comes from a sprite */
void     amiga_hw_vista(int colonne, int righe); /* visible size of this frame */
/* intorno al disegno di ogni quadro (amiga_glue.c): il gioco prepara un'immagine diversa (oggetti a
 * meta' strada) e dopo rimette la memoria */
extern void (*g_amiga_prima_del_disegno)(void);
extern void (*g_amiga_dopo_il_disegno)(void);
/* la prossima scrittura del registro custom off (CPU o copper) prende il valore v */
void     amiga_hw_sostituisci_scrittura(uint32_t off, uint16_t v);
extern int g_amiga_ritmo_pal;                 /* 1 = un VBlank su 6 non arriva: 50 Hz per chi li conta */
uint16_t amiga_hw_colore(int i);              /* COLORxx in questo momento, $0RGB */
/* I marchi di scrittura (il 3D a risoluzione piena, game/f1gp_3d.c): se g_amiga_marchi c'e', ogni
 * byte di memoria scritto dal processore o dal blitter prende g_amiga_marchio_ora, e quando si
 * ricompone il quadro si legge anche il marchio di ogni pixel (il piu' recente dei suoi bitplane). */
extern uint32_t *g_amiga_marchi, g_amiga_marchio_ora;
/* diagnostica: se c'e', ogni scrittura in memoria del processore (blitter = 0) o del blitter (1);
 * se torna 1 la scrittura non si fa */
extern int (*g_amiga_osserva_scrittura)(uint32_t a, int blitter);
extern uint32_t g_amiga_ultimo_ritorno;
extern void (*g_amiga_osserva_blit)(void);  /* se c'e', a ogni BLTSIZE prima del blit */
uint16_t amiga_hw_registro(uint32_t off);   /* un registro custom com'e' ora ($DFF000 + off) */     /* l'indirizzo di ritorno dell'ultima chiamata */
const uint32_t *amiga_hw_marchi_quadro(void);
int      amiga_hw_riga_di(uint32_t a);          /* la riga mostrata che comincia a quell'indirizzo, -1 */  /* AMIGA_LARGHEZZA per riga, NULL se spenti */
void     amiga_hw_pot(int x, int y);           /* joystick analogico: POT1DAT, 0-255 */
int      amiga_hw_audio(int16_t **campioni);   /* campioni stereo a 48 kHz del quadro, poi azzera */

/* registri e periferiche */
uint8_t  amiga_hw_read8(uint32_t addr);
uint16_t amiga_hw_read16(uint32_t addr);
void     amiga_hw_write8(uint32_t addr, uint8_t val);
void     amiga_hw_write16(uint32_t addr, uint16_t val);

/* interrupt in attesa e abilitati: livello 1-7, 0 = nessuno */
int      amiga_hw_livello_interrupt(void);

/* fine quadro: copper + bitplane nel framebuffer, tastiera, VBlank */
void     amiga_hw_fine_quadro(void);
const uint32_t *amiga_hw_framebuffer(void);
extern uint64_t g_amiga_cambi_schermo;     /* i quadri veri del gioco */
/* righe usate dal gioco, dall'alto del framebuffer: la finestra video
 * (DIWSTOP - DIWSTRT); sotto e' sempre nero */
int      amiga_hw_altezza_visibile(void);
int      amiga_hw_larghezza_visibile(void);      /* idem per le colonne */

/* ingressi dall'host */
void     amiga_hw_tasto(uint8_t codice_raw, int rilasciato);
void     amiga_hw_joystick(int su, int giu, int sx, int dx, int fuoco);
void     amiga_hw_mouse(int dx, int dy, int sinistro, int destro);   /* porta 0 */

/* zool_zoom.h — zoom out: more level around the picture drawn by the game (all versions). */
#ifndef ZOOL_ZOOM_H
#define ZOOL_ZOOM_H
#include <stdint.h>

/* game/zool_zoom.c */
int  zool_zoom_attivo(void);                 /* zoomed, in a level (not the bonus) */
void zool_zoom_foto_oggetti(int mezzo);      /* objects about to be drawn (mezzo: the 50 fps in-between frame) */
void zool_zoom_componi(int mezzo);           /* after the frame has been drawn */
void zool_zoom_scambio(void);                /* the game swaps its buffers: the camera on screen from now on */
void zool_zoom_azzera(void);                 /* a level starts: the whole view has to be populated */
void zool_zoom_nascite(void);                /* once per game loop: wake the enemies entering the view */
int  zool_zoom_aggancio(uint32_t pc);        /* 1 = the game routine at pc is replaced */

/* game/zool_spec.c */
int  zool_schermo_di_gioco(void);
int  zool_mappa_colonne(void);
uint32_t zool_buffer(int i);                 /* the level's buffers, in the current format */
void zool_tabella_riscrivi(void);            /* the constants of the current format */
void zool_chiama(uint32_t addr);             /* call a game routine, registers and flags preserved */
#endif

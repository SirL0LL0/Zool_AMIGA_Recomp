/* amiga_ingressi.h - tastiera e joypad del PC verso joystick, mouse e tasti
 * dell'Amiga, secondo le associazioni scelte nel launcher. */
#ifndef AMIGA_INGRESSI_H
#define AMIGA_INGRESSI_H

#include <SDL.h>

/* stesso ordine dei pulsanti del launcher (game/f1gp_profilo.h).  I primi cinque sono il
 * joystick: su gas, giu' freno, destra e sinistra lo sterzo, fuoco la marcia. */
enum {
    AZ_SU, AZ_GIU, AZ_SINISTRA, AZ_DESTRA, AZ_FUOCO,
    AZ_MOUSE_SX, AZ_MOUSE_DX,
    /* i comandi del supplemento tecnico Amiga, pagine 4 e 5 */
    AZ_PAUSA, AZ_SEGNALE_BOX, AZ_ESC, AZ_TORNA_BOX, AZ_DETTAGLIO, AZ_ALT, AZ_NOME, AZ_REPLAY,
    AZ_VISTA_PISTA, AZ_VISTA_ABITACOLO, AZ_AUTO_DAVANTI, AZ_AUTO_DIETRO, AZ_TUA_AUTO,
    AZ_INSEGUIMENTO, AZ_INSEGUIMENTO_INV, AZ_ALTRI_REPLAY,
    AZ_NUMERO
};

typedef struct {
    int tasto[AZ_NUMERO];    /* scancode SDL, 0 = nessuno */
    int pad[AZ_NUMERO];      /* codifica RECOMP_LAUNCHER_PAD_*, 0 = nessuno */
} amiga_associazioni_t;

typedef struct {
    int su, giu, sx, dx, fuoco;     /* joystick in porta 2 */
    int mouse_sx, mouse_dx;         /* pulsanti tenuti giu' da tasti o pad */
    int mdx, mdy;                   /* movimento del puntatore dallo stick, in pixel Amiga */
    int pot_x, pot_y;               /* joystick analogico, 0-255, 128 al centro */
} amiga_stato_ingressi_t;

void amiga_ingressi_default(amiga_associazioni_t *a);
void amiga_ingressi_imposta(const amiga_associazioni_t *a);
/* la zona morta delle levette, in percento */
void amiga_ingressi_zona(int percento);
/* 1 se l'evento e' stato usato (tasto associato, joypad): non va oltre */
int  amiga_ingressi_evento(const SDL_Event *ev);
/* stato del quadro; i tasti Amiga associati (Spazio, Invio...) vengono
 * inviati alla tastiera emulata quando cambiano */
void amiga_ingressi_quadro(amiga_stato_ingressi_t *st, int sensibilita);
/* il gioco usa il joystick analogico: la levetta non vale anche come joystick digitale */
extern int g_amiga_pad_analogico;
/* c'e' un menu aperto: Spazio serve anche per scrivere */
extern int g_amiga_nel_menu;

#endif

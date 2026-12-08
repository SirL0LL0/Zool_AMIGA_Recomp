/* amiga_ingressi.c - tastiera e joypad del PC verso l'Amiga.
 *
 * Ogni azione (amiga_ingressi.h) ha un tasto e un pulsante/asse del joypad,
 * scelti nella pagina Controller del launcher. I tasti associati non arrivano
 * alla tastiera Amiga come tali (le frecce non diventano anche i tasti cursore);
 * quelli liberi si', e cosi' i tasti di guida del gioco (A, Z, virgola, punto, Spazio),
 * che servono anche per scrivere nei menu. Lo stick analogico sinistro muove sempre il puntatore
 * e vale anche come joystick digitale; con "Use Analog Joystick" del gioco e' il joystick analogico:
 * levetta sinistra per lo sterzo, grilletto destro gas, sinistro freno (o levetta su e giu'),
 * il pulsante di fuoco per cambiare marcia.  Il gioco allora non guarda piu' le direzioni del
 * joystick digitale (destra e sinistra sono il cambio): tasti e croce diventano i valori analogici. */
#include <string.h>
#include "amiga_ingressi.h"
#include "amiga_hw.h"

/* codifica dei pulsanti del joypad come recomp_launcher.h */
#define PAD_BOTTONE(c)        (1 + (c))
#define PAD_E_BOTTONE(v)      ((v) > 0 && (v) < 100)
#define PAD_E_ASSE(v)         ((v) >= 100 && (v) < 1000)
#define PAD_CODICE_BOTTONE(v) ((v) - 1)
#define PAD_CODICE_ASSE(v)    (((v) - 100) / 2)
#define PAD_ASSE_POSITIVO(v)  (((v) - 100) & 1)

static amiga_associazioni_t s_ass;
static SDL_GameController *s_pad[4];
static int s_tasto_giu[AZ_NUMERO];
static int s_era_giu[AZ_NUMERO];
static int s_resto_x, s_resto_y;
int g_amiga_pad_analogico;
int g_amiga_nel_menu;
static int s_zona;

/* -32768..32767 -> 0..255 */
static int a_pot(long v) {
    long p = 128 + v / 256;
    return p < 0 ? 0 : p > 255 ? 255 : (int)p;
}

/* codici tastiera Amiga per le azioni che sono tasti */
static const int s_codice_amiga[AZ_NUMERO] = {
    [AZ_PAUSA] = 0x40,                  /* il gioco e' sempre in modo joystick: la sua pausa e' Spazio */
    [AZ_SEGNALE_BOX] = 0x44, [AZ_ESC] = 0x45, [AZ_TORNA_BOX] = 0x10,
    [AZ_DETTAGLIO] = 0x22, [AZ_ALT] = 0x64, [AZ_NOME] = 0x36, [AZ_REPLAY] = 0x13,
    [AZ_VISTA_PISTA] = 0x4F, [AZ_VISTA_ABITACOLO] = 0x4E, [AZ_AUTO_DAVANTI] = 0x4C, [AZ_AUTO_DIETRO] = 0x4D,
    /* Home, Help, Undo e Insert del manuale: sull'Amiga 7 del tastierino, Help, Del e 0 del tastierino */
    [AZ_TUA_AUTO] = 0x3D, [AZ_INSEGUIMENTO] = 0x5F, [AZ_INSEGUIMENTO_INV] = 0x46, [AZ_ALTRI_REPLAY] = 0x0F,
};

/* I tasti di guida del gioco: vanno al joystick e anche alla tastiera Amiga.  Spazio no, in gara col
 * joystick: li' e' il tasto di pausa del gioco, e cambiare marcia metterebbe in pausa. */
static int tasto_del_gioco(int scancode, int giu) {
    if (scancode == SDL_SCANCODE_SPACE) return !giu || g_amiga_nel_menu;
    return scancode == SDL_SCANCODE_A || scancode == SDL_SCANCODE_Z || scancode == SDL_SCANCODE_COMMA ||
           scancode == SDL_SCANCODE_PERIOD;
}

void amiga_ingressi_default(amiga_associazioni_t *a) {
    /* i tasti del manuale; il PC non ha Help e Undo: Fine e Pag giu' */
    static const int tasti[AZ_NUMERO] = {
        SDL_SCANCODE_A, SDL_SCANCODE_Z, SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD, SDL_SCANCODE_SPACE, 0, 0,
        SDL_SCANCODE_P, SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_Q,
        SDL_SCANCODE_D, SDL_SCANCODE_LALT, SDL_SCANCODE_N, SDL_SCANCODE_R,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_HOME,
        SDL_SCANCODE_END, SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_INSERT,
    };
    static const int pad[AZ_NUMERO] = {
        [AZ_SU] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_DPAD_UP), [AZ_GIU] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_DPAD_DOWN),
        [AZ_SINISTRA] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_DPAD_LEFT), [AZ_DESTRA] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_DPAD_RIGHT),
        [AZ_FUOCO] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_A),                /* la marcia */
        [AZ_MOUSE_SX] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER), /* clic sinistro, col puntatore sullo stick */
        [AZ_MOUSE_DX] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_B),
        [AZ_PAUSA] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_X),
        [AZ_SEGNALE_BOX] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_Y),
        [AZ_ESC] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_BACK),
        [AZ_VISTA_ABITACOLO] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_RIGHTSTICK),
        [AZ_INSEGUIMENTO] = PAD_BOTTONE(SDL_CONTROLLER_BUTTON_LEFTSHOULDER),
    };
    memcpy(a->tasto, tasti, sizeof tasti);
    memcpy(a->pad, pad, sizeof pad);
}

void amiga_ingressi_imposta(const amiga_associazioni_t *a) { s_ass = *a; }
void amiga_ingressi_zona(int percento) { s_zona = percento; }

/* la levetta oltre la zona morta, riportata su tutta la scala */
static int fuori_zona(int v) {
    int z = s_zona * 32767 / 100, a = v < 0 ? -v : v;
    if (a > 32767) a = 32767;
    if (a <= z) return 0;
    a = (int)((long)(a - z) * 32767 / (32767 - z));
    return v < 0 ? -a : a;
}

static void apri_pad(int indice) {
    if (!SDL_IsGameController(indice)) return;
    for (int i = 0; i < 4; i++)
        if (!s_pad[i]) { s_pad[i] = SDL_GameControllerOpen(indice); return; }
}

int amiga_ingressi_evento(const SDL_Event *ev) {
    switch (ev->type) {
    case SDL_CONTROLLERDEVICEADDED:
        apri_pad(ev->cdevice.which);
        return 1;
    case SDL_CONTROLLERDEVICEREMOVED:
        for (int i = 0; i < 4; i++)
            if (s_pad[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_pad[i])) == ev->cdevice.which) {
                SDL_GameControllerClose(s_pad[i]);
                s_pad[i] = NULL;
            }
        return 1;
    case SDL_KEYDOWN: case SDL_KEYUP: {
        int usato = 0;
        for (int i = 0; i < AZ_NUMERO; i++)
            if (s_ass.tasto[i] && s_ass.tasto[i] == (int)ev->key.keysym.scancode) {
                s_tasto_giu[i] = ev->type == SDL_KEYDOWN;
                if (!tasto_del_gioco(ev->key.keysym.scancode, ev->type == SDL_KEYDOWN)) usato = 1;
            }
        return usato;
    }
    }
    return 0;
}

static int pad_attivo(int v) {
    for (int i = 0; i < 4; i++) {
        if (!s_pad[i]) continue;
        if (PAD_E_BOTTONE(v) && SDL_GameControllerGetButton(s_pad[i], (SDL_GameControllerButton)PAD_CODICE_BOTTONE(v)))
            return 1;
        if (PAD_E_ASSE(v)) {
            int x = SDL_GameControllerGetAxis(s_pad[i], (SDL_GameControllerAxis)PAD_CODICE_ASSE(v));
            if (PAD_ASSE_POSITIVO(v) ? x > 16000 : x < -16000) return 1;
        }
    }
    return 0;
}

void amiga_ingressi_quadro(amiga_stato_ingressi_t *st, int sensibilita) {
    int giu[AZ_NUMERO];
    for (int i = 0; i < AZ_NUMERO; i++) {
        giu[i] = s_tasto_giu[i] || (s_ass.pad[i] && pad_attivo(s_ass.pad[i]));
        if (s_codice_amiga[i] && giu[i] != s_era_giu[i])
            amiga_hw_tasto((uint8_t)s_codice_amiga[i], !giu[i]);
        s_era_giu[i] = giu[i];
    }
    st->su = giu[AZ_SU]; st->giu = giu[AZ_GIU]; st->sx = giu[AZ_SINISTRA]; st->dx = giu[AZ_DESTRA];
    st->fuoco = giu[AZ_FUOCO];
    st->mouse_sx = giu[AZ_MOUSE_SX]; st->mouse_dx = giu[AZ_MOUSE_DX];
    /* stick sinistro -> puntatore: oltre la zona morta, fino a ~6 pixel per quadro
     * a sensibilita' 100 (risposta quadratica, per la precisione nei menu) */
    st->mdx = st->mdy = 0;
    st->pot_x = st->pot_y = 128;
    for (int i = 0; i < 4; i++) {
        if (!s_pad[i]) continue;
        int ax = fuori_zona(SDL_GameControllerGetAxis(s_pad[i], SDL_CONTROLLER_AXIS_LEFTX));
        int ay = fuori_zona(SDL_GameControllerGetAxis(s_pad[i], SDL_CONTROLLER_AXIS_LEFTY));
        int gas = SDL_GameControllerGetAxis(s_pad[i], SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        int freno = SDL_GameControllerGetAxis(s_pad[i], SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        st->pot_x = a_pot(ax);
        st->pot_y = a_pot((long)gas - freno - ay);
        if (!g_amiga_pad_analogico) {
            if (ay < -16000) st->su = 1;
            if (ay > 16000) st->giu = 1;
            if (ax < -16000) st->sx = 1;
            if (ax > 16000) st->dx = 1;
        }
        long vx = 0, vy = 0;
        vx = (long)ax * (ax < 0 ? -ax : ax) / 32767;
        vy = (long)ay * (ay < 0 ? -ay : ay) / 32767;
        /* unita': 1/100 di pixel per punto di sensibilita' */
        s_resto_x += (int)(vx * 6 * sensibilita / 32767);
        s_resto_y += (int)(vy * 6 * sensibilita / 32767);
        st->mdx += s_resto_x / 100; s_resto_x %= 100;
        st->mdy += s_resto_y / 100; s_resto_y %= 100;
        break;                                   /* il primo joypad muove il puntatore */
    }
    if (g_amiga_pad_analogico) {
        if (st->su) st->pot_y = 255;
        if (st->giu) st->pot_y = 0;
        if (st->sx) st->pot_x = 0;
        if (st->dx) st->pot_x = 255;
        /* i pulsanti del joystick analogico il gioco li legge su JOY1DAT (destra e sinistra) */
        st->su = st->giu = st->sx = 0;
        st->dx = st->fuoco;
    }
}

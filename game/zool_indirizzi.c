/* zool_indirizzi.c — le variabili del gioco per versione (zool_indirizzi.h) */
#include <string.h>
#include "amiga_codice.h"
#include "zool_indirizzi.h"

static const zool_indirizzi_t s_aga = {
    .lista_gioco = 0xC334, .energia = 0x1E770, .vite = 0x223D4, .tempo = 0x1586, .mondo = 0x14F7, .area = 0x14F3,
    .area_finita = 0x21248, .aggancio_mondo = 0x6CAE, .aria = 0x1E49D, .parete = 0x1E4DC, .fotogramma = 0x67AC,
    .verso_destra = 0x1E486, .dir_sx = 0x10E2, .dir_dx = 0x10E3, .salto_parete = 0xF3E0,
    .x = 0x1508, .x2 = 0x1A2E, .y = 0x150A, .y2 = 0x1A30, .brano = 0x14FC, .tabella_brani = 0x8778,
    .lista_oggetti = 0x1B8C, .buf_mostrato = 0x1A42, .buf_nascosto = 0x1A3E,
    .disegna_oggetti = 0xBA1C, .cancella_oggetti = 0xBA94, .attesa = 0x6DB0, .dopo_attesa = 0x6DB6,
    .mezzo_w_dst = 0x151C, .mezzo_w_src = 0x1520, .mezzo_b_dst = 0x151A, .mezzo_b_src = 0x151E,
    .mezzo_l_dst = 0x1522, .mezzo_l_src = 0x1526, .mezzo_x_src = 0x152A, .mezzo_y_src = 0x152C,
    .salto_su = 0x10E0,
    .record_attesa = 0xE57C, .record_dopo = 0xE58A, .record_tabella = 0x394A, .record_fatto = 0xE5F6,
    .frenata = 0x1C1F4, .velocita = 0x1E474, .inerzia_off = 0x9D3C,
};
static const zool_indirizzi_t s_ecs = {
    .lista_gioco = 0xC17E, .energia = 0x1EF8E, .vite = 0x22B9A, .tempo = 0x14FE, .mondo = 0x1481, .area = 0x147D,
    .area_finita = 0x21A0E, .aggancio_mondo = 0x73F4, .aria = 0x1ECC1, .parete = 0x1ED00, .fotogramma = 0x6EA0,
    .verso_destra = 0x1ECAA, .dir_sx = 0x1C82, .dir_dx = 0x1C83, .salto_parete = 0xF9C8,
    .x = 0x1492, .x2 = 0x2124, .y = 0x1494, .y2 = 0x2126, .brano = 0x1486, .tabella_brani = 0x8AA4,
    /* il ciclo ($74EE-$78C4) aspetta a $74EE e a $7846, scambia i buffer a $7850: il quadro di mezzo (il
     * VBlank usa i valori salvati a $7556) e' quello in cui il gioco aspetta a $74EE, coi buffer gia'
     * scambiati.  x2/y2 del mezzo passo li copia game/zool_ecs.c ($75A6) oltre il primo mega */
    .lista_oggetti = 0x2280, .buf_mostrato = 0x2136, .buf_nascosto = 0x2132,
    .disegna_oggetti = 0xB80A, .cancella_oggetti = 0xB882, .attesa = 0x74EE, .dopo_attesa = 0x74F4,
    .mezzo_w_dst = 0x149C, .mezzo_w_src = 0x14A0, .mezzo_b_dst = 0x149A, .mezzo_b_src = 0x149E,
    .mezzo_l_dst = 0x14A2, .mezzo_l_src = 0x14A6, .mezzo_x_src = 0x1FFF00, .mezzo_y_src = 0x1FFF02,
    .senza_scambio = 1,
    .salto_su = 0x1C80,
    .record_attesa = 0xEE14, .record_dopo = 0xEE22, .record_tabella = 0x403E, .record_fatto = 0xEE8E,
    .frenata = 0x1C458, .velocita = 0x1EC98, .inerzia_off = 0x9B90,
};
static const zool_indirizzi_t s_cd32 = {
    .lista_gioco = 0x2C1A6, .energia = 0x3F3A4, .vite = 0x43560, .tempo = 0x204E4, .mondo = 0x20451, .area = 0x2044D,
    .area_finita = 0x423D8, .aggancio_mondo = 0x25D7C, .aria = 0x3F0E1, .parete = 0x3F120, .fotogramma = 0x25B0C, .verso_destra = 0x3F0CA,
    .x = 0x20466, .x2 = 0x209BC, .y = 0x20468, .y2 = 0x209BE, .brano = 0x20456, .tabella_brani = 0x283AA,
    .lista_oggetti = 0x20B1A, .buf_mostrato = 0x209D0, .buf_nascosto = 0x209CC,
    .disegna_oggetti = 0x2B7E4, .cancella_oggetti = 0x2B864, .attesa = 0x25F48, .dopo_attesa = 0x25F4E,
    .mezzo_w_dst = 0x2047A, .mezzo_w_src = 0x2047E, .mezzo_b_dst = 0x20478, .mezzo_b_src = 0x2047C,
    .mezzo_l_dst = 0x20480, .mezzo_l_src = 0x20484, .mezzo_x_src = 0x20488, .mezzo_y_src = 0x2048A,
    .record_attesa = 0x2E894, .record_dopo = 0x2E8A0,
    .salto_su = 0x204F0,                     /* il pulsante rosso, letto dal salto da terra a $30328 */
    .frenata = 0x3C972, .velocita = 0x3F0B8, .inerzia_off = 0x2995E,
};

/* CD32 NTSC (USA): gli stessi del CD europeo, tradotti con tools/mappa_build.py (lo scambio dei buffer e' alla fine
 * del ciclo, $263EC, come nell'ECS: nel quadro di mezzo e' gia' fatto; la lista del gioco comincia dalla riga $10) */
static const zool_indirizzi_t s_cd32us = {
    .lista_gioco = 0x2C1CE, .energia = 0x3F3E0, .vite = 0x4359C, .tempo = 0x204E4, .mondo = 0x20451, .area = 0x2044D,
    .area_finita = 0x42414, .aggancio_mondo = 0x25D68, .aria = 0x3F11D, .parete = 0x3F15C, .fotogramma = 0x25AF8, .verso_destra = 0x3F106,
    .x = 0x20466, .x2 = 0x209BC, .y = 0x20468, .y2 = 0x209BE, .brano = 0x20456, .tabella_brani = 0x283C4,
    .lista_oggetti = 0x20B1A, .buf_mostrato = 0x209D0, .buf_nascosto = 0x209CC,
    .disegna_oggetti = 0x2B81E, .cancella_oggetti = 0x2B89E, .attesa = 0x25F34, .dopo_attesa = 0x25F3A,
    .mezzo_w_dst = 0x2047A, .mezzo_w_src = 0x2047E, .mezzo_b_dst = 0x20478, .mezzo_b_src = 0x2047C,
    .mezzo_l_dst = 0x20480, .mezzo_l_src = 0x20484, .mezzo_x_src = 0x20488, .mezzo_y_src = 0x2048A,
    .record_attesa = 0x2E8BC, .record_dopo = 0x2E8C8,
    .senza_scambio = 1,
    .salto_su = 0x204F0,                     /* il pulsante rosso, letto dal salto da terra a $30350 */
    .frenata = 0x3C9AE, .velocita = 0x3F0F4, .inerzia_off = 0x2997A,
};

const zool_indirizzi_t *zool_ind(void) {
    if (g_amiga_codice && !strcmp(g_amiga_codice->nome, "ecs")) return &s_ecs;
    if (g_amiga_codice && !strcmp(g_amiga_codice->nome, "cd32")) return &s_cd32;
    if (g_amiga_codice && !strcmp(g_amiga_codice->nome, "cd32us")) return &s_cd32us;
    return &s_aga;
}

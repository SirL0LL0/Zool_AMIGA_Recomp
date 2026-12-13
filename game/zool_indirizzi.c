/* zool_indirizzi.c — le variabili del gioco per versione (zool_indirizzi.h) */
#include <string.h>
#include "amiga_codice.h"
#include "zool_indirizzi.h"

static const zool_indirizzi_t s_aga = {
    .lista_gioco = 0xC334, .energia = 0x1E770, .vite = 0x223D4, .tempo = 0x1586, .mondo = 0x14F7, .area = 0x14F3,
    .area_finita = 0x21248, .aggancio_mondo = 0x6CAE, .aria = 0x1E49D, .parete = 0x1E4DC, .fotogramma = 0x67AC,
    .x = 0x1508, .x2 = 0x1A2E, .y = 0x150A, .y2 = 0x1A30, .brano = 0x14FC, .tabella_brani = 0x8778,
    .lista_oggetti = 0x1B8C, .buf_mostrato = 0x1A42, .buf_nascosto = 0x1A3E,
    .disegna_oggetti = 0xBA1C, .cancella_oggetti = 0xBA94, .attesa = 0x6DB0, .dopo_attesa = 0x6DB6,
    .mezzo_w_dst = 0x151C, .mezzo_w_src = 0x1520, .mezzo_b_dst = 0x151A, .mezzo_b_src = 0x151E,
    .mezzo_l_dst = 0x1522, .mezzo_l_src = 0x1526, .mezzo_x_src = 0x152A, .mezzo_y_src = 0x152C,
    .salto_su = 0x10E0,
    .record_attesa = 0xE57C, .record_dopo = 0xE58A, .record_tabella = 0x394A, .record_fatto = 0xE5F6,
};
static const zool_indirizzi_t s_ecs = {
    .lista_gioco = 0xC14C, .energia = 0x1EF5C, .vite = 0x22B68, .tempo = 0x14E8, .mondo = 0x146B, .area = 0x1467,
    .area_finita = 0x219DC, .aggancio_mondo = 0x73C2, .aria = 0x1EC8F, .parete = 0x1ECCE, .fotogramma = 0x6E8A,
    .x = 0x147C, .x2 = 0x210E, .y = 0x147E, .y2 = 0x2110, .brano = 0x1470, .tabella_brani = 0x8A72,
    /* il ciclo ($74BC-$7892) aspetta a $74BC e a $7814, scambia i buffer a $781E: il quadro di mezzo (il
     * VBlank usa i valori salvati a $7524) e' quello in cui il gioco aspetta a $74BC, coi buffer gia'
     * scambiati.  x2/y2 del mezzo passo li copia game/zool_ecs.c ($7574) oltre il primo mega */
    .lista_oggetti = 0x226A, .buf_mostrato = 0x2120, .buf_nascosto = 0x211C,
    .disegna_oggetti = 0xB7D8, .cancella_oggetti = 0xB850, .attesa = 0x74BC, .dopo_attesa = 0x74C2,
    .mezzo_w_dst = 0x1486, .mezzo_w_src = 0x148A, .mezzo_b_dst = 0x1484, .mezzo_b_src = 0x1488,
    .mezzo_l_dst = 0x148C, .mezzo_l_src = 0x1490, .mezzo_x_src = 0x1FFF00, .mezzo_y_src = 0x1FFF02,
    .senza_scambio = 1,
    .salto_su = 0x1C6A,
    .record_attesa = 0xEDE2, .record_dopo = 0xEDF0, .record_tabella = 0x4028, .record_fatto = 0xEE5C,
};
static const zool_indirizzi_t s_cd32 = {
    .lista_gioco = 0x2C1A6, .energia = 0x3F3A4, .vite = 0x43560, .tempo = 0x204E4, .mondo = 0x20451, .area = 0x2044D,
    .area_finita = 0x423D8, .aggancio_mondo = 0x25D7C, .aria = 0x3F0E1, .parete = 0x3F120, .fotogramma = 0x25B0C,
    .x = 0x20466, .x2 = 0x209BC, .y = 0x20468, .y2 = 0x209BE, .brano = 0x20456, .tabella_brani = 0x283AA,
    .lista_oggetti = 0x20B1A, .buf_mostrato = 0x209D0, .buf_nascosto = 0x209CC,
    .disegna_oggetti = 0x2B7E4, .cancella_oggetti = 0x2B864, .attesa = 0x25F48, .dopo_attesa = 0x25F4E,
    .mezzo_w_dst = 0x2047A, .mezzo_w_src = 0x2047E, .mezzo_b_dst = 0x20478, .mezzo_b_src = 0x2047C,
    .mezzo_l_dst = 0x20480, .mezzo_l_src = 0x20484, .mezzo_x_src = 0x20488, .mezzo_y_src = 0x2048A,
    .record_attesa = 0x2E894, .record_dopo = 0x2E8A0,
    .salto_su = 0x204F0,                     /* il pulsante rosso, letto dal salto da terra a $30328 */
};

const zool_indirizzi_t *zool_ind(void) {
    if (g_amiga_codice && !strcmp(g_amiga_codice->nome, "ecs")) return &s_ecs;
    if (g_amiga_codice && !strcmp(g_amiga_codice->nome, "cd32")) return &s_cd32;
    return &s_aga;
}

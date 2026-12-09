/* salti_calcolati.h - i `jmp base(pc,dn.w)` a passo fisso che il generatore non
 * riconosce da solo: ogni voce dice la base e il passo, e le 16 destinazioni
 * diventano uno `switch` dentro la stessa funzione C.  CMake inserisce le chiamate
 * in una copia di code_generator.c (vedi amigarecomp/recompiler/CMakeLists.txt).
 * In Zool per ora nessuno (era il rasterizzatore di F1GP).
 */
#ifndef SALTI_CALCOLATI_H
#define SALTI_CALCOLATI_H

#include <stdint.h>
#include <stdio.h>
#include "m68k_decoder.h"

#define SALTI_CALCOLATI_DESTINAZIONI 16

static uint32_t salto_calcolato_passo(uint32_t base) {
    static const struct { uint32_t base, passo; } salti[] = {
        { 0xFFFFFFFFu, 0 },        /* nessuno */
    };
    for (unsigned i = 0; i < sizeof salti / sizeof salti[0]; i++)
        if (salti[i].base == base) return salti[i].passo;
    return 0;
}

/* Immediati riscritti dal gioco (codice automodificante): per le istruzioni che leggono un
 * operando sorgente `#imm` (divu, mulu, adda, movea, move...) a questi indirizzi il C
 * generato legge l'immediato dalla memoria a ogni esecuzione, invece della costante.
 * Zool: la larghezza della mappa (scritta da $E930-$E96C all'avvio del livello) e altri. */
static int immediato_variabile(uint32_t pc) {
    static const uint32_t siti[] = {
        0x006CF4u,   /* divu.w #W,D0   (W = larghezza della mappa, $E930) */
        0x01ABF2u,   /* divu.w #W,D0   ($E940) */
        0x01B044u,   /* mulu.w #W/2,D2 ($E946) */
        0x01B082u,   /* mulu.w #W/2,D0 ($E94C) */
        0x01CC72u,   /* mulu.w #W,D2   ($E96C) */
        0x00F9C8u,   /* adda.l #W/2*12,A4 ($E92A) */
        0x01C67Eu,   /* adda.l #W*21,A6 ($E958) */
        0x005B2Cu,   /* adda.w #n,A3   ($CF9E) */
        0x01B5E8u,   /* movea.l #tabella,A0 ($1C298, $1C2AC) */
        0x00BC62u,   /* move.w #n,BLTSIZE ($BBB0) */
        /* schermo largo (16:9 a scelta mentre si gioca): le costanti della larghezza delle righe,
         * scritte da game/zool_spec.c (tabella LARGO) quando si cambia schermo */
        0x01C75Cu, 0x01C878u, 0x01C9CAu, 0x00B7AAu, 0x00B7C4u, 0x00B7DCu,   /* mulu.w #$B0 */
        0x01C9DEu, 0x01C9F0u, 0x01CA02u, 0x01CC24u, 0x01CC30u, 0x01CC3Cu,   /* addi.l: piani */
        0x01C776u, 0x01C89Eu,                                               /* BLTDMOD dei tile */
        0x00B6B4u, 0x00B5BCu, 0x00B5C4u, 0x00B5F2u, 0x00B5FAu, 0x00B682u, 0x00B68Au,
        0x00B63Au, 0x00B644u, 0x00B654u, 0x00B65Eu,                         /* ritaglio */
        0x00BAE2u, 0x00BAF0u, 0x00B814u, 0x00B9D8u,                         /* oggetti */
        0x01206Eu, 0x012076u, 0x012084u, 0x01208Cu,                         /* attivazione */
    };
    for (unsigned i = 0; i < sizeof siti / sizeof siti[0]; i++)
        if (siti[i] == pc) return 1;
    return 0;
}

/* L'immediato di addi/subi/cmpi (sempre la prima parola di estensione) come espressione C:
 * la costante, o la lettura dalla memoria per i siti di immediato_variabile */
static const char *immediato_c(uint32_t pc, M68KSize sz, uint32_t imm) {
    static char b[64];
    if (!immediato_variabile(pc)) snprintf(b, sizeof b, "0x%Xu", imm);
    else if (sz == M68K_SIZE_L) snprintf(b, sizeof b, "m68k_read32(0x%08Xu)", pc + 2);
    else if (sz == M68K_SIZE_B) snprintf(b, sizeof b, "(m68k_read16(0x%08Xu) & 0xFFu)", pc + 2);
    else snprintf(b, sizeof b, "m68k_read16(0x%08Xu)", pc + 2);
    return b;
}

#endif

/* salti_calcolati.h - i `jmp base(pc,dn.w)` a passo fisso che il generatore non
 * riconosce da solo: ogni voce dice la base e il passo, e le 16 destinazioni
 * diventano uno `switch` dentro la stessa funzione C.  CMake inserisce le chiamate
 * in una copia di code_generator.c (vedi amigarecomp/recompiler/CMakeLists.txt).
 * In Zool per ora nessuno (era il rasterizzatore di F1GP).
 */
#ifndef SALTI_CALCOLATI_H
#define SALTI_CALCOLATI_H

#include <stdint.h>

#define SALTI_CALCOLATI_DESTINAZIONI 16

static uint32_t salto_calcolato_passo(uint32_t base) {
    static const struct { uint32_t base, passo; } salti[] = {
        { 0xFFFFFFFFu, 0 },        /* nessuno */
    };
    for (unsigned i = 0; i < sizeof salti / sizeof salti[0]; i++)
        if (salti[i].base == base) return salti[i].passo;
    return 0;
}

#endif

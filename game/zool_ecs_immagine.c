/* zool_ecs_immagine.c — la memoria della versione ECS ("Zool 1 (Gremlin) A.adf") al salto a $800, ricostruita
 * da cio' che fanno bootblock e caricatore (documentazione/analisi.md, "Altre versioni").
 *
 * Il bootblock legge con trackdisk tre pezzi di un eseguibile compresso a $50000 ($1600 da $200, $1800 da $3000,
 * $600 da $DB000) e salta al decompressore ($50024), che scompatta in $40000 un'intro e mette a $C0 il salto.
 * L'intro (saltata qui) alla fine copia $403B8-$4064C a $800 e $4064C-$41E4C a $70000, il caricatore, che:
 * azzera $60000-$6FF03, legge le tracce $5B-$5E a $52000 e $91 a $40000, le scompatta ($7051C), legge 44
 * tracce da $5F a $1000, le scompatta e salta a $800.  Qui si leggono le tracce dall'ADF e si fanno girare
 * con Musashi solo i due decompressori (codice senza hardware, salvo un colore di sfondo).
 *
 * Usa m68k_read/write_memory_* dell'ospite (nell'eseguibile quelli dell'interprete, su g_amiga_mem): la
 * memoria va preparata in g_amiga_mem prima di chiamare.
 * L'immagine e' quella del salto a $1002: con i ritocchi che $800 fa al gioco. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "m68k.h"

#define ECS_ADF        901120u
#define ECS_TRACCIA    0x1800u
#define ECS_SENTINELLA 0xF0000u      /* il ritorno dei decompressori: bra.s * */
#define ECS_PILA       0xEFF00u

extern uint8_t *g_amiga_mem;

static void copia(uint32_t a, const uint8_t *da, uint32_t n) { memcpy(g_amiga_mem + a, da, n); }

/* esegue da pc finche' il PC non arriva a fine (al massimo `massimo` istruzioni circa): 1 = arrivato */
static int esegui_fino(uint32_t pc, uint32_t fine, long massimo) {
    m68k_set_reg(M68K_REG_PC, pc);
    for (long fatto = 0; fatto < massimo; fatto += 20000) {
        m68k_execute(20000 * 4);
        if (m68k_get_reg(NULL, M68K_REG_PC) == fine) return 1;
    }
    return 0;
}

/* il decompressore del caricatore: A0 = A1 = dati */
static int scompatta(uint32_t a) {
    m68k_set_reg(M68K_REG_A0, a);
    m68k_set_reg(M68K_REG_A1, a);
    m68k_set_reg(M68K_REG_SP, ECS_PILA - 4);
    m68k_write_memory_32(ECS_PILA - 4, ECS_SENTINELLA);
    return esegui_fino(0x7051C, ECS_SENTINELLA, 200000000L);
}

static void tracce(const uint8_t *adf, uint32_t prima, uint32_t n, uint32_t a) {
    for (uint32_t t = 0; t < n; t++) copia(a + t * ECS_TRACCIA, adf + (prima + t) * ECS_TRACCIA, ECS_TRACCIA);
}

/* adf: il disco A (901120 byte); g_amiga_mem: almeno 1 MB, azzerato.  1 = fatto */
int zool_ecs_immagine(const uint8_t *adf, size_t n, char *errore, size_t n_errore) {
    if (n != ECS_ADF) { snprintf(errore, n_errore, "l'ADF ECS deve avere %u byte", ECS_ADF); return 0; }
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    m68k_set_reg(M68K_REG_SR, 0x2700);
    m68k_write_memory_16(ECS_SENTINELLA, 0x60FE);
    /* il bootblock */
    copia(0x50000, adf + 0x200, 0x1600);
    copia(0x51600, adf + 0x3000, 0x1800);
    copia(0x52E00, adf + 0xDB000, 0x600);
    m68k_set_reg(M68K_REG_SP, ECS_PILA);
    m68k_write_memory_16(0x500CE, 0x60FE);   /* al posto di jmp $C0 (che va all'intro): ci si ferma li' */
    if (!esegui_fino(0x50024, 0x500CE, 50000000L)) {
        snprintf(errore, n_errore, "ECS: il primo decompressore non finisce");
        return 0;
    }
    /* la fine dell'intro: i caricatori */
    memmove(g_amiga_mem + 0x800, g_amiga_mem + 0x403B8, 0x4064C - 0x403B8);
    memmove(g_amiga_mem + 0x70000, g_amiga_mem + 0x4064C, 0x41E4C - 0x4064C);
    /* il caricatore a $70000 */
    memset(g_amiga_mem + 0x60000, 0, 0x3FC1u * 4u);
    tracce(adf, 0x5B, 4, 0x52000);
    tracce(adf, 0x91, 1, 0x40000);
    if (!scompatta(0x52000) || !scompatta(0x40000)) {
        snprintf(errore, n_errore, "ECS: il decompressore non finisce ($52000/$40000)");
        return 0;
    }
    tracce(adf, 0x5F, 44, 0x1000);
    if (!scompatta(0x1000)) {
        snprintf(errore, n_errore, "ECS: il decompressore non finisce ($1000)");
        return 0;
    }
    /* cio' che fa $800 prima di saltare a $1002: ritocca il gioco (codice automodificante, quindi
     * nell'immagine da cui nasce il C): $72DA beq -> bra (la protezione), $5850 rts, $5908 jmp $84C
     * (il trackloader del gioco va sul caricatore nuovo) */
    static const uint8_t salto[6] = { 0x4E, 0xF9, 0x00, 0x00, 0x08, 0x4C };
    if (m68k_read_memory_16(0x800) != 0x33FC || m68k_read_memory_16(0x72DA) != 0x6700) {
        snprintf(errore, n_errore, "ECS: il caricatore o il gioco non sono quelli attesi");
        return 0;
    }
    m68k_write_memory_16(0x72DA, 0x6000);
    m68k_write_memory_16(0x5850, 0x4E75);
    memcpy(g_amiga_mem + 0x5908, salto, sizeof salto);
    /* la protezione: a $71F6 il gioco copia in $7328 (un ILLEGAL, dentro un ciclo di attesa) la parola
     * di $23B08, nop ($4E71): con la protezione superata e' sempre un nop */
    if (m68k_read_memory_16(0x23B08) != 0x4E71 || m68k_read_memory_16(0x7328) != 0x4AFC) {
        snprintf(errore, n_errore, "ECS: la protezione non e' quella attesa ($7328)");
        return 0;
    }
    m68k_write_memory_16(0x7328, 0x4E71);
    /* la protezione col manuale: prima della domanda il gioco aspetta il fuoco su uno schermo vuoto ($7052-
     * $705E, bne $7052): si va avanti subito (nell'AGA e' tolta tutta, jmp $6C30 a $6980) */
    if (m68k_read_memory_16(0x705E) != 0x6600 || m68k_read_memory_16(0x7060) != 0xFFF2) {
        snprintf(errore, n_errore, "ECS: l'attesa della protezione non e' quella attesa ($705E)");
        return 0;
    }
    m68k_write_memory_16(0x705E, 0x4E71);
    m68k_write_memory_16(0x7060, 0x4E71);
    /* e la domanda del codice: come nell'AGA si salta alla fine della protezione ($732E = AGA $6C30) */
    static const uint8_t fine_protezione[6] = { 0x4E, 0xF9, 0x00, 0x00, 0x73, 0x2E };
    memcpy(g_amiga_mem + 0x7062, fine_protezione, sizeof fine_protezione);
    /* via la pila e la sentinella; i vettori del port: SSP e PC dell'ingresso ($1002) */
    memset(g_amiga_mem + 0x80000, 0, 0x80000);
    m68k_write_memory_32(0, 0x7FFFE);
    m68k_write_memory_32(4, 0x1002);
    return 1;
}

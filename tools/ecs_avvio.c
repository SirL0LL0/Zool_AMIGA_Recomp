/* ecs_avvio.c — fa girare il bootblock di "Zool 1 (Gremlin) A.adf" (versione ECS) con Musashi, per vedere
 * dove va il codice scompattato e quale caricatore usa il gioco.
 *
 * Memoria: 1 MB di chip (0-$FFFFF) e 512 KB "slow" a $C00000.  Exec finto a $F00000: le chiamate alla sua
 * tabella (-6*n) le risolve questo programma (DoIO di trackdisk legge l'ADF); le altre si registrano.
 * Registra: chiamate di exec, scritture sui registri del disco (DSKLEN/DSKPTH) e sui CIA del drive,
 * salti a indirizzi nuovi (jmp/jsr verso pagine mai eseguite).  Alla fine salva la memoria.
 *
 * uso: ecs_avvio <A.adf> <B.adf> <uscita.bin> [istruzioni_max] [pc_ferma] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "m68k.h"

#define CHIP     0x100000u
#define SLOW_DA  0xC00000u
#define SLOW     0x80000u
#define EXEC     0xF00000u      /* ExecBase finta: la tabella dei salti sta sotto */
#define EXEC_TAB 0x1000u        /* byte di tabella sotto ExecBase */

static uint8_t s_chip[CHIP], s_slow[SLOW], s_exec[EXEC_TAB + 0x400];
static uint8_t *s_adf[2];
static long s_adf_n[2];
static unsigned long s_vpos;
static int s_log_hw = 1;
static long s_n_istr, s_clic_da = 5000000, s_clic_fino = 15000000;   /* il mouse premuto (esce dalle intro) */

static uint8_t *dove(uint32_t a) {
    a &= 0xFFFFFFu;
    if (a < CHIP) return &s_chip[a];
    if (a >= SLOW_DA && a < SLOW_DA + SLOW) return &s_slow[a - SLOW_DA];
    if (a >= EXEC - EXEC_TAB && a < EXEC + 0x400) return &s_exec[a - (EXEC - EXEC_TAB)];
    return NULL;
}

static unsigned hw_leggi(uint32_t a, int n) {
    a &= 0xFFFFFFu;
    if (a >= 0xDFF004 && a <= 0xDFF007) {        /* VPOSR/VHPOSR: il pennello avanza */
        s_vpos += 7;
        unsigned v = (unsigned)(s_vpos % (313u * 227u));
        unsigned riga = v / 227u, h = v % 227u;
        unsigned w = (a & ~1u) == 0xDFF004 ? (riga >> 8) & 1 : ((riga & 0xFF) << 8) | h;
        if (n == 2) return w;
        return a & 1 ? w & 0xFF : w >> 8;
    }
    if (a == 0xDFF002) return 0;                 /* DMACONR */
    if (a == 0xDFF01E) return 0x0020;            /* INTREQR: VBlank sempre */
    if (a == 0xDFF01C) return 0;                 /* INTENAR */
    if (a == 0xBFE001) return (s_n_istr >= s_clic_da && s_n_istr < s_clic_fino && (s_n_istr % 300000) < 250000) ? 0x8F : 0xCF;   /* clic ripetuti; disco pronto (bit 5) e traccia 0 (bit 4) attivi bassi */
    if (a == 0xBFD100) return 0xFF;
    return 0;
}

static void hw_scrivi(uint32_t a, unsigned v, int n) {
    a &= 0xFFFFFFu;
    if (!s_log_hw) return;
    if (a == 0xDFF024 || a == 0xDFF020 || a == 0xDFF022 || a == 0xDFF07E || a == 0xBFD100)
        printf("[hw] pc=%06X scrive %06X = %X (%d)\n", m68k_get_reg(NULL, M68K_REG_PPC), a, v, n);
}

unsigned int m68k_read_memory_8(unsigned int a) {
    uint8_t *p = dove(a);
    return p ? *p : hw_leggi(a, 1);
}
unsigned int m68k_read_memory_16(unsigned int a) {
    uint8_t *p = dove(a);
    return p ? (unsigned)(p[0] << 8 | p[1]) : hw_leggi(a, 2);
}
unsigned int m68k_read_memory_32(unsigned int a) {
    return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2);
}
void m68k_write_memory_8(unsigned int a, unsigned int v) {
    uint8_t *p = dove(a);
    if (p) *p = (uint8_t)v; else hw_scrivi(a, v, 1);
}
void m68k_write_memory_16(unsigned int a, unsigned int v) {
    uint8_t *p = dove(a);
    if (p) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; } else hw_scrivi(a, v, 2);
}
void m68k_write_memory_32(unsigned int a, unsigned int v) {
    m68k_write_memory_16(a, v >> 16);
    m68k_write_memory_16(a + 2, v & 0xFFFF);
}
unsigned int m68k_read_disassembler_8(unsigned int a) { return m68k_read_memory_8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }

static uint32_t r(int reg) { return m68k_get_reg(NULL, (m68k_register_t)reg); }

/* una chiamata a exec: -off dalla base */
static void chiamata_exec(int off) {
    uint32_t a1 = r(M68K_REG_A1);
    switch (off) {
    case 0x1C8: {                                /* DoIO */
        unsigned cmd = m68k_read_memory_16(a1 + 0x1C);
        uint32_t len = m68k_read_memory_32(a1 + 0x24), data = m68k_read_memory_32(a1 + 0x28),
                 ofs = m68k_read_memory_32(a1 + 0x2C);
        uint32_t unita = m68k_read_memory_32(a1 + 0x18);
        int d = unita == 1 ? 1 : 0;
        printf("[exec] DoIO cmd %u unita %X: %X byte da $%X a $%X\n", cmd, unita, len, ofs, data);
        if (cmd == 2 && s_adf[d] && ofs + len <= (uint32_t)s_adf_n[d])
            for (uint32_t i = 0; i < len; i++) m68k_write_memory_8(data + i, s_adf[d][ofs + i]);
        m68k_write_memory_8(a1 + 0x1F, 0);       /* io_Error */
        m68k_set_reg(M68K_REG_D0, 0);
        break;
    }
    default:
        printf("[exec] -$%X a1=%06X a0=%06X d0=%X d1=%X\n", off, a1, r(M68K_REG_A0), r(M68K_REG_D0), r(M68K_REG_D1));
        m68k_set_reg(M68K_REG_D0, 0);
    }
}

static long leggi(const char *nome, uint8_t **d) {
    FILE *f = fopen(nome, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    *d = malloc((size_t)n);
    if (fread(*d, 1, (size_t)n, f) != (size_t)n) n = 0;
    fclose(f);
    return n;
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "uso: ecs_avvio A.adf B.adf uscita.bin [istruzioni] [pc_ferma]\n"); return 1; }
    s_adf_n[0] = leggi(argv[1], &s_adf[0]);
    s_adf_n[1] = leggi(argv[2], &s_adf[1]);
    if (!s_adf_n[0]) { fprintf(stderr, "non leggo %s\n", argv[1]); return 1; }
    setvbuf(stdout, NULL, _IONBF, 0);
    long max = argc > 4 ? atol(argv[4]) : 200000000L;
    uint32_t ferma = argc > 5 ? (uint32_t)strtoul(argv[5], NULL, 16) : 0xFFFFFFFFu;

    /* exec finto: ogni voce della tabella e' un rts (il programma intercetta il PC prima) */
    for (uint32_t a = EXEC - EXEC_TAB; a < EXEC; a += 2) m68k_write_memory_16(a, 0x4E75);
    m68k_write_memory_16(EXEC + 0x128, 0);      /* AttnFlags: 68000 */
    m68k_write_memory_32(4, EXEC);
    /* il bootblock a $70000 (dove lo mette il Kickstart non importa: e' codice relativo) */
    const uint32_t BOOT = 0x70000;
    for (int i = 0; i < 1024; i++) m68k_write_memory_8(BOOT + i, s_adf[0][i]);
    m68k_write_memory_32(0, 0x7FFF0);            /* SSP */
    m68k_write_memory_32(4, EXEC);
    /* A1 = IORequest di trackdisk, A6 = ExecBase; ritorno su un indirizzo che ferma */
    const uint32_t IOREQ = 0x7F000, FINE = 0x7FF00;
    m68k_write_memory_32(IOREQ + 0x18, 0);
    m68k_write_memory_16(IOREQ + 0x1C, 2);      /* CMD_READ, come lo lascia il Kickstart */
    m68k_write_memory_16(FINE, 0x4E71);

    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    m68k_set_reg(M68K_REG_SR, 0x2700);
    m68k_set_reg(M68K_REG_SP, 0x7FFF0 - 4);
    m68k_write_memory_32(0x7FFF0 - 4, FINE);
    m68k_set_reg(M68K_REG_A1, IOREQ);
    m68k_set_reg(M68K_REG_A6, EXEC);
    m68k_set_reg(M68K_REG_PC, BOOT + 12);

    static uint8_t visto[0x1000000 / 256];
    long n = 0;
    uint32_t prima = 0;
    while (n < max) {
        uint32_t pc = r(M68K_REG_PC);
        if (pc == ferma) { printf("[fermo] a $%06X dopo %ld istruzioni\n", pc, n); break; }
        if (pc == FINE) { printf("[fine] il bootblock e' tornato\n"); break; }
        if (pc >= EXEC - EXEC_TAB && pc < EXEC) {
            chiamata_exec((int)(EXEC - pc));
            uint32_t sp = r(M68K_REG_SP);
            m68k_set_reg(M68K_REG_PC, m68k_read_memory_32(sp));
            m68k_set_reg(M68K_REG_SP, sp + 4);
            continue;
        }
        /* il caricatore copiato a $70000 dopo l'intro: $70650 legge la traccia D0 ($1800 byte) in A0,
         * $70278 aspetta un VBlank (qui niente interrupt: si torna subito) */
        static int caricatore;
        if (pc == 0x70000 && n > 1000) caricatore = 1;
        if (caricatore && (pc == 0x70650 || pc == 0x70278)) {
            if (pc == 0x70650) {
                uint32_t t = r(M68K_REG_D0) & 0xFFFF, a0 = r(M68K_REG_A0);
                printf("[traccia] %u -> $%06X\n", t, a0);
                for (uint32_t i = 0; i < 0x1800; i++) m68k_write_memory_8(a0 + i, s_adf[0][t * 0x1800 + i]);
            }
            uint32_t sp = r(M68K_REG_SP);
            m68k_set_reg(M68K_REG_PC, m68k_read_memory_32(sp));
            m68k_set_reg(M68K_REG_SP, sp + 4);
            continue;
        }
        if (!visto[pc >> 8] && (pc >> 12) != (prima >> 12)) {
            printf("[pc] $%06X (da $%06X) dopo %ld istruzioni\n", pc, prima, n);
        }
        visto[pc >> 8] = 1;
        prima = pc;
        m68k_execute(1);
        n++;
        s_n_istr = n;
        if (getenv("ECS_CAMPIONI") && n % 1000000 == 0) printf("[campione] %ld pc=%06X\n", n, r(M68K_REG_PC));
    }
    printf("[stato] pc=%06X sr=%04X d0=%X a7=%X dopo %ld istruzioni\n", r(M68K_REG_PC), r(M68K_REG_SR), r(M68K_REG_D0), r(M68K_REG_SP), n);
    FILE *f = fopen(argv[3], "wb");
    fwrite(s_chip, 1, CHIP, f);
    fwrite(s_slow, 1, SLOW, f);
    fclose(f);
    return 0;
}

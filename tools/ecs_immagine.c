/* ecs_immagine.c — build/ecs_mem.bin dalla versione ECS: game/zool_ecs_immagine.c con una memoria piatta.
 * uso: ecs_immagine <A.adf> <uscita.bin> */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "m68k.h"

#define MEM 0x100000u
uint8_t *g_amiga_mem;
int zool_ecs_immagine(const uint8_t *adf, size_t n, char *errore, size_t n_errore);

static unsigned leggi8(unsigned a) { a &= 0xFFFFFF; return a < MEM ? g_amiga_mem[a] : 0; }
unsigned int m68k_read_memory_8(unsigned int a) { return leggi8(a); }
unsigned int m68k_read_memory_16(unsigned int a) { return leggi8(a) << 8 | leggi8(a + 1); }
unsigned int m68k_read_memory_32(unsigned int a) { return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { a &= 0xFFFFFF; if (a < MEM) g_amiga_mem[a] = (uint8_t)v; }
void m68k_write_memory_16(unsigned int a, unsigned int v) { m68k_write_memory_8(a, v >> 8); m68k_write_memory_8(a + 1, v); }
void m68k_write_memory_32(unsigned int a, unsigned int v) { m68k_write_memory_16(a, v >> 16); m68k_write_memory_16(a + 2, v); }
unsigned int m68k_read_disassembler_8(unsigned int a) { return leggi8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "uso: ecs_immagine A.adf uscita.bin\n"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "non leggo %s\n", argv[1]); return 1; }
    static uint8_t adf[1 << 20];
    size_t n = fread(adf, 1, sizeof adf, f);
    fclose(f);
    g_amiga_mem = calloc(1, MEM + 16);
    char err[200];
    if (!zool_ecs_immagine(adf, n, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    f = fopen(argv[2], "wb");
    fwrite(g_amiga_mem, 1, MEM, f);
    fclose(f);
    return 0;
}

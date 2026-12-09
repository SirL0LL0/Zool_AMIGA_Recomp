/* cd32_immagine.c — build/cd32_mem.bin dal CD di Zool CD32 (game/zool_cd32_disco.c).
 * uso: cd32_immagine <file.cue o traccia01.bin> <uscita.bin> */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

int zool_cd32_apri(const char *file);
int zool_cd32_immagine(uint8_t *mem, size_t lung, char *errore, size_t n_errore);

uint32_t amiga_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "uso: cd32_immagine file.cue uscita.bin\n"); return 1; }
    if (!zool_cd32_apri(argv[1])) { fprintf(stderr, "non leggo il CD da %s\n", argv[1]); return 1; }
    size_t lung = 0x200000;
    uint8_t *mem = calloc(1, lung);
    char err[200];
    if (!zool_cd32_immagine(mem, lung, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    FILE *f = fopen(argv[2], "wb");
    fwrite(mem, 1, lung, f);
    fclose(f);
    printf("CRC %08X\n", amiga_crc32(mem, lung));
    return 0;
}

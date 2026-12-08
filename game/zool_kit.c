/* zool_kit.c - cio' che il runner di F1GP si aspetta e che Zool (per ora) non ha.
 *
 * L'immagine della memoria la prepara game/prepara_immagine.py e sta accanto
 * all'eseguibile (zool_mem.bin): niente lettura dei floppy dentro il programma,
 * niente traduzione, niente esportazione. Quando il port leggera' da solo i due
 * IPF, amiga_disco_* diventeranno veri.
 */
#include "amiga_lingue.h"
#include "amiga_esporta.h"
#include "amiga_disco.h"
#include "amiga_debug.h"
#include <stdio.h>
#include <string.h>

#include "immagine_crc.h"

void zool_interpreta_fino_al_ritorno(uint32_t pc);
void zool_scoperta(uint32_t pc, int funzione);

void m68k_illegal_trap(uint32_t pc, uint16_t opcode) {
    fprintf(stderr, "[zool] istruzione illegale a $%06X (opcode $%04X)\n", pc, opcode);
    amiga_esame("[errore] istruzione illegale a $%06X (opcode $%04X)", pc, opcode);
}

size_t amiga_lingue_lung_base(void) { return AMIGA_IMAGE_LUNGHEZZA; }
uint32_t amiga_lingue_crc_base(void) { return AMIGA_IMAGE_CRC32; }
int amiga_lingue_crc_valido(uint32_t crc) { return crc == AMIGA_IMAGE_CRC32; }

int amiga_lingue_immagine(const uint8_t *base, int lingua, uint8_t *chip, size_t n_chip,
                          char *errore, size_t n_errore) {
    (void)lingua;
    if (n_chip != AMIGA_IMAGE_LUNGHEZZA) {
        snprintf(errore, n_errore, "immagine di %u byte, attese %u", (unsigned)n_chip,
                 (unsigned)AMIGA_IMAGE_LUNGHEZZA);
        return 0;
    }
    memcpy(chip, base, n_chip);
    return 1;
}

int amiga_esporta(const char *disco, const char *cartella, char *msg, size_t n_msg) {
    (void)disco; (void)cartella;
    snprintf(msg, n_msg, "esportazione Amiga non prevista");
    return 0;
}

/* i floppy dentro il programma: non ancora (l'immagine e' pronta) */
uint32_t amiga_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
int amiga_disco_tipo(uint32_t crc_file) { (void)crc_file; return 0; }
uint32_t amiga_disco_crc(int indice) { (void)indice; return 0; }
int amiga_disco_cerca(const char *cartella, char percorsi[AMIGA_DISCHI][512]) { (void)cartella; (void)percorsi; return 0; }
int amiga_disco_base(const char *file, uint8_t *base, size_t lung, uint32_t crc_atteso, char *errore, size_t n) {
    (void)file; (void)base; (void)lung; (void)crc_atteso;
    snprintf(errore, n, "lettura dei floppy non ancora fatta: usa zool_mem.bin");
    return 0;
}

/* la finestra di debug chiede la memoria libera dell'AllocMem di AmigaOS: qui non c'e' */
uint32_t amiga_librerie_libera(void) { return 0; }

/* Salti con indice calcolato a runtime: li esegue Musashi (zool_musashi.c) */
void hybrid_jmp_interpret(uint32_t target_pc) {
    zool_scoperta(target_pc & 0xFFFFFFu, 0);
    zool_interpreta_fino_al_ritorno(target_pc);
}

void hybrid_call_interpret(uint32_t target_pc) {
    zool_scoperta(target_pc & 0xFFFFFFu, 1);
    zool_interpreta_fino_al_ritorno(target_pc);
}

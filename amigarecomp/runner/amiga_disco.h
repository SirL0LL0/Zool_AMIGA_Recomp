/* amiga_disco.h - dai quattro floppy originali (IPF) alla memoria del gioco. */
#ifndef AMIGA_DISCO_H
#define AMIGA_DISCO_H

#include <stddef.h>
#include <stdint.h>

#define AMIGA_DISCHI 4

uint32_t amiga_crc32(const uint8_t *p, size_t n);

/* dal CRC32 dell'intero file: il numero del floppy (1-4), 0 sconosciuto */
int amiga_disco_tipo(uint32_t crc_file);
uint32_t amiga_disco_crc(int indice);

/* i floppy originali in una cartella, riconosciuti dal CRC: riempie i posti ancora vuoti
 * e ritorna quanti ne ha trovati */
int amiga_disco_cerca(const char *cartella, char percorsi[AMIGA_DISCHI][512]);

/* da un floppy e i suoi tre fratelli nella stessa cartella: scrive i file del gioco in dati/,
 * costruisce l'immagine (lung byte) e ne verifica il CRC. 1 = fatto; 0 = errore, spiegato in errore. */
int amiga_disco_base(const char *file, uint8_t *base, size_t lung, uint32_t crc_atteso,
                     char *errore, size_t n_errore);

#endif

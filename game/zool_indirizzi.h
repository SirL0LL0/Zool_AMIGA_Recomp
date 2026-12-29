/* zool_indirizzi.h — le variabili del gioco che usano le migliorie (trucchi, pulsante Salto...) in ogni
 * versione.  Quelle dell'AGA sono quelle studiate (CLAUDE.md); per ECS e CD32 ritrovate con
 * tools/trova_variabili.py (le istruzioni AGA che le usano, ritrovate per firma) e controllate in
 * partita (documentazione/analisi.md). */
#ifndef ZOOL_INDIRIZZI_H
#define ZOOL_INDIRIZZI_H
#include <stdint.h>

typedef struct {
    uint32_t lista_gioco;      /* COP1LC nello schermo di gioco */
    uint32_t energia;          /* byte, 3 = piena */
    uint32_t vite;             /* long */
    uint32_t tempo;            /* parola, secondi */
    uint32_t mondo, area;      /* byte */
    uint32_t area_finita;      /* byte: $FF = uscita raggiunta */
    uint32_t aggancio_mondo;   /* partita nuova: dopo che il gioco ha preso il mondo di partenza */
    uint32_t aria;             /* byte: Zool in aria */
    uint32_t parete;           /* byte: $FF = attaccato a una parete */
    uint32_t fotogramma;       /* parola: $2F/$30 parete a destra, $32/$33 a sinistra (altri mentre spara) */
    uint32_t verso_destra;     /* byte: non 0 = Zool guarda a destra; sulla parete, la parete e' a destra */
    uint32_t dir_sx, dir_dx;   /* byte: la croce letta dal gioco (0 = il salto dalla parete non la usa: CD32) */
    uint32_t salto_parete;     /* Zool attaccato, prima del controllo della direzione opposta (aggancio) */
    uint32_t x, x2, y, y2;     /* posizione nel livello: parola + parola */
    uint32_t brano;            /* parola: 0 effetti, 1-4 un brano (opzioni del titolo) */
    uint32_t tabella_brani;    /* 14 byte per brano: il nome del file del disco 1 */
    /* oggetti a 50 al secondo (0 = la versione non li ha) */
    uint32_t lista_oggetti;    /* long: il primo oggetto (x a +0, y a +2, il seguente a +$E) */
    uint32_t buf_mostrato, buf_nascosto;    /* long: i buffer ($1A42/$1A3E dell'AGA) */
    uint32_t disegna_oggetti, cancella_oggetti;
    uint32_t attesa, dopo_attesa;            /* il ciclo aspetta il VBlank (aggancio) / lo scambio */
    uint32_t mezzo_w_dst, mezzo_w_src, mezzo_b_dst, mezzo_b_src, mezzo_l_dst, mezzo_l_src;
    uint32_t mezzo_x_src, mezzo_y_src;       /* il mezzo passo di x/y (in x2/y2) */
    int senza_scambio;
    uint32_t salto_su;
    uint32_t record_attesa, record_dopo;
    uint32_t record_tabella, record_fatto;   /* record_fatto: il nome confermato e' appena entrato nella tabella */   /* i 10 record: 21 byte l'uno (" 1 GEORGE... 020000 " e 0), poi $FF (0 = CD32: nonvolatile) */     /* nome nei record: attesa della riga 256, poi cancella e riscrive */         /* byte: il su del joystick per il salto da terra (letto dopo aver tolto "in aria") */         /* ECS: nel quadro di mezzo il gioco ha gia' scambiato i buffer */
    /* niente inerzia (l'opzione INERTIA OFF del gioco): la frenata senza destra/sinistra, la velocita' orizzontale
     * (long, 16.16), il flag dell'opzione (byte, non 0 = OFF) */
    uint32_t frenata, velocita, inerzia_off;
} zool_indirizzi_t;

const zool_indirizzi_t *zool_ind(void);

#endif

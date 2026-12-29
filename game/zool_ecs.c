/* zool_ecs.c — la versione ECS (SPS 2426, "Award Winners Gold Edition", due IPF): avvio, agganci, lavoro di
 * ogni quadro.  game/zool_spec.c passa qui quando la versione scelta e' "ecs" (amigarecomp/runner/amiga_codice.h).
 *
 * La memoria e' quella del salto a $1002 (game/prepara_immagine.py --ecs, game/zool_dischi.c).  Il disco: lo
 * stesso trackloader dell'AGA ($5910 legge, $5BBE scrive, esito $6056; $8BD4 chiede il disco con la cifra in
 * $8AEE): game/zool_spec.c, con le tracce degli IPF.  Gli indirizzi sono quelli dell'ADF rimasterizzato
 * supportato prima (tradotti con tools/mappa_build.py: quasi tutto +$32 dopo $7900). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genesis_runtime.h"
#include "amiga_hw.h"
#include "amiga_codice.h"
#include "zool_zoom.h"
extern uint8_t *g_amiga_mem;
extern uint32_t g_amiga_mem_size;

extern int g_amiga_aga;

#define ECS_EXECBASE 0xC00u          /* ExecBase finta (libera nella memoria dell'ECS) */

int zool_ecs(void) { return g_amiga_codice && !strcmp(g_amiga_codice->nome, "ecs"); }

void flag_sub(uint32_t dst, uint32_t src, int bit, int con_x);

/* il jsr del VBlank a $AD0C (AGA $AED2) chiama la routine scritta dal gioco nel suo operando ($AD0E):
 * l'aggancio sta all'ingresso della destinazione dell'immagine, $14CF2, un rts condiviso; si devia
 * solo la chiamata che torna a $AD12 */
static int lavoro_del_quadro(void) {
    if ((m68k_read32(g_cpu.A[7]) & 0xFFFFFFu) != 0xAD12u) return 0;
    uint32_t vero = m68k_read32(0xAD0Eu) & 0xFFFFFFu;
    if (vero == 0x14CF2u) return 0;
    call_by_address(vero);
    return 1;
}

/* Gli immediati di addi/subi/cmpi riscritti dal gioco, corretti all'istruzione dopo (come nell'AGA,
 * game/zool_spec.c): la larghezza dei blit degli oggetti ($B66A addi.w #3,D0), la finestra degli
 * oggetti vicini alla telecamera ($1AE08 addi.w #$64,D1, $1AE16 subi.w #$C8,D1) e il limite della
 * mappa ($1C73A cmpi.l #n,$211C, seguito da bpl).  Le costanti compilate sono quelle dell'immagine. */
int zool_ecs_istruzione(uint32_t pc) {
    int zool_largo_aggancio(uint32_t pc);
    uint32_t zool_largo_buffer(uint32_t v);
    if (zool_largo_aggancio(pc)) return 1;               /* 16:9 (game/zool_spec.c) */
    if (zool_zoom_aggancio(pc)) return 1;                /* zoom out (game/zool_zoom.c) */
    { int zool_record_aggancio(uint32_t); zool_record_aggancio(pc); }   /* il nome nei record */
    switch (pc) {
    /* 16:9: lea $72700,A0 (un tile cambiato): il buffer pulito e' altrove (dopo il lea, prima dell'adda) */
    /* oggetti a 50 al secondo (game/zool_spec.c): l'attesa in cima al ciclo, dopo l'attesa, e x2/y2 del
     * mezzo passo (calcolati da $1AE60 a $7550, appena salvati gli altri valori) */
    case 0x0074EEu: { void zool_oggetti_aggancio(int); zool_oggetti_aggancio(0); return 0; }
    case 0x0074F4u: { void zool_oggetti_aggancio(int); zool_oggetti_aggancio(1); return 0; }
    case 0x0075A6u:
        m68k_write16(0x1FFF00u, m68k_read16(0x2124u));
        m68k_write16(0x1FFF02u, m68k_read16(0x2126u));
        m68k_write32(0x1FFF04u, m68k_read32(0x211Cu));    /* the map position too (game/zool_zoom.c) */
        m68k_write32(0x1FFF08u, m68k_read32(0x2120u));
        return 0;
    case 0x007850u: zool_zoom_scambio(); return 0;       /* the buffers are swapped */
    case 0x00FC06u: { void zool_salto_a_terra(void); zool_salto_a_terra(); return 0; }   /* salto da terra */
    case 0x00F9C8u: { int zool_parete_aggancio(uint32_t); return zool_parete_aggancio(pc); }          /* salto dalla parete */
    case 0x019C5Au: case 0x01B086u: case 0x01B62Au:
        g_cpu.A[0] = zool_largo_buffer(g_cpu.A[0]);
        return 0;
    /* il trackloader e il disco giusto (game/zool_spec.c, come l'AGA $521C/$54CA/$88A8) */
    case 0x005910u: { void zool_leggi_traccia(void); zool_leggi_traccia(); return 1; }
    case 0x005BBEu: { void zool_scrivi_traccia(void); zool_scrivi_traccia(); return 1; }
    case 0x008BD4u: { void zool_cerca_disco(void); zool_cerca_disco(); return 0; }
    /* musica ed effetti insieme (game/zool_spec.c): inizio partita (AGA $8714), titolo ($7CC8), opzioni ($9DCC) */
    case 0x008A40u: { void zool_musica_aggancio(int); zool_musica_aggancio(0); return 0; }
    case 0x008352u: { void zool_musica_aggancio(int); zool_musica_aggancio(1); return 0; }
    case 0x009C20u: { void zool_musica_aggancio(int); zool_musica_aggancio(2); return 0; }
    case 0x0073F4u: { void zool_trucchi_titolo(void); zool_trucchi_titolo(); return 0; }   /* partita nuova (AGA $6CAE) */
    case 0x014CF2u: return lavoro_del_quadro();
    case 0x00B66Eu:
        g_cpu.D[0] = (g_cpu.D[0] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[0] - 3u + m68k_read16(0xB66Cu));
        return 0;
    case 0x01AE0Cu:
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[1] - 0x64u + m68k_read16(0x1AE0Au));
        return 0;
    case 0x01AE1Au: {
        uint16_t prima = (uint16_t)(g_cpu.D[1] + 0xC8u), n = m68k_read16(0x1AE18u);
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(prima - n);
        flag_sub(prima, n, 16, 1);
        return 0;
    }
    case 0x01C744u:
        flag_sub(m68k_read32(0x211Cu), m68k_read32(0x1C73Cu), 32, 0);
        return 0;
    /* gli oggetti in due larghezze: $B41A/$B450 riscrivono gli scorrimenti a $B598 e $B646 (lsl.w #1/#2,D0)
     * e a $B6B0 (lsl.w #2/#1,D3).  Il C ha quelli dell'immagine (#1, #1, #2): all'istruzione dopo si
     * rifa' lo scorrimento giusto (D0: lsl di un bit in piu', i flag li rifa' l'andi.l che segue; D3 e' un
     * byte appena letto, lsl #2 non perde bit) */
    case 0x00B59Au: case 0x00B648u:
        if (m68k_read16(pc - 2) == 0xE548)
            g_cpu.D[0] = (g_cpu.D[0] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[0] << 1);
        return 0;
    case 0x00B6B2u:
        if (m68k_read16(0xB6B0u) == 0xE34B)
            g_cpu.D[3] = (g_cpu.D[3] & 0xFFFF0000u) | (uint16_t)((g_cpu.D[3] & 0xFFFFu) >> 1);
        return 0;
    }
    return 0;
}

void zool_quadro_comune(void);
void zool_ecs_quadro(uint64_t quadro) {
    uint16_t amiga_hw_registro(uint32_t off);
    if (getenv("ZOOL_LOG_COP1LC") && quadro % 100 == 0)
        fprintf(stderr, "[cop1lc] q%llu $%06X\n", (unsigned long long)quadro,
                (uint32_t)amiga_hw_registro(0x80) << 16 | amiga_hw_registro(0x82));
    zool_quadro_comune();                                 /* stato di Zool e trucchi (game/zool_spec.c) */
    { void zool_largo_quadro(void); zool_largo_quadro(); }   /* 16:9: l'uscita dallo schermo di gioco */
}

void zool_ecs_avvia(void) {
    { void zool_installa_salto(void); zool_installa_salto(); }   /* il pulsante Salto (game/zool_spec.c) */
    { void zool_trucchi_avvia(void); zool_trucchi_avvia(); }     /* trucchi.ini */
    g_amiga_aga = 0;                              /* A500: OCS/ECS */
    /* 2 MB di memoria: i buffer del 16:9 stanno oltre il primo mega (il gioco ne vede uno) */
    if (g_amiga_mem_size < 0x200000u) {
        uint8_t *m = realloc(g_amiga_mem, 0x200000u + 16);
        if (m) {
            memset(m + g_amiga_mem_size, 0, 0x200000u + 16 - g_amiga_mem_size);
            g_amiga_mem = m;
            g_amiga_mem_size = 0x200000u;
        }
    }
    { void zool_largo_avvia(void); zool_largo_avvia(); }         /* 16:9: controllo delle costanti, runner */
    { void zool_installa_oggetti(void); zool_installa_oggetti(); } /* oggetti a 50 al secondo */
    /* ExecBase finta: MaxLocMem = 1 MB di chip (Zool ECS vuole 1 MB: con 512 KB il gioco mette i suoi
     * buffer sopra la directory del disco a $70000), MaxExtMem = 0 */
    m68k_write32(4, ECS_EXECBASE);
    m68k_write32(ECS_EXECBASE + 0x3E, 0x100000u);
    m68k_write32(ECS_EXECBASE + 0x4E, 0);
    /* come li lascia il caricatore (a $70000, prima di jmp $1002): la sua lista copper ($703A0) e
     * DMA e interrupt spenti.  Senza la lista, quando il gioco accende il copper questo partirebbe da 0
     * e scriverebbe spazzatura nei registri (anche INTENA) */
    m68k_write32(0xDFF080u, 0x703A0u);
    m68k_write16(0xDFF096u, 0x7FFF);
    m68k_write16(0xDFF09Au, 0x7FFF);
    m68k_write16(0xDFF09Cu, 0x7FFF);
    g_cpu.A[7] = 0x7FFFEu;
    g_cpu.SR = 0x2700;
    /* ZOOL_INTERPRETA=1: tutto con Musashi (stesso hardware), per capire se un errore e' del C tradotto */
    if (getenv("ZOOL_INTERPRETA")) {
        extern int g_zool_interprete_puro;
        extern void (*g_amiga_esegui)(uint32_t pc);
        void zool_interpreta_fino_al_ritorno(uint32_t pc);
        g_zool_interprete_puro = 1;
        g_amiga_esegui = zool_interpreta_fino_al_ritorno;
        g_cpu.A[7] = 0x7FFF0u; m68k_write32(g_cpu.A[7], 0);
        zool_interpreta_fino_al_ritorno(0x1002u);
    } else
        call_by_address(0x1002u);
    fprintf(stderr, "[zool ecs] il gioco e' tornato da $1002\n");
}

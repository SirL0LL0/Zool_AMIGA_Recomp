/* zool_ecs.c — la versione ECS ("Zool 1 (Gremlin) A/B.adf"): avvio, agganci, lavoro di ogni quadro.
 * game/zool_spec.c passa qui quando la versione scelta e' "ecs" (amigarecomp/runner/amiga_codice.h).
 *
 * La memoria e' quella del salto a $1002 (game/zool_ecs_immagine.c), con i ritocchi che il caricatore
 * nuovo fa al gioco ($72DA, $5850, $5908 -> $84C).  Il disco: $876 legge D1 settori dal settore D0
 * in A0 (MFM dal drive della parola $A92) e restituisce in D0 i byte letti o -1; qui si copiano
 * dall'ADF (g_zool_tracce, 160 tracce da $1800 = 1760 settori). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genesis_runtime.h"
#include "amiga_hw.h"
#include "amiga_codice.h"
extern uint8_t *g_amiga_mem;
extern uint32_t g_amiga_mem_size;

extern uint8_t *g_zool_tracce[3];
extern int g_amiga_aga;

#define ECS_EXECBASE 0xC00u          /* ExecBase finta (libera nella memoria dell'ECS) */
#define ECS_SETTORI  1760u

int zool_ecs(void) { return g_amiga_codice && !strcmp(g_amiga_codice->nome, "ecs"); }

static int s_log = -1;
static int s_disco = 1;              /* il disco nel drive: lo cambia il port quando il gioco lo chiede */

/* $8BA2: "c'e' il disco N?" con N = la cifra in $8ABC ('1' o '2'), come $88A8 nell'AGA: il disco giusto
 * lo mette il port */
static void cerca_disco(void) {
    int n = m68k_read8(0x8ABCu) - '0';
    if ((n == 1 || n == 2) && n != s_disco) {
        if (s_log < 0) s_log = getenv("ZOOL_LOG_DISCO") != NULL;
        if (s_log) fprintf(stderr, "[ecs disco] il gioco vuole il disco %d\n", n);
        s_disco = n;
    }
}

/* $876: D0 settore, D1 quanti, A0 destinazione (A1 lavoro); D0 = byte letti o -1 */
static int leggi_settori(void) {
    uint32_t primo = g_cpu.D[0], n = g_cpu.D[1], a0 = g_cpu.A[0] & 0xFFFFFFu;
    int drive = m68k_read16(0xA92u);
    int disco = s_disco;
    if (s_log < 0) s_log = getenv("ZOOL_LOG_DISCO") != NULL;
    if (s_log)
        fprintf(stderr, "[ecs disco] settori %u+%u -> $%06X (drive %d) rit $%06X\n", primo, n, a0, drive,
                (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu);
    const uint8_t *adf = g_zool_tracce[disco];
    if (!adf || primo + n > ECS_SETTORI) {
        g_cpu.D[0] = 0xFFFFFFFFu;
    } else {
        for (uint32_t i = 0; i < n * 512u; i++) m68k_write8(a0 + i, adf[primo * 512u + i]);
        g_cpu.D[0] = n * 512u;
    }
    /* tst.l D0 */
    g_cpu.SR &= ~0x0Fu;
    if (!g_cpu.D[0]) g_cpu.SR |= 4u;
    if (g_cpu.D[0] >> 31) g_cpu.SR |= 8u;
    return 1;                                     /* rts */
}

void flag_sub(uint32_t dst, uint32_t src, int bit, int con_x);

/* il jsr del VBlank a $ACDA (AGA $AED2) chiama la routine scritta dal gioco nel suo operando ($ACDC):
 * l'aggancio sta all'ingresso della destinazione dell'immagine, $14CC0, un rts condiviso; si devia
 * solo la chiamata che torna a $ACE0 */
static int lavoro_del_quadro(void) {
    if ((m68k_read32(g_cpu.A[7]) & 0xFFFFFFu) != 0xACE0u) return 0;
    uint32_t vero = m68k_read32(0xACDCu) & 0xFFFFFFu;
    if (vero == 0x14CC0u) return 0;
    call_by_address(vero);
    return 1;
}

/* Gli immediati di addi/subi/cmpi riscritti dal gioco, corretti all'istruzione dopo (come nell'AGA,
 * game/zool_spec.c): la larghezza dei blit degli oggetti ($B638 addi.w #3,D0), la finestra degli
 * oggetti vicini alla telecamera ($1ADD6 addi.w #$64,D1, $1ADE4 subi.w #$C8,D1) e il limite della
 * mappa ($1C708 cmpi.l #n,$2106, seguito da bpl).  Le costanti compilate sono quelle dell'immagine. */
int zool_ecs_istruzione(uint32_t pc) {
    int zool_largo_aggancio(uint32_t pc);
    uint32_t zool_largo_buffer(uint32_t v);
    if (zool_largo_aggancio(pc)) return 1;               /* 16:9 (game/zool_spec.c) */
    { int zool_record_aggancio(uint32_t); zool_record_aggancio(pc); }   /* il nome nei record */
    switch (pc) {
    /* 16:9: lea $72700,A0 (un tile cambiato): il buffer pulito e' altrove (dopo il lea, prima dell'adda) */
    /* oggetti a 50 al secondo (game/zool_spec.c): l'attesa in cima al ciclo, dopo l'attesa, e x2/y2 del
     * mezzo passo (calcolati da $1AE2E a $751E, appena salvati gli altri valori) */
    case 0x0074BCu: { void zool_oggetti_aggancio(int); zool_oggetti_aggancio(0); return 0; }
    case 0x0074C2u: { void zool_oggetti_aggancio(int); zool_oggetti_aggancio(1); return 0; }
    case 0x007574u:
        m68k_write16(0x1FFF00u, m68k_read16(0x210Eu));
        m68k_write16(0x1FFF02u, m68k_read16(0x2110u));
        return 0;
    case 0x00FBD4u: { void zool_salto_a_terra(void); zool_salto_a_terra(); return 0; }   /* salto da terra */
    case 0x019C28u: case 0x01B054u: case 0x01B5F8u:
        g_cpu.A[0] = zool_largo_buffer(g_cpu.A[0]);
        return 0;
    case 0x000876u: return leggi_settori();
    /* musica ed effetti insieme (game/zool_spec.c): inizio partita (AGA $8714), titolo ($7CC8), opzioni ($9DCC) */
    case 0x008A0Eu: { void zool_musica_aggancio(int); zool_musica_aggancio(0); return 0; }
    case 0x008320u: { void zool_musica_aggancio(int); zool_musica_aggancio(1); return 0; }
    case 0x009BEEu: { void zool_musica_aggancio(int); zool_musica_aggancio(2); return 0; }
    case 0x0073C2u: { void zool_trucchi_titolo(void); zool_trucchi_titolo(); return 0; }   /* partita nuova (AGA $6CAE) */
    case 0x008BA2u: cerca_disco(); return 0;
    case 0x014CC0u: return lavoro_del_quadro();
    case 0x00B63Cu:
        g_cpu.D[0] = (g_cpu.D[0] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[0] - 3u + m68k_read16(0xB63Au));
        return 0;
    case 0x01ADDAu:
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[1] - 0x64u + m68k_read16(0x1ADD8u));
        return 0;
    case 0x01ADE8u: {
        uint16_t prima = (uint16_t)(g_cpu.D[1] + 0xC8u), n = m68k_read16(0x1ADE6u);
        g_cpu.D[1] = (g_cpu.D[1] & 0xFFFF0000u) | (uint16_t)(prima - n);
        flag_sub(prima, n, 16, 1);
        return 0;
    }
    case 0x01C712u:
        flag_sub(m68k_read32(0x2106u), m68k_read32(0x1C70Au), 32, 0);
        return 0;
    /* gli oggetti in due larghezze: $B3E8/$B41E riscrivono gli scorrimenti a $B566 e $B614 (lsl.w #1/#2,D0)
     * e a $B67E (lsl.w #2/#1,D3).  Il C ha quelli dell'immagine (#1, #1, #2): all'istruzione dopo si
     * rifa' lo scorrimento giusto (D0: lsl di un bit in piu', i flag li rifa' l'andi.l che segue; D3 e' un
     * byte appena letto, lsl #2 non perde bit) */
    case 0x00B568u: case 0x00B616u:
        if (m68k_read16(pc - 2) == 0xE548)
            g_cpu.D[0] = (g_cpu.D[0] & 0xFFFF0000u) | (uint16_t)(g_cpu.D[0] << 1);
        return 0;
    case 0x00B680u:
        if (m68k_read16(0xB67Eu) == 0xE34B)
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

/* le prove partono da build/ecs_mem.bin: gli ADF li prende da ZOOL_ECS_ADF (cartella) */
static void adf_per_le_prove(void) {
    const char *c = getenv("ZOOL_ECS_ADF");
    for (int k = 1; k <= 2 && c; k++) {
        if (g_zool_tracce[k]) continue;
        char p[600];
        snprintf(p, sizeof p, "%s/Zool 1 (Gremlin) %c.adf", c, 'A' + k - 1);
        FILE *f = fopen(p, "rb");
        if (!f) { fprintf(stderr, "[zool ecs] non trovo %s\n", p); continue; }
        g_zool_tracce[k] = malloc(901120u);
        if (fread(g_zool_tracce[k], 1, 901120u, f) != 901120u) { free(g_zool_tracce[k]); g_zool_tracce[k] = NULL; }
        fclose(f);
    }
}

void zool_ecs_avvia(void) {
    adf_per_le_prove();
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
    /* come li lascia il caricatore saltato (a $70000, prima di jmp $800): la sua lista copper ($703A0) e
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

/* zool_spec.c - cio' che il runner Amiga deve sapere di Zool.
 *
 * L'immagine (game/prepara_immagine.py) e' la memoria che il loader del disco 1
 * lascia prima di `jmp $1002`: il gioco decompresso a $1000-$55B5C.  Vettori in
 * testa per il ricompilatore: SSP $14EC, PC $1002.  All'avvio $4 torna a
 * puntare alla ExecBase finta a $C00 (MaxLocMem = 1 MB), come la trova il gioco.
 *
 * Il disco: le due primitive del trackloader ($521C lettura, $54CA scrittura) sono
 * sostituite da agganci che usano le tracce decodificate da tools/zool_disco.py
 * (dischi/zool1.trk, zool2.trk).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genesis_runtime.h"
#include "game_spec.h"
#include "amiga_debug.h"

void zool_interpreta_fino_al_ritorno(uint32_t pc);
void zool_stampa_interprete(void);
void zool_scoperta(uint32_t pc, int funzione);
extern uint64_t g_os_quadri;

#define EXECBASE_FINTA 0x00000C00u
#define TRACCIA        0x1800u
#define N_TRACCE       160

/* ------------------------------------------------------------ i dischi */

static uint8_t *s_trk[3];          /* [1], [2]: 160 tracce da $1800 byte */
static int s_disco = 1;            /* il disco nel drive */

static uint8_t *leggi_trk(int n) {
    static const char *const cartelle[] = { NULL, "dischi", "../dischi", "build/dischi" };
    char nome[600];
    for (int i = 0; i < 4; i++) {
        const char *c = i == 0 ? getenv("ZOOL_DISCHI") : cartelle[i];
        if (!c) continue;
        snprintf(nome, sizeof nome, "%s/zool%d.trk", c, n);
        FILE *f = fopen(nome, "rb");
        if (!f) continue;
        uint8_t *d = malloc(N_TRACCE * TRACCIA);
        size_t letti = fread(d, 1, N_TRACCE * TRACCIA, f);
        fclose(f);
        if (letti == N_TRACCE * TRACCIA) {
            fprintf(stderr, "[disco] %s\n", nome);
            return d;
        }
        free(d);
    }
    fprintf(stderr, "[disco] non trovo zool%d.trk (tools/zool_disco.py, ZOOL_DISCHI)\n", n);
    return NULL;
}

static int s_log_disco = -1;

/* Il trackloader del gioco ($5000-$5600, A4 = $71800 messo da $5544):
 *   (A4)          la traccia sotto la testina (la scrive $5172, che muove la testina)
 *   ($3820,A4)    il buffer di una traccia decodificata ($1800 byte)
 *   $5962         l'esito dell'ultima operazione (0 = bene, negativo = errore)
 * $521C legge la traccia (A4) nel buffer: DMA, attesa di DSKBLK, decodifica, 16 tentativi.
 * $54CA scrive il buffer gia' codificato in MFM da $5442 (che resta com'era in ($3820,A4)).
 * Tutte le letture passano da $521C ($503C traccia intera, $5858 file della directory) e
 * tutte le scritture da $54CA: si agganciano quelle due. */
static void leggi_traccia(void) {
    uint32_t a4 = g_cpu.A[4] & 0xFFFFFFu, t = m68k_read16(a4), buf = a4 + 0x3820u;
    if (s_log_disco < 0) s_log_disco = getenv("ZOOL_LOG_DISCO") != NULL;
    if (s_log_disco)
        fprintf(stderr, "[disco] q%llu disco %d legge la traccia %u (rit $%06X)\n", (unsigned long long)g_os_quadri,
                s_disco, t, (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu);
    uint16_t esito = 0;
    if (t >= N_TRACCE || !s_trk[s_disco]) esito = 0xFFFF;
    else {
        const uint8_t *src = s_trk[s_disco] + t * TRACCIA;
        for (uint32_t i = 0; i < TRACCIA; i++) m68k_write8(buf + i, src[i]);
    }
    m68k_write16(0x5962, esito);
}

static void scrivi_traccia(void) {
    uint32_t a4 = g_cpu.A[4] & 0xFFFFFFu, t = m68k_read16(a4), buf = a4 + 0x3820u;
    fprintf(stderr, "[disco] q%llu disco %d scrive la traccia %u\n", (unsigned long long)g_os_quadri, s_disco, t);
    if (t < N_TRACCE && s_trk[s_disco])
        for (uint32_t i = 0; i < TRACCIA; i++) s_trk[s_disco][t * TRACCIA + i] = m68k_read8(buf + i);
    m68k_write16(0x5962, 0);
}

/* $88A8: "c'e' il disco N?" con N = la cifra in $87C2 ('1' o '2'); il gioco legge la
 * directory (traccia 3) e cerca "diskN.dsk".  Il cambio disco lo fa il port: e' sempre
 * quello giusto. */
static void cerca_disco(void) {
    int n = m68k_read8(0x87C2u) - '0';
    if ((n == 1 || n == 2) && n != s_disco) {
        fprintf(stderr, "[disco] q%llu il gioco vuole il disco %d\n", (unsigned long long)g_os_quadri, n);
        s_disco = n;
    }
}

/* ------------------------------------------------------------ codice automodificante */

/* Il gestore del VBlank ($AE62) fa `jsr $148EC` a $AED2, ma il gioco riscrive l'operando
 * ($AED4) con `move.l #routine,$AED4`: e' il "lavoro del quadro" di ogni schermata
 * ($148EC, $7874, $7E56, $81CC, $B526, $DB64 conto alla rovescia di "prepare yourself",
 * $F75E).  Il C generato chiama sempre $148EC: all'ingresso di $148EC si guarda l'operando
 * vero e, se e' un altro, si chiama quello (lo stack e' gia' quello del jsr) e si torna come
 * con il suo rts. */
static int lavoro_del_quadro(void) {
    /* $148EC e' un rts condiviso: molte routine ci saltano (`beq $148EC`) per uscire.
     * Si devia solo la chiamata del VBlank, quella che torna a $AED8 */
    if ((m68k_read32(g_cpu.A[7]) & 0xFFFFFFu) != 0xAED8u) return 0;
    uint32_t vero = m68k_read32(0xAED4u) & 0xFFFFFFu;
    if (vero == 0x148ECu) return 0;
    call_by_address(vero);
    return 1;
}

/* ------------------------------------------------------------ agganci */

static int prima_istruzione(uint32_t pc) {
    switch (pc) {
    case 0x0148ECu: return lavoro_del_quadro();
    case 0x00521Cu: leggi_traccia(); return 1;
    case 0x0054CAu: scrivi_traccia(); return 1;
    case 0x0088A8u: cerca_disco(); return 0;     /* poi la routine vera */
    }
    return 0;
}
/* ------------------------------------------------------------ codice non tradotto */

#define MAX_MISS 2048
static uint32_t s_miss[MAX_MISS];
static int s_n_miss;

static int registra_miss(uint32_t a) {
    for (int i = 0; i < s_n_miss; i++) if (s_miss[i] == a) return 0;
    if (s_n_miss < MAX_MISS) s_miss[s_n_miss++] = a;
    return 1;
}

static int al_miss(uint32_t addr) {
    addr &= 0xFFFFFFu;
    if (registra_miss(addr))
        fprintf(stderr, "[miss $%06X] quadro %llu, ritorno $%06X, D0=%08X A0=%06X\n", addr,
                (unsigned long long)g_os_quadri, (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu,
                g_cpu.D[0], g_cpu.A[0] & 0xFFFFFFu);
    zool_scoperta(addr, 1);
    zool_interpreta_fino_al_ritorno(addr);
    return 1;
}

void zool_stampa_miss(void) {
    for (int i = 0; i < s_n_miss; i++) fprintf(stderr, "[miss %3d] $%06X\n", i, s_miss[i]);
    fprintf(stderr, "totale miss: %d\n", s_n_miss);
    zool_stampa_interprete();
}

/* ------------------------------------------------------------ diagnostica */

uint16_t amiga_hw_registro(uint32_t off);

/* ZOOL_COPPER=quadro: a quel quadro la lista copper attiva (COP1LC) decodificata e i
 * registri video, su stderr */
static void dopo_il_quadro(uint64_t quadro) {
    static long q = -2;
    if (q == -2) q = getenv("ZOOL_COPPER") ? atol(getenv("ZOOL_COPPER")) : -1;
    if (q < 0 || (long)quadro != q) return;
    uint32_t pc = (uint32_t)amiga_hw_registro(0x80) << 16 | amiga_hw_registro(0x82);
    fprintf(stderr, "[copper] q%llu COP1LC $%06X DMACON %04X BPLCON0 %04X\n", (unsigned long long)quadro, pc,
            amiga_hw_registro(0x02), amiga_hw_registro(0x100));
    for (int i = 0; i < 160; i++, pc += 4) {
        uint16_t a = m68k_read16(pc), b = m68k_read16(pc + 2);
        fprintf(stderr, "[copper]   $%06X %04X %04X%s\n", pc, a, b, a & 1 ? (b & 1 ? "  SKIP" : "  WAIT") : "");
        if (a == 0xFFFF && b == 0xFFFE) break;
    }
}

/* ------------------------------------------------------------ avvio */

static void avvia_gioco(void) {
    s_trk[1] = leggi_trk(1);
    s_trk[2] = leggi_trk(2);
    m68k_write32(4, EXECBASE_FINTA);
    g_cpu.A[7] = 0x14EC;
    g_cpu.SR = 0x2700;
    call_by_address(0x1002u);
    fprintf(stderr, "[zool] il gioco e' tornato da $1002\n");
}

const GameSpec g_game_spec = {
    .display_name      = "Zool",
    .short_name        = "Zool",
    .call_entry_point  = avvia_gioco,
    .instruction_hook  = prima_istruzione,
    .dispatch_override = al_miss,
    .on_frame_post     = dopo_il_quadro,
};

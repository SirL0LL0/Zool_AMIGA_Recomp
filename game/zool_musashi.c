/* zool_musashi.c - l'interprete di riserva (tier-3) descritto dal toolkit
 * (docs/concepts/code-you-cannot-see-ahead-of-time): quando il gioco arriva a
 * codice che il ricompilatore non aveva tradotto, lo eseguiamo un'istruzione
 * per volta con Musashi, cosi' il gioco prosegue, e l'indirizzo finisce da solo in
 * game/funzioni_scoperte.toml: alla build dopo e' C come il resto.
 *
 * Serve a due posti (entrambi in game/zool_kit.c):
 *   - dispatch_override: chiamata a una funzione non ricompilata;
 *   - hybrid_jmp_interpret: salto con indice calcolato a runtime.
 *
 * I registri si sincronizzano dai/verso g_cpu (runner), la memoria passa dalle
 * funzioni m68k_read/write del runner: un solo modello di memoria.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "m68k.h"
#include "genesis_runtime.h"
#include "amiga_debug.h"
#include "amiga_codice.h"

/* --- il codice nuovo ----------------------------------------------------- */
extern uint64_t g_os_quadri;
int g_zool_interprete_puro;                 /* niente ritorni al nativo: per le prove */
/* game/funzioni_scoperte.toml (AGA) o game/funzioni_scoperte_<versione>.toml: da build/cmake, o accanto
 * all'eseguibile senza i sorgenti */
static void file_scoperte(char *b, size_t n, int qui) {
    const char *v = g_amiga_codice ? g_amiga_codice->nome : "aga";
    /* i sorgenti: game/ risalendo da build/cmake o da una sua sottocartella */
    static const char *const su[] = { "../../game/", "../../../game/" };
    for (int i = 0; i < 2 && !qui; i++) {
        snprintf(b, n, "%sfunzioni_scoperte%s%s.toml", su[i], strcmp(v, "aga") ? "_" : "", strcmp(v, "aga") ? v : "");
        FILE *f = fopen(b, "rb");
        if (f) { fclose(f); return; }
    }
    snprintf(b, n, "funzioni_scoperte%s%s.toml", strcmp(v, "aga") ? "_" : "", strcmp(v, "aga") ? v : "");
}

/* Aggiunge l'indirizzo prima della `]` finale, riscrivendo il file: resta sempre un
 * TOML valido anche se il gioco si ferma subito dopo.  funzione = 0: un salto calcolato,
 * che resta commentato (l'interprete lo esegue lo stesso). */
int genesis_game_instruction_hook(uint32_t pc);

void zool_scoperta(uint32_t pc, int funzione) {
    static uint8_t visti[0x1000000 / 8];
    if (pc & 1 || pc >= 0x1000000u || visti[pc >> 3] >> (pc & 7) & 1) return;
    visti[pc >> 3] |= (uint8_t)(1u << (pc & 7));
    /* il programma: AGA $1000-$55B5C, ECS $800-$7FFFF */
    int ecs = g_amiga_codice && !strcmp(g_amiga_codice->nome, "ecs");
    int programma = ecs ? pc >= 0x800u && pc < 0x80000u : pc >= 0x1000u && pc < 0x56000u;
    fprintf(stderr, "[nuovo] %s $%06X, ritorno $%06X\n", funzione ? "funzione" : "salto", pc,
            (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu);
    amiga_esame("[nuovo] %s $%06X%s", funzione ? "funzione" : "salto", pc, programma ? "" : " fuori dal programma");
    if (!programma) return;                  /* un puntatore sbagliato non e' codice */
    char nome[300];
    file_scoperte(nome, sizeof nome, 0);
    FILE *f = fopen(nome, "rb");
    if (!f) { file_scoperte(nome, sizeof nome, 1); f = fopen(nome, "rb"); }
    static char testo[1 << 18];
    size_t n = 0;
    if (f) { n = fread(testo, 1, sizeof testo - 1, f); fclose(f); }
    testo[n] = 0;
    char *fine = strrchr(testo, ']');
    if (!fine) fine = testo + snprintf(testo, sizeof testo, "[functions]\nextra = [\n");
    *fine = 0;
    f = fopen(nome, "wb");
    if (!f) return;
    fprintf(f, "%s%s0x%06X,  # ritorno $%06X, quadro %llu\n]\n", testo, funzione ? "  " : "  # salto: ", pc,
            (uint32_t)m68k_read32(g_cpu.A[7]) & 0xFFFFFFu, (unsigned long long)g_os_quadri);
    fclose(f);
}

/* --- bus di memoria: le funzioni del runner ----------------------------- */
static FILE *s_log_io;
static int s_log_io_aperto;
static void log_io(const char *tipo, unsigned int address, unsigned int value) {
    if (!s_log_io_aperto) { s_log_io_aperto = 1; s_log_io = getenv("ZOOL_LOG_IO") ? fopen("io.log", "w") : NULL; }
    if (s_log_io) fprintf(s_log_io, "%s %06X %04X\n", tipo, address & 0xFFFFFFu, value & 0xFFFF);
}
unsigned int m68k_read_memory_8(unsigned int address)  { return m68k_read8(address); }
unsigned int m68k_read_memory_16(unsigned int address) {
    unsigned int v = m68k_read16(address);
    if ((address & 0xFFFFFFu) >= 0xDFF000u && (address & 0xFFFFFFu) < 0xE00000u ||
        (address & 0xFFFFFFu) >= 0xBFD000u && (address & 0xFFFFFFu) < 0xC00000u)
        log_io("R", address, v);
    return v;
}
unsigned int m68k_read_memory_32(unsigned int address) { return m68k_read32(address); }
void m68k_write_memory_8(unsigned int address, unsigned int value)  { m68k_write8(address, value); }
void m68k_write_memory_16(unsigned int address, unsigned int value) {
    if ((address & 0xFFFFFFu) >= 0xDFF000u && (address & 0xFFFFFFu) < 0xE00000u ||
        (address & 0xFFFFFFu) >= 0xBFD000u && (address & 0xFFFFFFu) < 0xC00000u)
        log_io("W", address, value);
    m68k_write16(address, value);
}
void m68k_write_memory_32(unsigned int address, unsigned int value) { m68k_write32(address, value); }

static int s_pronto = 0;

static void prepara(void) {
    if (!s_pronto) {
        m68k_init();
        m68k_set_cpu_type(M68K_CPU_TYPE_68000);
        s_pronto = 1;
    }
}

/* g_cpu -> registri Musashi */
static void dentro(void) {
    prepara();
    /* prima SR: cambiare il bit S scambia A7 con l'altro stack */
    m68k_set_reg(M68K_REG_SR, g_cpu.SR);
    for (int i = 0; i < 8; i++) {
        m68k_set_reg(M68K_REG_D0 + i, g_cpu.D[i]);
        m68k_set_reg(M68K_REG_A0 + i, g_cpu.A[i]);
    }
    m68k_set_reg(M68K_REG_PC, g_cpu.PC);
}

/* registri Musashi -> g_cpu */
static void fuori(void) {
    for (int i = 0; i < 8; i++) {
        g_cpu.D[i] = m68k_get_reg(NULL, M68K_REG_D0 + i);
        g_cpu.A[i] = m68k_get_reg(NULL, M68K_REG_A0 + i);
    }
    g_cpu.SR = (uint16_t) m68k_get_reg(NULL, M68K_REG_SR);
    g_cpu.PC = m68k_get_reg(NULL, M68K_REG_PC);
}

/* Esegui al massimo `budget` cicli da `pc` e torna i registri al chiamante.
 * Il budget evita che un ciclo del gioco ci rinchiuda qui dentro: quando
 * scatta, il codice nativo riprende dal punto in cui siamo. */
void zool_interpreta(uint32_t pc, int budget) {
    prepara();
    g_cpu.PC = pc;
    dentro();
    m68k_execute((unsigned) (budget > 0 ? budget : 20000));
    fuori();
}

/* Esegui il codice da `pc` finche' non torna al chiamante: il chiamante ha gia'
 * spinto il ritorno, quindi e' finita quando A7 risale sopra quel punto. Le
 * chiamate di libreria restano al C e il tempo continua a passare. */
/* quanto lavoro fa ancora l'interprete, per punto di ingresso: alla fine di una
 * prova lo stampa zool_stampa_interprete().  L'obiettivo e' che resti vuoto. */
#define MAX_INGRESSI 4096
static struct { uint32_t pc; uint64_t volte, istruzioni; } s_ingressi[MAX_INGRESSI];
static int s_n_ingressi;

static int ingresso(uint32_t pc) {
    for (int i = 0; i < s_n_ingressi; i++) if (s_ingressi[i].pc == pc) return i;
    if (s_n_ingressi == MAX_INGRESSI) return MAX_INGRESSI - 1;
    s_ingressi[s_n_ingressi].pc = pc;
    return s_n_ingressi++;
}

void zool_stampa_interprete(void) {
    uint64_t tot = 0;
    for (int i = 0; i < s_n_ingressi; i++) tot += s_ingressi[i].istruzioni;
    fprintf(stderr, "[interprete] %d ingressi, %llu istruzioni, ultimo PC $%06X\n", s_n_ingressi,
            (unsigned long long)tot, s_pronto ? m68k_get_reg(NULL, M68K_REG_PPC) & 0xFFFFFFu : 0);
    for (int i = 0; i < s_n_ingressi; i++)
        fprintf(stderr, "[interprete] $%06X: %llu volte, %llu istruzioni\n", s_ingressi[i].pc,
                (unsigned long long)s_ingressi[i].volte, (unsigned long long)s_ingressi[i].istruzioni);
}

int zool_cd32(void);
int zool_cd32_sistema(uint32_t addr);

void zool_interpreta_fino_al_ritorno(uint32_t pc) {
    /* CD32: il sistema operativo finto (librerie, gestore del livello 3) non e' codice */
    if (zool_cd32() && zool_cd32_sistema(pc)) return;
    int voce = ingresso(pc & 0xFFFFFFu);
    s_ingressi[voce].volte++;
    g_dstat.interpretate++;
    uint32_t sp0 = g_cpu.A[7];
    int pila_caricata = 0;            /* l'ultima istruzione era lea <ea>,A7 o movea.l <ea>,A7 */
    g_cpu.PC = pc;
    dentro();
    for (;;) {
        fuori();
        if (g_cpu.A[7] > sp0) {
            /* non e' tornato: ha azzerato lo stack e salta altrove (il renderer
             * della gara).  Si prosegue nel codice tradotto, dove ci sono gli
             * agganci che srotolano il C.  Una pila caricata apposta non e' mai un ritorno, anche se
             * cade 4 byte sopra l'ingresso: il CD32 entra nel livello bonus da un oggetto con
             * jmp $25D86, che rimette A7 a $20444 (lea), e l'oggetto chiamato da $2630C l'aveva
             * a $20440: la partenza del livello finiva li' (schermo nero, gioco a meta') */
            uint32_t rit = m68k_read32(sp0) & 0xFFFFFFu;
            if (pila_caricata ||
                ((g_cpu.PC & 0xFFFFFFu) != rit && g_cpu.A[7] != sp0 + 6 && g_cpu.A[7] != sp0 + 4))
                call_by_address(g_cpu.PC & 0xFFFFFFu);
            return;
        }
        pila_caricata = 0;
        uint32_t ora = g_cpu.PC & 0xFFFFFFu;
        /* gli agganci del disco valgono anche qui; gli altri no (l'interprete esegue l'automodifica) */
        if (ora == 0x88A8u) genesis_game_instruction_hook(ora);
        if (ora == 0x521Cu || ora == 0x54CAu) {
            genesis_game_instruction_hook(ora);
            g_cpu.PC = m68k_read32(g_cpu.A[7]);
            g_cpu.A[7] += 4;
            dentro();
            continue;
        }
        s_ingressi[voce].istruzioni++;
        /* una chiamata esce dall'interprete: il codice gia' tradotto resta nativo, con i
         * suoi agganci, e quello nuovo torna qui passando per il miss (che lo registra) */
        uint16_t op = m68k_read16(ora);
        int chiamata = (op & 0xFFC0u) == 0x4E80u || (op & 0xFF00u) == 0x6100u;
        pila_caricata = (op & 0xFFC0u) == 0x4FC0u || (op & 0xFFC0u) == 0x2E40u;
        /* Il port ha uno stack solo, Musashi due: un gestore di interrupt nuovo finisce con un rte che
         * torna in modo utente, e A7 diventerebbe l'USP di Musashi, mai aggiornato.  Il rte si fa
         * qui; per gli altri cambi di SR (move to SR) l'altro stack si tiene uguale. */
        if (op == 0x4E73u) {
            g_cpu.SR = m68k_read16(g_cpu.A[7]);
            g_cpu.PC = m68k_read32(g_cpu.A[7] + 2);
            g_cpu.A[7] += 6;
            return;
        }
        m68k_set_reg(g_cpu.SR & 0x2000u ? M68K_REG_USP : M68K_REG_ISP, g_cpu.A[7]);
        g_cycle_accumulator += (uint32_t)m68k_execute(1);
        if (chiamata && (!g_zool_interprete_puro ||
                         (zool_cd32() && (m68k_get_reg(NULL, M68K_REG_PC) & 0xFFFFFFu) < 0x10000u))) {
            fuori();
            uint32_t dove = g_cpu.PC & 0xFFFFFFu;
            {
                uint32_t pila = g_cpu.A[7], ritorno = m68k_read32(pila);
                call_by_address(dove);
                if (g_rte_pending) return;
                if (g_cpu.A[7] == pila) g_cpu.A[7] += 4;   /* l'rts tradotto lascia il ritorno */
                g_cpu.PC = ritorno;
                dentro();
                continue;
            }
        }
        if (g_cycle_accumulator >= g_vblank_threshold) {
            fuori();
            uint32_t qui = g_cpu.PC;
            glue_check_vblank();
            g_cpu.PC = qui;
            dentro();
        }
    }
}

int zool_interpreta_pronto(void) { return s_pronto; }

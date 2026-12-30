/* zool_trucchi.c - i trucchi: nel launcher (sezione Mod, pacchetto "Trucchi") e nel menu in gioco.
 *
 * Le variabili del gioco (trovate confrontando la memoria fra una vita e l'altra):
 *   $1E770 byte  energia (3 colpi; $1E771 e' la copia mostrata nel pannello)
 *   $223D4 long  vite ($223D7 l'ultimo byte; $223DB la copia mostrata)
 *   $1586  word  tempo rimasto (decimale)
 *   $14F7  byte  mondo (0-5; 6 = livello bonus), $14F3 byte area (0-2): "AREA 1.1" = 0,0
 *   $21248 byte  area finita: lo accende l'uscita ($11B98), il ciclo di gioco lo legge ($D114)
 * La partenza da un altro mondo: la partita nuova ($6C94) prende il mondo da $67B4 a $6CA4;
 * l'aggancio a $6CAE lo cambia.
 * Le scelte stanno in trucchi.ini accanto all'eseguibile. */
#include "zool_indirizzi.h"
#include "zool_cielo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genesis_runtime.h"
#include "amiga_menu.h"
#include "recomp_launcher.h"

#define N_MONDI 6

static int s_energia, s_vite, s_tempo, s_mondo;     /* s_mondo: 0 = il primo (normale) */
static int s_salta;                                   /* richiesta dal menu: area finita */
static uint16_t s_tempo_fisso;
static int s_inerzia_off;                             /* l'opzione INERTIA del gioco, ricordata fra una partita e l'altra */

extern int g_zool_oggetti_50;                /* game/zool_spec.c */

static void leggi(void) {
    if (getenv("ZOOL_SENZA_TRUCCHI")) { g_zool_cielo = 0; return; }          /* il confronto con l'interprete: gioco originale */
    FILE *f = fopen("trucchi.ini", "r");
    if (!f) return;
    char r[128];
    while (fgets(r, sizeof r, f)) {
        int v;
        if (sscanf(r, "energia=%d", &v) == 1) s_energia = v != 0;
        else if (sscanf(r, "vite=%d", &v) == 1) s_vite = v != 0;
        else if (sscanf(r, "tempo=%d", &v) == 1) s_tempo = v != 0;
        else if (sscanf(r, "mondo=%d", &v) == 1) s_mondo = v >= 0 && v < N_MONDI ? v : 0;
        else if (sscanf(r, "oggetti50=%d", &v) == 1) g_zool_oggetti_50 = v != 0;
        else if (sscanf(r, "cielo24=%d", &v) == 1) g_zool_cielo = v != 0;
        else if (sscanf(r, "inerzia_off=%d", &v) == 1) s_inerzia_off = v != 0;
    }
    fclose(f);
}

static void scrivi(void) {
    FILE *f = fopen("trucchi.ini", "w");
    if (!f) return;
    fprintf(f, "energia=%d\nvite=%d\ntempo=%d\nmondo=%d\noggetti50=%d\ninerzia_off=%d\ncielo24=%d\n", s_energia, s_vite, s_tempo,
            s_mondo, g_zool_oggetti_50, s_inerzia_off, g_zool_cielo);
    fclose(f);
}

/* ------------------------------------------------------------ nel gioco */

/* a fine quadro, nello schermo di gioco (in_gioco dal motore del 16:9, game/zool_spec.c) */
extern uint64_t g_os_quadri;
void zool_trucchi_quadro(int in_gioco) {
    /* INERTIA nelle opzioni del gioco: si ricorda in trucchi.ini (il gioco la rimetteva ON a ogni avvio) */
    {
        uint32_t a = zool_ind()->inerzia_off;
        int off = a && m68k_read8(a) != 0;
        if (a && off != s_inerzia_off && !getenv("ZOOL_SENZA_TRUCCHI")) { s_inerzia_off = off; scrivi(); }
    }
    /* ZOOL_SALTA=q1,q2...: "Salta all'area successiva" a quei quadri (prove senza finestra) */
    const char *e = getenv("ZOOL_SALTA");
    for (const char *c = e; c && *c; c += strcspn(c, ",") + (c[strcspn(c, ",")] ? 1 : 0))
        if ((uint64_t)atol(c) == g_os_quadri) s_salta = 1;
    if (!in_gioco) { s_tempo_fisso = 0; s_salta = 0; return; }
    const zool_indirizzi_t *ind = zool_ind();            /* AGA, ECS o CD32 */
    if (s_energia && m68k_read8(ind->energia) < 3) m68k_write8(ind->energia, 3);
    if (s_vite && m68k_read32(ind->vite) < 5) m68k_write32(ind->vite, 5);
    if (s_tempo) {
        uint16_t t = m68k_read16(ind->tempo);
        if (t > s_tempo_fisso) s_tempo_fisso = t;        /* livello nuovo: il suo tempo pieno */
        else if (t < s_tempo_fisso) m68k_write16(ind->tempo, s_tempo_fisso);
    }
    if (s_salta) { m68k_write8(ind->area_finita, 0xFF); s_salta = 0; }
}

/* l'aggancio a $6CAE (partita nuova: il mondo appena preso da $67B4) */
void zool_trucchi_titolo(void) {
    /* ZOOL_MONDO=n[.a] (prove): la partita parte dal mondo n (0-5, 6 = il livello bonus), area a (0-2) */
    if (getenv("ZOOL_MONDO")) {
        const char *e = getenv("ZOOL_MONDO"), *punto = strchr(e, '.');
        m68k_write8(zool_ind()->mondo, (uint8_t)atoi(e));
        m68k_write8(zool_ind()->area, (uint8_t)(punto ? atoi(punto + 1) : 0));
        return;
    }
    if (!s_mondo) return;
    m68k_write8(zool_ind()->mondo, (uint8_t)s_mondo);
    m68k_write8(zool_ind()->area, 0);
}

/* ------------------------------------------------------------ menu in gioco */

static void v_energia(char *b, size_t n) { snprintf(b, n, "%s: %s", amiga_testo("Energia infinita", "Infinite energy"), AMIGA_SI_NO(s_energia)); }
static void a_energia(int v) { (void)v; s_energia = !s_energia; scrivi(); }
static void v_vite(char *b, size_t n) { snprintf(b, n, "%s: %s", amiga_testo("Vite infinite", "Infinite lives"), AMIGA_SI_NO(s_vite)); }
static void a_vite(int v) { (void)v; s_vite = !s_vite; scrivi(); }
static void v_tempo(char *b, size_t n) { snprintf(b, n, "%s: %s", amiga_testo("Tempo infinito", "Infinite time"), AMIGA_SI_NO(s_tempo)); }
static void a_tempo(int v) { (void)v; s_tempo = !s_tempo; scrivi(); }
static void v_mondo(char *b, size_t n) { snprintf(b, n, amiga_testo("Nuova partita dal mondo: %d  < >", "New game from world: %d  < >"), s_mondo + 1); }
static void a_mondo(int v) { s_mondo = (s_mondo + (v < 0 ? N_MONDI - 1 : 1)) % N_MONDI; scrivi(); }
static void v_salta(char *b, size_t n) { snprintf(b, n, "%s", amiga_testo("Salta all'area successiva", "Skip to the next area")); }
static void a_salta(int v) { if (v == 0) { s_salta = 1; amiga_menu_chiudi(); } }
extern int zool_in_gioco(void);
static int ok_salta(void) { return zool_in_gioco(); }

static void v_oggetti(char *b, size_t n) {
    snprintf(b, n, amiga_testo("Nemici: %s", "Enemies: %s"),
             g_zool_oggetti_50 ? amiga_testo("50 al secondo (fluidi)", "50 per second (smooth)")
                               : amiga_testo("25 al secondo (originale)", "25 per second (original)"));
}
static void a_oggetti(int v) { (void)v; g_zool_oggetti_50 = !g_zool_oggetti_50; scrivi(); }

static int ok_oggetti(void) { return zool_ind()->lista_oggetti != 0; }

static void v_cielo(char *b, size_t n) { snprintf(b, n, amiga_testo("Cielo: %s", "Sky: %s"),
             g_zool_cielo ? amiga_testo("sfumato a 24 bit", "24-bit gradient") : amiga_testo("originale", "original")); }
static void a_cielo(int v) { (void)v; g_zool_cielo = !g_zool_cielo; scrivi(); }

static const amiga_voce_menu_t s_voci[] = {
    { v_cielo, a_cielo, NULL },
    { v_oggetti, a_oggetti, ok_oggetti },
    { v_energia, a_energia, NULL },
    { v_vite, a_vite, NULL },
    { v_tempo, a_tempo, NULL },
    { v_mondo, a_mondo, NULL },
    { v_salta, a_salta, ok_salta },
};

void zool_trucchi_avvia(void) {
    leggi();
    zool_cielo_avvia();
    if (getenv("ZOOL_INERZIA_OFF")) s_inerzia_off = atoi(getenv("ZOOL_INERZIA_OFF")) != 0;   /* prove */
    if (zool_ind()->inerzia_off) m68k_write8(zool_ind()->inerzia_off, (uint8_t)(s_inerzia_off ? 1 : 0));
    amiga_menu_registra(0, s_voci, (int)(sizeof s_voci / sizeof s_voci[0]));
}

/* ------------------------------------------------------------ launcher (sezione Mod) */

#define PACCHETTO "zool-trucchi"
static const struct { const char *id, *nome, *descrizione; } s_feature[] = {
    { "energia", "Infinite energy", "Zool never loses energy when hit (falling off the map still costs a life)." },
    { "vite", "Infinite lives", "The lives never drop below 5." },
    { "tempo", "Infinite time", "The level timer stops." },
    { "partenza", "Start from another world", "A new game starts from the chosen world (area 1)." },
};
#define N_FEATURE ((int)(sizeof s_feature / sizeof s_feature[0]))
static const char *const s_mondi[N_MONDI] = {
    "Sweet world", "Music world", "Fruit world", "Tool world", "Toy world", "Fairground world" };

static int *attivo(int i) {
    switch (i) { case 0: return &s_energia; case 1: return &s_vite; case 2: return &s_tempo; }
    return NULL;
}
static int indice(const char *pkg, const char *id) {
    if (!pkg || strcmp(pkg, PACCHETTO)) return -1;
    for (int i = 0; i < N_FEATURE; i++) if (!strcmp(s_feature[i].id, id)) return i;
    return -1;
}

static int p_package_count(void *c) { (void)c; return 1; }
static int p_package_get(void *c, int i, RecompLauncherCModPackage *o) {
    (void)c;
    if (i != 0) return 0;
    memset(o, 0, sizeof *o);
    snprintf(o->id, sizeof o->id, PACCHETTO);
    snprintf(o->version, sizeof o->version, "1.0");
    snprintf(o->name, sizeof o->name, "Cheats");
    snprintf(o->author, sizeof o->author, "SirL0LL0");
    snprintf(o->description, sizeof o->description,
             "Cheats for Zool. They can also be changed in game (Esc or Start), where there is "
             "\"Skip to the next area\" too.");
    o->enabled = 1;
    return 1;
}
static int p_feature_count(void *c) { (void)c; return N_FEATURE; }
static int p_feature_get(void *c, int i, RecompLauncherCModFeature *o) {
    (void)c;
    if (i < 0 || i >= N_FEATURE) return 0;
    memset(o, 0, sizeof *o);
    snprintf(o->id, sizeof o->id, "%s", s_feature[i].id);
    snprintf(o->package_id, sizeof o->package_id, PACCHETTO);
    snprintf(o->package_version, sizeof o->package_version, "1.0");
    snprintf(o->package_name, sizeof o->package_name, "Cheats");
    snprintf(o->name, sizeof o->name, "%s", s_feature[i].nome);
    snprintf(o->author, sizeof o->author, "SirL0LL0");
    snprintf(o->description, sizeof o->description, "%s", s_feature[i].descrizione);
    snprintf(o->group, sizeof o->group, "Cheats");
    o->enabled = attivo(i) ? *attivo(i) : s_mondo != 0;
    o->option_count = i == 3 ? 1 : 0;
    return 1;
}
static int p_feature_option_get(void *c, const char *pkg, const char *f, int i, RecompLauncherCModOption *o) {
    (void)c;
    if (indice(pkg, f) != 3 || i != 0) return 0;
    memset(o, 0, sizeof *o);
    snprintf(o->id, sizeof o->id, "mondo");
    snprintf(o->label, sizeof o->label, "World");
    snprintf(o->value, sizeof o->value, "%d", s_mondo ? s_mondo + 1 : 2);
    snprintf(o->default_value, sizeof o->default_value, "2");
    o->type = RECOMP_MOD_OPTION_CHOICE;
    o->choice_count = N_MONDI - 1;                    /* dal secondo: il primo e' il gioco normale */
    return 1;
}
static int p_feature_choice_get(void *c, const char *pkg, const char *f, const char *opt, int i,
                                RecompLauncherCModChoice *o) {
    (void)c;
    if (indice(pkg, f) != 3 || strcmp(opt, "mondo") || i < 0 || i >= N_MONDI - 1) return 0;
    memset(o, 0, sizeof *o);
    snprintf(o->value, sizeof o->value, "%d", i + 2);
    snprintf(o->label, sizeof o->label, "%d - %s", i + 2, s_mondi[i + 1]);
    return 1;
}
static int s_mondo_scelto = 1;                        /* il mondo dell'opzione, anche a feature spenta */
static int p_feature_enable(void *c, const char *pkg, const char *f, int on) {
    (void)c;
    int i = indice(pkg, f);
    if (i < 0) return 0;
    if (attivo(i)) *attivo(i) = on != 0;
    else s_mondo = on ? s_mondo_scelto : 0;
    return 1;
}
static int p_feature_set_option(void *c, const char *pkg, const char *f, const char *opt, const char *v) {
    (void)c;
    if (indice(pkg, f) != 3 || strcmp(opt, "mondo")) return 0;
    int m = atoi(v) - 1;
    if (m < 1 || m >= N_MONDI) return 0;
    s_mondo_scelto = m;
    if (s_mondo) s_mondo = m;
    return 1;
}
static int p_commit(void *c, const char *img) { (void)c; (void)img; scrivi(); return 1; }
static const char *p_last_error(void *c) { (void)c; return ""; }
static int p_zero(void *c, const char *a, const char *b) { (void)c; (void)a; (void)b; return 0; }

static RecompLauncherCModProvider s_fornitore;

const RecompLauncherCModProvider *zool_trucchi_mods(const RecompLauncherCModProvider *base) {
    (void)base;
    leggi();
    if (s_mondo) s_mondo_scelto = s_mondo;
    memset(&s_fornitore, 0, sizeof s_fornitore);
    s_fornitore.package_count = p_package_count;
    s_fornitore.package_get = p_package_get;
    s_fornitore.feature_count = p_feature_count;
    s_fornitore.feature_get = p_feature_get;
    s_fornitore.feature_option_get = p_feature_option_get;
    s_fornitore.feature_choice_get = p_feature_choice_get;
    s_fornitore.feature_enable = p_feature_enable;
    s_fornitore.feature_set_option = p_feature_set_option;
    s_fornitore.remove_package = p_zero;
    s_fornitore.commit = p_commit;
    s_fornitore.last_error = p_last_error;
    s_fornitore.archive_extension = ".zoolmod";
    s_fornitore.archive_description = "Zool mod package (.zoolmod)";
    return &s_fornitore;
}

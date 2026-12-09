# Zool_AMIGA_Recomp — Zool (Amiga, Gremlin 1992) ricompilato per PC, con 16:9 vero

Note per Claude, iniziate il 07/12/2026. Rispondi in italiano. Commit in italiano, brevi, senza prefissi.

## Cos'e'
Port per ricompilazione statica di **Zool AGA** (A1200, 2 floppy: lo dicono la lista copper del gioco, con
BPLCON3/banchi/PF2OF/7 piani, e l'assenza di un percorso ECS) con la stessa catena delle altre
recomp Amiga dell'utente (RetroPortingToolkit / R.A.I.D.: m68k-recomp-core, recomp-ui ramo `amiga`,
toolchain `%LOCALAPPDATA%\retcomm\toolchains\cmake-clang-v1\latest\bin`).
**Obiettivo: 16:9 reale** (si vede piu' livello ai lati, con nemici veri), oltre al 4:3 originale.

Base: **SirL0LL0/FormulaOneGrandPrix_Amiga** (privato; `amigarecomp/` copiato dal suo main del 07/12):
e' il runner con piu' hardware (copper, bitplane EHB/HAM, sprite, blitter con linee e riempimento,
Paula, CIA) e il campo visivo largo (tappa 4). Altri riferimenti: RockStarAteMyHamsterRecomp (gioco senza
sistema operativo, `%USERPROFILE%\Downloads\RAMH traduzione`), TotalChaosAGA711Recomp
(`%USERPROFILE%\Downloads\VERSIONI CHAOS\TotalChaosV7.11\TotalChaosAGA711Recomp`, il runner piu' recente).

## Struttura
- `Dischi_Originali/` — i due IPF (dell'utente, ignorati da git: mai nel repository).
- `tools/zool_disco.py` — IPF → tracce decodificate (`build/dischi/zool1.trk`, `zool2.trk`, `zool1.cil0`).
  `tools/floppy.py` (lettore IPF di F1GP), `tools/crc_immagine.py`.
- `game/prepara_immagine.py` + `game/fungus.py` — l'immagine `build/zool_mem.bin` (1 MB, vettori SSP ``/PC ``,
  protezione del manuale tolta a ``).
- `game/zool_spec.c` — agganci (disco, cambio disco, jsr automodificato del VBlank), diagnostica.
  `game/zool_kit.c` stub al posto di AmigaOS/disco/traduzione di F1GP, `game/zool_musashi.c` interprete
  di riserva (aggiunge da solo le funzioni nuove a `game/funzioni_scoperte.toml`), `game/game.toml`.
- `amigarecomp/` — ricompilatore e runner da F1GP, gia' adattati: PAL (313 righe, 454 cicli), niente
  AmigaOS (tolti amiga_librerie/disco/lingue/esporta), dual playfield, `amiga_cia.c` (i due 8520 con timer,
  ICR, TOD; interrupt nel punto giusto del quadro), segnali del drive sul CIA-A, `AMIGA_LOG_LETTURE`.
- `external/` — sottomoduli m68k-recomp-core (`53fc7b4`), recomp-ui (`1f47fd8`, ramo amiga), musashi
  (`313ebf1`), gli stessi commit di F1GP.
- `documentazione/analisi.md` — **l'analisi**: dischi, catena di avvio, trackloader, video, piano 16:9.

## Comandi
```
python -I tools/zool_disco.py Dischi_Originali build/dischi
python -I game/prepara_immagine.py
$env:PATH="%LOCALAPPDATA%\retcomm\toolchains\cmake-clang-v1\latest\bin;$env:PATH"
cmake -S . -B build/cmake -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake
```
Prove senza finestra (da `build/cmake`, i dischi in `../dischi` o `ZOOL_DISCHI`): `AMIGA_QUADRI=n`,
`AMIGA_SCATTA=k` (bmp ogni k quadri; `tools/bmp_png.py` per vederli), `AMIGA_INGRESSI="f:2550,f:4000"`,
`AMIGA_TRACCIA=tutte:da:a` (ogni chiamata), `AMIGA_LOG_LETTURE=da:a` (letture di chip e CIA),
`ZOOL_LOG_DISCO=1`, `ZOOL_COPPER=quadro` (lista copper attiva). Con fuoco a 2550 e 4000 si arriva in gioco
(area 1.1). `AMIGA_CPU=0` (A500) si ferma nell'avvio: da capire.
Disassembler: `%USERPROFILE%\Downloads\VERSIONI CHAOS\ChaosV2.5d\Recomp\build\dis68k.exe <img> <base> <da> <a> 68000`.

## Stato (08/12/2026)
Primo avvio fatto (commit 032d20a): intro, titolo, cambio disco, area 1.1 giocabile.
Poi il video (non ancora committato):
- **I dischi sono Zool AGA**: il runner ora e' AGA (`g_amiga_aga`, `AMIGA_ECS=1` per tornare a ECS):
  tavolozza di 256 colori a 24 bit (banchi e LOCT di BPLCON3), fino a 8 piani, dual playfield con PF2OF,
  colori degli sprite da BPLCON4, VPOSR/DENISEID di Alice/Lisa.
- Sprite letti riga per riga dentro il copper (puntatori e colori cambiati a meta' schermo), sprite
  attaccati, priorita' BPLCON2.
- Copper: un WAIT con HP >= `$D4` vale dalla riga dopo (`WAIT $FFD7` prima delle righe oltre la 255,
  `WAIT $3AD7`); i puntatori dei bitplane sono a parole.
- Altro codice automodificante (vedi analisi.md): `$B82A` larghezza dei blit degli oggetti (era il
  disturbo a strisce), `$BC64` BLTSIZE, `$6CF6` divisore.  Il runner ha `amiga_hw_sostituisci_scrittura`.
- Diagnostica nuova: `AMIGA_SOLO_PF=1|2`, `AMIGA_LOG_COPPER=quadro`, `AMIGA_CONTA_REG=quadro`,
  `ZOOL_SMC=quadro` (scritture sul codice tradotto; serve `istruzioni.bin` accanto all'exe, si rifa' dai
  commenti `/* $xxxxxx */` del C generato).
- Gli IPF "Zool_AGA_Disk" aggiunti dall'utente l'08/12 hanno le stesse tracce, bit per bit, dei
  "Zool_Disk": sono tutti Zool AGA (accettati tutti e quattro da tools/zool_disco.py).
- **La larghezza della mappa e' scritta dentro 10 istruzioni** (codice automodificante, analisi.md):
  primo piano vuoto e telecamera sbagliata scrollando.  Ora il ricompilatore legge dalla memoria gli
  immediati dell'elenco `immediato_variabile` (amigarecomp/recompiler/src/salti_calcolati.h).
- Verifica: `python ../../tools/confronta_interprete.py 5300 "<ingressi>"` (da build/cmake): nativo
  contro Musashi, memoria identica.  `ZOOL_INTERPRETA=1` (tutto interpretato, ~25 quadri/s),
  `ZOOL_INTERPRETA_IRQ=1` (solo gli interrupt), `AMIGA_DUMP=da:a` (memoria di ogni quadro in dump/).
Provato dall'utente in finestra l'08/12: funziona, audio compreso.
Problemi aperti: cambi di registri a meta' riga (oltre al caso di fine riga), HAM8 non fatto,
`AMIGA_CPU=0` si blocca all'avvio.
Poi: launcher recomp-ui, lettura degli IPF dentro il programma, mappa del motore e 16:9.

## Attenzione
- Bash (Git for Windows) funziona dal 07/12/2026. Prima falliva il fork (`0xC0000142`) perche' Windows ha
  l'ASLR obbligatorio di sistema: gli exe di `C:\Program Files\Git\usr\bin` e `bin` ora ne sono esclusi
  (Set-ProcessMitigation, da amministratore). Se aggiornando Git compaiono exe nuovi e il fork torna a
  fallire, ripeti l'esclusione per quegli exe.
- Cancella solo con `Remove-Item -LiteralPath` su un percorso completo verificato.
- WinUAE (`E:\Emu\WINUAE`) e' dell'utente: chiedi prima di usarlo, non chiudere le sue istanze.

## 16:9, launcher, comandi (08/12/2026, non ancora committato)
**Un solo eseguibile** `ZoolRecomp.exe`: formato 4:3/16:9 nel launcher (interruttore Widescreen) o nel menu
in gioco (Esc, Pausa o Start, "Formato"), anche mentre si gioca; `formato_16_9` in impostazioni.ini, `AMIGA_FORMATO=1`
nelle prove, `ZOOL_CAMBIA_FORMATO=q1,q2` lo inverte a quei quadri.  16:9 = 416 px (48 in piu' per lato).
- Il C nasce dall'immagine 4:3; le costanti della larghezza (tabella `LARGO` in game/zool_spec.c: riga 176->224,
  piani, moduli, ritaglio e attivazione degli oggetti) le legge dalla memoria (`immediato_variabile`, ora anche
  per addi/subi/cmpi: patch CMake in amigarecomp/recompiler).  Valori larghi solo nello schermo di gioco (da
  $1CC4A finche' COP1LC e' $C334): la routine degli oggetti disegna anche nell'intro (righe da 176).
- Cambio in gioco a $BA1C (inizio del disegno degli oggetti): costanti, schermata nei 3 buffer, ripristini buttati.
- Tile in C, colonne da -3 a 24 ($1C614, $1C65E, $1C6AE, $1C6F6, $1CC4A); fuori mappa il tile 0 (da verificare a
  inizio/fine livello).  Buffer da $FC00 byte oltre un confine di 64 KB: $1CC0E scrive i puntatori interi al giro
  dell'anello.  Runner: `g_amiga_largo`, `g_amiga_riga_larga`, PF2 a giro (riga 80, periodo 40).
- Verifiche: 4:3 = interprete (0 byte diversi, 4400 quadri); 16:9 = il vecchio ZoolRecomp169 pixel per pixel;
  centro del 16:9 = 4:3 (build/confronta_centro.py); `AMIGA_SCATTA=n:da`.
- **IPF dentro il programma**: game/zool_dischi.c (tracce, FUNGUS, protezione, CRC dell'immagine).  Si avvia
  da un IPF (argomento o launcher): cerca i 2 dischi nella sua cartella.  zool_mem.bin e .trk servono solo alle prove.
- **Launcher** recomp-ui (sottomodulo, ramo `amiga` del fork SirL0LL0: RetroPortingToolKit/recomp-ui master non
  ha il profilo Amiga), `ZOOL_LAUNCHER=ON`, profilo game/zool_profilo.h.
- **Comandi**: azioni di Zool (amiga_ingressi.h, VERSIONE_TASTI 5): su/giu'/sx/dx, Fuoco, Salto (= su; Spazio,
  pulsante B).  Il gioco legge solo i joystick ($DFF00A), niente tastiera ne' secondo pulsante.
- **Opzioni del titolo**: lo Spazio dell'Amiga ($40) apre "GAME SETTINGS"; azione Opzioni (Spazio, Select del
  joypad), Salto della tastiera su Alt.  game/zool_scritta.c riscrive "PRESS SPACE FOR OPTIONS" del logo
  (lista $8580, righe 83-91) in "SPACE OR SELECT FOR OPTIONS", con le lettere prese dalla scritta stessa (CRC).
- **GPU**: NvOptimusEnablement/AmdPowerXpressRequestHighPerformance nell'exe (GPU dedicata, G-Sync).
- **Salto su pulsante**: se l'azione Salto ha un pulsante del joypad, il "su" del joypad (croce e levetta) non
  salta piu' (quello della tastiera si').
- **Trucchi** (game/zool_trucchi.c): sezione Mod del launcher (pacchetto "Cheats") e menu in gioco; trucchi.ini.
  Variabili: energia $1E770 (3), vite long $223D4, tempo $1586, mondo $14F7 (0-5, 6 bonus), area $14F3 (0-2),
  area finita $21248 (uscita $11B98, letta da $D114).  Partenza da un mondo: aggancio $6CAE (partita nuova,
  mondo da $67B4).  Prove: `ZOOL_SALTA=quadri`.  Diagnostica: `ZOOL_OSSERVA=indirizzo` (scritture della CPU),
  `AMIGA_DUMP=da:a:passo`.
- **50 fps**: il gioco scorre GIA' a 50 al secondo.  Il ciclo ($6DB0-$723C) aspetta due VBlank per giro, ma
  fa due mezzi passi di telecamera e Zool (prima e dopo $6E22, che salva i valori del primo in $1520/$151E/
  $1526/$152A/$152C/$1516/$1518); accende $14EF e nel secondo VBlank $F75E rifa' lista copper ($1C8F4) e
  sprite ($BD64) con quei valori.  Solo i nemici (bob) vanno a 25.  Togliere un'attesa raddoppia la velocita'.
  Un'interpolazione aggiunta sopra e' stata provata e tolta (doppiava il mezzo passo).
- **Oggetti a 50 al secondo** (zool_spec.c, `oggetti50` in trucchi.ini e menu): nel secondo quadro del giro (il
  gioco aspetta a $6DB0, hook $6DB0/$6DB6), prima del disegno e su una copia della memoria: $BA94 con
  $1A42/$1A3E scambiati cancella gli oggetti dal buffer mostrato, scorrimento del mezzo passo, oggetti a meta'
  fra la posizione disegnata (registrata a ogni $BA1C) e la nuova, $BA1C; dopo il disegno la memoria torna.
  Richiamate del runner `g_amiga_prima_del_disegno` / `g_amiga_dopo_il_disegno`.
- **Musica ed effetti insieme** (game/zool_musica.c, lettore ProTracker in C; `musica_effetti` in trucchi.ini):
  $14FC = 0 effetti, 1-4 brano (tabella $8778, file del disco 1).  Hook $8714 (inizio partita): suona il modulo e
  mette il gioco in modalita' effetti; $7CC8 (titolo): ferma e rimette $14FC.  `g_amiga_audio_extra` in
  amiga_paula.c; Paula ora col clock audio PAL (3.546.895).  Prove: `ZOOL_BRANO=n`, `AMIGA_WAV=file`.
  $9D38 = opzione SPEED (FAST salta la seconda attesa del ciclo: doppia velocita').
- CPU sempre veloce (A1200): niente voce nel menu ne' chiave `cpu` in impostazioni.ini (una vecchia diceva 0,
  l'A500, e rompeva anche il confronto con l'interprete); `AMIGA_CPU=0` solo per prove.  Diagnostica: `ZOOL_SENZA=scritta,oggetti,musica`.
  Menu in gioco: "ZOOL - PAUSA" (dal nome del GameSpec).
- **Opzioni del titolo**: la riga MUSIC salta EFFECTS (hook $9DCC: uno 0 diventa il brano dall'altra parte del
  giro); effetti sempre, il brano scelto (di partenza ROCK) lo suona zool_musica.c.  $14FC si tocca solo nelle
  opzioni e a $8714: il gioco lo legge anche fuori partita ($D9E0, $DA94).
- **Pulsante Salto** (filtro_salto + stato_zool, `g_amiga_filtro_salto(premuto, su, &orizzontale)`): una pressione conta
  solo se comincia a terra o attaccato a una parete.  "Su" tenuto finche' premuto, spento quando Zool dopo essere
  salito scende.  Parete: $1E4DC = $FF (fotogramma $67AC $2F/$30 parete a destra, $31/$32 a sinistra).  Dalla parete
  la direzione opposta solo finche' si e' staccato (8 pixel o 10 quadri), poi il giocatore si gira (si sale la parete);
  premuto in aria poco prima di attaccarsi (20 quadri) parte quando Zool e' sulla parete.  Sulla parete la croce opposta
  da sola non stacca (orizzontale +-2 = direzione vietata); il su della tastiera li' conta come un salto.  In aria
  $1E49D != 0.  Fermo sulla parete Zool resta attaccato (provato dall'utente).  Il "su" del joypad e' spento se il
  Salto ha un pulsante, solo in partita (`g_amiga_in_gioco`).  Nelle prove `j` scrive il joystick diretto (salta il
  filtro): per il filtro i tasti veri `S80` sx, `S79` dx, `S82` su, `S226` Salto.
- **Savestate** (amigarecomp/runner/amiga_stato.c, `stato_<slot>.sav`): F5 salva, F9 carica, menu "Salva/Carica stato"
  con lo slot 1-9.  Si fa solo a $6DB0 (jsr dell'attesa del VBlank nel ciclo di gioco), dove lo stack del C e' sempre
  lo stesso; si carica solo se A7 e' uguale.  Memoria, g_cpu, contatori di ciclo, chip custom, CIA, Paula, variabili
  degli agganci (zool_spec stato_gioco; il brano riparte se diverso).  Prove: `W:quadro`/`R:quadro` in AMIGA_INGRESSI
  (memoria identica dopo il caricamento, 4:3 e 16:9).  Le prove senza finestra vogliono zool_mem.bin e SDL2.dll accanto.
- **Barra in alto in 16:9** (barra_larga, dopo il disegno): nelle righe della barra i 48 pixel per lato ripetono le
  8 colonne di motivo viola del bordo (passo 8).  Tolta la voce "Campo visivo" (era il 3D di F1GP).
- **Launcher (sottomodulo recomp-ui, da riportare nel fork)**: in launcher_binds.c la cattura di tasti e pulsanti
  per il profilo "amiga" con settings_bindings va in m->s.player_key_bind/player_pad_bind (prima finiva nel
  keybinds.ini SNES o da nessuna parte: la rimappatura si perdeva).  Prove: LNG_SCRIPT + LNG_TEST_HIDDEN.
- Menu in gioco: Esc, Pausa o Start/Guide del joypad; il mouse non lo comanda (niente cursore).  Alla chiusura cio' che e' ancora premuto
  non arriva al gioco finche' non si rilascia (amiga_ingressi_dopo_menu: col Salto su A, Zool saltava).  Voce "Finestra: xN" (da x1 alla piu' grande che sta
  nel desktop, solo in finestra; `scala` in impostazioni.ini).
- tools/confronta_interprete.py forza il 4:3 (AMIGA_FORMATO=0) e ignora trucchi.ini (ZOOL_SENZA_TRUCCHI=1): l'interprete
  non chiama gli agganci, quindi 16:9 e trucchi cambierebbero solo la partita nativa.  `ZOOL_SENZA=salto,barra,...`.
- **Vsync** (amiga_glue.c, `vsync` in impostazioni.ini, menu e launcher: si'/no/adattivo, di partenza si'): con un
  monitor a un multiplo di 50 Hz (50, 100, 150...) l'intervallo di scambio e' quel multiplo e il ritmo lo da'
  il vsync; con altri (60, 144...) resta il timer a 50 Hz e il vsync toglie solo il tearing.
- **Altre versioni**: "Zool 1 (Gremlin) A/B.adf" e' un ECS rimasterizzato (bootblock con trackdisk: $50000 da
  $DB000, $60000 da $D4E00, jmp $50000): altro eseguibile.  Il CD32 (bin/cue): AmigaDOS, eseguibile `zool`
  (1,2 MB), intro CDXL `introham.xl` col lettore `cdgsxl`, musica sulle tracce audio 2-12.
Da fare: inizio e fine dei livelli, sprite con HSTART oltre $1FF, altri mondi/boss/bonus, versioni ECS e CD32.
Anche: DIWSTRT a meta' schermo e' solo una maschera: "push fire to start" lampeggia giusta.

## Tutte le versioni: ECS, AGA, CD32 (dal 09/12/2026)
Scelte dell'utente: recomp complete di tutte e tre, **un solo eseguibile** che riconosce la versione dal file
(IPF = AGA, ADF = ECS, cue/bin = CD32).  Commit e3a06ee = tutto il lavoro AGA fino ai savestate.
**Impianto multi-versione (fatto, non committato)**: CMake `zool_codice(v immagine toml immediati scoperte)` genera il
C di ogni versione in build/cmake/generato_<v>, lo compila in una libreria (con amigarecomp/runner/amiga_codice_versione.c)
e ne rinomina tutti i simboli `<v>_...` (tools/rinomina_simboli.cmake, llvm-nm + llvm-objcopy --redefine-syms).
Il runner (amiga_codice.h/.c, codici_versioni.c generato) sceglie la versione: dal disco (`amiga_disco_versione(crc)`
in game/zool_dischi.c) o dal CRC di un'immagine pronta; `call_by_address`/`game_dispatch_table_size` passano alla
versione scelta.  Il livello del gioco e' unico: zool_spec.c passa a game/zool_ecs.c se `zool_ecs()`.
Immediati automodificanti per versione: game/immediati_<v>.txt (variabile AMIGARECOMP_IMMEDIATI al ricompilatore).
Funzioni scoperte: game/funzioni_scoperte.toml (AGA), funzioni_scoperte_ecs.toml.  AGA identico a prima (memoria uguale).
**ECS** (game/zool_ecs.c, game_ecs.toml, immediati_ecs.txt): immagine da game/zool_ecs_immagine.c (anche tools/ecs_immagine,
build/ecs_mem.bin, CRC nel C): bootblock e caricatore rifatti in C, i due decompressori con Musashi, poi i ritocchi che
$800 fa al gioco ($72DA bra, $5850 rts, $5908 jmp $84C) e la protezione ($7328 nop): ingresso $1002.  All'avvio: COP1LC
= $703A0 (la lista del caricatore: senza, il copper parte da 0 e scrive spazzatura anche in INTENA), DMA/interrupt
spenti, ExecBase finta con 1 MB di chip (con 512 KB il gioco scrive sopra la directory a $70000).  Disco: $876 (D1
settori dal settore D0; ogni traccia originale da $1800 = 12 settori dell'ADF) copia da g_zool_tracce; $8BA2 = il
disco chiesto ($8ABC).  VBlank: jsr automodificato $ACDA (hook $14CC0).  Addi/subi/cmpi: $B63C, $1ADDA, $1ADE8, $1C712.
Prove: `ZoolRecomp.exe ../ecs_mem.bin` con `ZOOL_ECS_ADF=<cartella degli ADF>`; fuoco a 300, 800, 1400, 2000, 2800,
3100... (titolo, disco 2, Get Ready).  Arriva a titolo, record, demo e partita.  `tools/trova_indirizzi.py aga.bin altra.bin
indirizzi` ritrova gli indirizzi AGA.  AMIGA_LOG_INTENA=1 (runner): ogni scrittura di INTENA.
ECS sistemato (10/12): la protezione col manuale si salta nell'immagine (attesa del fuoco $705E nop, $7062 jmp $732E =
AGA $6C30): il gioco arriva da solo al titolo.  Barra in alto e in basso, nuvole: sprite "manuali" scritti dal copper
riga per riga e riusati piu' volte nella stessa riga (runner amiga_hw.c, sprite_registro: DATA arma, CTL spegne, POS
dopo DATA = una copia).  Cielo: $1CCE6 scrive il colore della sfumatura nell'immediato di $1CE28 (immediati_ecs.txt).
Oggetti in due larghezze ($B3E8/$B41E): BLTAFWM/BLTCMOD/BLTDMOD/BLTSIZE ($B6E0, $B712, $B71A, $B7B4) tra gli immediati,
scorrimenti lsl riscritti a $B566/$B614/$B67E (agganci all'istruzione dopo: $B568, $B616, $B680).  Trovati con
ZOOL_SMC e il confronto delle istruzioni tradotte fra immagine e memoria in partita (AMIGA_DUMP).
Prove (dall'ADF, con impostazioni.ini e disco=...A.adf): fuoco a 600, 1000, 1400, 1800 -> partita intorno a 2100.
Da fare ECS: overlay a $D75A caricato dal disco (uguale all'immagine nel livello 1, da verificare negli altri), 16:9, salto,
oggetti a 50, musica, trucchi.
**Launcher, scelta della versione**: il menu "Versione" e' l'elenco dei dischi del launcher (GameInfo.discs): una voce per
versione compilata (g_amiga_codici) con il primo disco trovato di quella versione (`amiga_disco_cerca_versione`); "Gioca"
avvia quel file e il runner riconosce la versione dal CRC.  Si preseleziona la versione di `disco` in impostazioni.ini.
File accettati *.ipf e *.adf.  Nel sottomodulo recomp-ui (fork, da committare): GameInfo.disc_selection_label ("Version")
e disc_browse_no_number in fondo alla struttura, il menu anche sui sistemi a CRC (non solo con la verifica dei CD).
Prove del launcher da build/<cartella> (cosi' ../../Dischi_Originali trova i dischi): LNG_TEST_HIDDEN=1
AMIGA_SOLO_LAUNCHER=1 LNG_SCRIPT="wait:30;click:216,543;wait:10;click:150,619;shot:x.png;click:970,818;quit".
**CD32** (game/zool_cd32.c, zool_cd32_disco.c, game_cd32.toml): il CD si riconosce dal CRC del .cue (CC517093) o, se
diverso, dall'eseguibile `zool` (41398958) letto dalla traccia 1 (ISO9660).  Immagine = `zool` rilocato a $20000 in 2 MB
(tools/cd32_immagine.c, build/cd32_mem.bin, CRC 1C847948).  Sistema operativo finto: basi exec $3000, lowlevel $4000,
dos $5000, graphics $6000, nonvolatile $7000 con la tabella dei salti vuota; le chiamate arrivano a al_miss
(dispatch_override) -> zool_cd32_sistema.  Livello 3 = gestore finto $9800 (chiama le routine di AddVBlankInt, RTE).
dos legge i file dal CD; WaitTOF = amiga_glue_salta_al_quadro; ElapsedTime dal tempo emulato (con 0 il gioco crede di
essere NTSC e mostra l'avviso).  cd.device: CD_PLAYTRACK (37, io_Offset traccia, io_Length quante) suona il file
della traccia dal .cue nel mixer (g_amiga_audio_extra, 44,1 -> 48 kHz); CheckIO "non finito" finche' suona, AbortIO
la ferma, CD_PAUSE (40).  Joypad (ReadJoyPort, letto dal VBlank $2AB6C): verde = fuoco ($204EE), rosso = salto ($204F0),
Play = pausa ($204EF); azioni del runner Fuoco/Salto/Opzioni (g_amiga_azione, amiga_ingressi.h); il Salto non fa "su".
Il jsr automodificato del VBlank: $2ABD4, operando $2ABD6, aggancio $3538C (senza, "Prepare yourself" non finisce).
Prove: `ZoolRecomp.exe ../cd32_mem.bin` con ZOOL_CD32_CUE=<.cue>, ZOOL_LOG_OS=1, ZOOL_INTERPRETA=1 (le chiamate al sistema
restano in C); fuoco a 350, 700, 1100, 1600, 1700: titolo, Prepare yourself, Get ready, partita.  AMIGA_WAV per la musica.
Codice automodificante del CD32: quasi tutto tolto da chi l'ha fatto (la larghezza della mappa si legge dalla memoria,
`divu.w $3B364`: le istruzioni vecchie restano dopo un rts come contenitori, e le scritture "dentro i lea" vanno li').
Restano, come nell'AGA: jsr del VBlank ($2ABD4), finestra degli oggetti ($3B30A/$3B318, agganci $3B30E/$3B31C), limite
della mappa ($3CC56, aggancio $3CC60), movea.l #tabella $3BD7E (immediati_cd32.txt).  Trovati con ZOOL_SMC (istruzioni.bin
dai commenti di generato_cd32) e con la ricerca delle scritture dentro gli immediati.  Verifica: nativo = interprete
(ZOOL_INTERPRETA=1) dal quadro 1000 al 2400, salvo la pila e $25B04 (A7 salvato all'avvio).
Record: nonvolatile GetCopyNV/StoreNV su cd32_zool_highscores.nv accanto all'eseguibile (260 byte da $228D8);
il caricamento provato, il salvataggio no.
Intro CDXL (zool_cd32.c, intro_cdxl, prima del gioco come `cdgsxl introham.xl xlspeed 150 ham`): 400 blocchi da 24584
byte (intestazione PAN 32, tavolozza 32 = 16 colori, 6 piani 224x140 contigui, 1000 byte di audio 8 bit mono); 12,5
fotogrammi/s = 4 quadri ciascuno, audio a 12500 Hz nel mixer.  Mostrata dall'hardware emulato: lista copper HAM6 a $1BF000,
piani 320x256 a $1C0000 con il fotogramma al centro.  Il fuoco la interrompe (e non arriva al gioco); ZOOL_SENZA_INTRO=1.
Da fare CD32: 16:9, oggetti a 50, trucchi.
Ricorda all'utente: le modifiche del sottomodulo recomp-ui (launcher_binds.c, menu delle versioni) vanno committate nel suo fork.

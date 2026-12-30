# Zool_AMIGA_Recomp — Zool (Amiga, Gremlin 1992) ricompilato per PC, con 16:9 vero

Note per Claude, iniziate il 07/12/2026. Rispondi in italiano. Nel repository solo inglese (commit, README, note delle release): commit brevi, senza prefissi.
Repository: https://github.com/SirL0LL0/Zool_AMIGA_Recomp (pubblico), release v1.0 del 10/12/2026 (zip win64: exe, SDL2.dll, assets, README.txt).
Ultima release: v1.5.2 del 30/12/2026 (savestate chiesti fuori dalla partita); v1.5.1 del 30/12/2026 (menu in gioco in italiano o inglese); v1.5 del 29/12/2026 (zoom, cielo a 24 bit, salto da tastiera, menu; ECS finito dall'utente).

## Cos'e'
Port per ricompilazione statica di **Zool AGA** (A1200, 2 floppy: lo dicono la lista copper del gioco, con
BPLCON3/banchi/PF2OF/7 piani, e l'assenza di un percorso ECS) con la stessa catena delle altre
recomp Amiga dell'utente (RetroPortingToolkit / R.A.I.D.: m68k-recomp-core, recomp-ui ramo `amiga`,
toolchain `%LOCALAPPDATA%\retcomm\toolchains\cmake-clang-v1\latest\bin`).
**Obiettivo: 16:9 reale** (si vede piu' livello ai lati, con nemici veri), oltre al 4:3 originale.

Base: **SirL0LL0/FormulaOneGrandPrix_Amiga** (privato; `amigarecomp/` copiato dal suo main del 07/12):
e' il runner con piu' hardware (copper, bitplane EHB/HAM, sprite, blitter con linee e riempimento,
Paula, CIA) e il campo visivo largo (tappa 4). Altri riferimenti: RockStarAteMyHamsterRecomp (gioco senza
sistema operativo), TotalChaosAGA711Recomp (il runner piu' recente).

## Struttura
- `originals/` — i dischi originali dell'utente, una cartella per uscita (ignorata da git: mai nel repository).
  Prima si chiamava `Dischi_Originali/`.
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
python -I tools/zool_disco.py "originals/Zool (1992)(Gremlin)[0893]" build/dischi
python -I game/prepara_immagine.py
python -I tools/zool_disco.py "originals/Zool (1992)(Gremlin)[compilation Award Winners Gold Edition][2426]" build/dischi_ecs
python -I game/prepara_immagine.py --ecs
$env:PATH="$env:LOCALAPPDATA\retcomm\toolchains\cmake-clang-v1\latest\bin;$env:PATH"
cmake -S . -B build/cmake -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake
```
Prove senza finestra (da `build/cmake`, i dischi in `../dischi` o `ZOOL_DISCHI`): `AMIGA_QUADRI=n`,
`AMIGA_SCATTA=k` (bmp ogni k quadri; `tools/bmp_png.py` per vederli), `AMIGA_INGRESSI="f:2550,f:4000"`,
`AMIGA_TRACCIA=tutte:da:a` (ogni chiamata), `AMIGA_LOG_LETTURE=da:a` (letture di chip e CIA),
`ZOOL_LOG_DISCO=1`, `ZOOL_COPPER=quadro` (lista copper attiva). Con fuoco a 2550 e 4000 si arriva in gioco
(area 1.1). `AMIGA_CPU=0` (A500) si ferma nell'avvio: da capire.
Disassembler: `dis68k.exe <img> <base> <da> <a> 68000` (variabile DIS68K per tools/trova_istruzioni.py; SDL2: -DZOOL_SDL2_DIR o SDL2_DIR).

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
Prove del launcher da build/<cartella> (cosi' ../../originals trova i dischi): LNG_TEST_HIDDEN=1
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
**Migliorie su ECS e CD32 (10/12)**: game/zool_indirizzi.c/.h = le variabili per versione (energia, vite, tempo, mondo, area,
area finita, aggancio del mondo, in aria, parete, fotogramma, x/y, brano, tabella dei brani, oggetti a 50), ritrovate con
tools/trova_variabili.py (istruzioni AGA che le usano, ritrovate per firma) e in partita (dump).  Lista di gioco: AGA $C334,
ECS $C14C, CD32 $2C1A6 (zool_in_gioco).  zool_spec.c: zool_quadro_comune (stato di Zool e trucchi), zool_installa_salto,
zool_musica_aggancio, zool_oggetti_aggancio/zool_installa_oggetti, chiamati da zool_ecs.c/zool_cd32.c.
- Trucchi: ECS e CD32 (partenza dal mondo: agganci ECS $73C2, CD32 $25D7C).  Provati mondo 2, energia/vite/tempo, salta area.
- Pulsante Salto: ECS come l'AGA (66/100 pixel, niente salti ripetuti).  CD32: il pulsante rosso del gioco.
- Musica ed effetti: ECS (agganci $8A0E partita, $8320 titolo, $9BEE opzioni; brano $1470, tabella $8A72); il CD32 ha gia'
  la musica dal CD e gli effetti da Paula.
- Oggetti a 50: CD32 (disegno $2B7E4, cancellazione $2B864, attesa $25F48/$25F4E, mezzo passo $2047A...); anche i savestate
  del CD32 a $25F48.  ECS: vedi sotto (16:9 e 50 dell'ECS).
**16:9 del CD32 (fatto)**: zool_spec.c ha il 16:9 per versione (struct zool_largo, LG(): LARGO_V_AGA / LARGO_V_CD32):
tabella delle costanti (LARGO_CD32, anche in immediati_cd32.txt), routine dei tile ($3CF6A posizione, $3CFDA, $3D09A),
agganci ($3CD98/$3CDE0 colonne, $3CF2E/$3CE84 righe, $3D4BC schermata, $3D472 anello: widescreen_site in game_cd32.toml),
variabili (mappa $4461C, pos $209B4/$209B8, w $42A5A, limite $3CC58, scroll $20480, mostrato $209D0), buffer $20006 +
$52600/$62700/$72800, ripristini $24FC4/$25564, tile vuoto $9F00.  Moduli dei piani del gioco a $2C36C/$2C370 (quelli a
$2C29A sono della barra).  zool_cd32.c chiama zool_largo_aggancio/avvia/quadro.  Provato: gioco, scorrimento, cambio in
gioco (ZOOL_CAMBIA_FORMATO).  AGA 16:9 identico a prima.  Il centro del 16:9 non resta uguale al 4:3 col movimento
(succede anche nell'AGA: piu' oggetti attivi, l'anello verticale cambia fase).  tools/trova_istruzioni.py ritrova
un'istruzione AGA in un'altra immagine per testo disassemblato.  ZOOL_OSSERVA ora stampa anche le scritture del blitter.
**16:9 e 50 dell'ECS (10/12)**: LARGO_V_ECS in zool_spec.c (lo stesso motore, +$264 dall'AGA: posizione $1C992, tile
$1C9FC/$1CAB6, colonne $1C878/$1C8C2, righe $1C95A/$1C912, schermata $1CF08 con D7, disegno $B7D8; mappa $23B4C, pos
$2106/$210A, w $2205E, limite $1C70A, scroll $148C; 4 piani senza dual playfield, gioco dalla riga $2C).  Il giro dell'anello
($21C0, copiato in uno spazio da 32 byte della lista) scrive solo la meta' bassa dei puntatori: in 16:9 i tre buffer vanno a
$100000/$110000/$120000 (memoria a 2 MB in zool_ecs_avvia, il gioco ne vede 1), costanti dei buffer nella tabella, $211C/$2120
spostati da scrivi_tabella (sposta_buffer), i lea $72700 dei tile cambiati agganciati ($19C28, $1B054, $1B5F8).  $7CCA e $9120
(altri schermi) restano coi buffer di sempre; al disegno degli oggetti fuori dalla lista del gioco la tabella torna stretta.
L'ECS scorre GIA' a 50 (BPLCON1 cambia a ogni quadro: $7524 salva il mezzo passo, il VBlank $FD14 con $1463 lo usa); solo gli
oggetti a 25.  Oggetti a 50 ECS: lista $226A, attesa $74BC/$74C2 (il quadro di mezzo, coi buffer gia' scambiati a $781E:
senza_scambio), x2/y2 del mezzo passo copiati a $7574 in $1FFF00/$1FFF02.  Savestate ECS a $74BC (provati).  Provati:
16:9, cambio in gioco, vita persa e ripartenza, oggetti a 50; ECS 4:3 identico a prima, AGA e CD32 identici a prima.
tools/striscia.py: quadri ritagliati uno sotto l'altro.
**Formato schermo nel launcher (10/12)**: recomp-ui upstream aveva tolto la riga del formato dalla sezione Video (ora
nell'overlay in gioco, che noi non usiamo): nel fork draw_screen_format_row (launcher_imgui.cpp, tendina "Formato schermo":
4:3 / 16:9 / Adattivo, traduzioni in launcher_i18n.cpp).  Runner: `formato_16_9` = 0, 1 o 2 (adattivo = 16:9 se il monitor
della finestra e' piu' largo di 3:2, ricontrollato ogni 25 quadri), Settings.adaptive_view, menu in gioco a tre voci,
AMIGA_FORMATO=0/1/2.
**ECS, titolo e barra (10/12)**: la scritta "SPACE OR SELECT FOR OPTIONS" anche nell'ECS (zool_scritta.c: stessa grafica e
CRC, lista $8862, puntatori $888C/$8890, chiamata da zool_quadro_comune).  Barra dei punti: la riga piu' bassa delle cifre
sfarfallava perche' a fine riga $3E il copper rimette i colori degli sprite del gioco (1A6/1AA-1AE) dopo le copie manuali;
il runner applicava i colori a tutta la riga.  Ora ogni copia di uno sprite manuale tiene i colori del momento in cui e'
scritto DATA (e quelli di inizio riga, se resta armato): sprite_colori_attuali in amiga_hw.c.  AGA e CD32 identici a prima.
Prime cifre (SC e i primi due zeri, x $43/$52): nelle ultime righe il copper le prepara a fine della riga prima (dopo
WAIT $xxA4), e il runner le disegnava subito (una riga in anticipo).  Ora s_pennello (HP dell'ultimo WAIT x2 + 8 per MOVE)
dice se uno sprite manuale e' armato dopo il suo HSTART (man_tardi: si vede dalla riga dopo, dove conta come copia) e un
DATA scritto dopo che il pennello l'ha passato tiene la copia di prima (le cifre di destra a fine $3E).
**Salto, atterraggio in salita (10/12)**: atterrando su una piattaforma mentre sale (pulsante tenuto) Zool ripartiva una
volta: il salto da terra del gioco (AGA $F612, ECS $FBC8, CD32 $3031C) toglie "in aria" e riparte nello stesso tick se il
su e' tenuto, quindi "in aria" a fine quadro non si vede mai a 0.  Aggancio al controllo del su (AGA $F61E flag $10E0, ECS
$FBD4 flag $1C6A): zool_salto_a_terra spegne il flag se il salto di questa pressione e' gia' partito (s_salto_stato 1 e
salito) e passa ad "aspetta il rilascio".  ZOOL_LOG_SALTO=1 (quando blocca), =2 (ogni passaggio).  CD32 non toccato.
**Musica e introduzione del livello (10/12)**: il brano partiva all'inizio partita ($8714 AGA, $8A0E ECS) e si sovrapponeva
all'introduzione che il gioco suona su "Prepare yourself"/"Get ready" (ECS: quadri 625-1010 con fuoco a 600).  Ora avvia_brano
lo mette in pausa e musica_quadro (ogni quadro, AGA ed ECS) lo fa ripartire dall'inizio quando si entra nello schermo di gioco
(zool_in_gioco) e lo ferma dopo 10 quadri fuori: riparte a ogni livello e dopo una vita persa.  zool_musica_pausa/ricomincia
in zool_musica.c.  Verificato sul WAV: fino all'inizio del gioco l'audio e' identico a quello col solo gioco (ZOOL_SENZA=musica).
**16:9 fuori dalla mappa (10/12)**: le colonne oltre l'inizio e la fine della mappa ripetono la colonna del bordo (tile_mappa):
il tile 0 non e' vuoto in tutti i mondi (ECS mondo 2: una striscia bianca a righe a sinistra a inizio livello).  Un savestate
fatto prima tiene la striscia nei buffer finche' quelle colonne non si ridisegnano.  Il cielo dell'ECS mondo 2 e' la sfumatura
che scrive il gioco (COLOR09 da $F08 a $F00, magenta-rosso): non e' un errore del runner.
**ECS, scia degli oggetti (10/12)**: altri due immediati automodificanti degli oggetti, BLTBMOD $B6F0 e BLTAMOD $B6F8 ($FFFE,
$FFFC per gli oggetti tagliati, scritti a $B3C6/$B6A8): senza, lo yo-yo del mondo dei giocattoli lasciava una scia.  Trovati
confrontando le istruzioni tradotte fra ecs_mem.bin e la memoria di un savestate (byte cambiati dentro le istruzioni, meno
quelli gia' in immediati_ecs.txt e gli agganci).  ECS livello 1: primo piano identico a prima (cambia solo la barra, per le
correzioni degli sprite).
**Nome nei record (10/12, tutte e tre)**: il ciclo dell'inserimento (ECS $EDA0: scrive il nome, aspetta VPOSR riga >= 256 a
$EDE2, cancella la zona copiando lo sfondo da $70000, ricomincia) nelle righe 256-312 girava di continuo e alla fine del quadro,
quando il runner disegna, il nome era spesso appena cancellato (lettere che sparivano o a pezzi).  zool_record_aggancio: l'attesa
passa una volta per quadro, la seconda salta al quadro dopo (amiga_glue_salta_al_quadro).  AGA $E57C/$E58A, ECS $EDE2/$EDF0,
CD32 $2E894/$2E8A0 (record_attesa/record_dopo in zool_indirizzi).  Prova senza finire il gioco: ZOOL_SCRIVI=q:indirizzo:valore
[:byte] (ECS punteggio $1EF1E/$1EF22/$1EF2E, vite $22B68 = 0, tempo $14E8 = 1) e i tasti S<scancode SDL>.
Savestate: si fanno solo nel ciclo di gioco; F5 nei record resta in attesa finche' non si torna a giocare.
**Record su file (10/12)**: AGA ed ECS non salvavano i record.  Tabella di 211 byte (10 righe da 21: " 1 GEORGE... 020000 " e 0,
poi $FF) a AGA $394A, ECS $4028; si carica all'avvio da aga_/ecs_zool_highscores.dat (nella cartella di lavoro, come le
impostazioni; controllata: cifre e terminatori) e si salva quando il nome confermato entra nella tabella (AGA $E5F6, ECS $EE5C).
Il CD32 li salva gia' (nonvolatile).  ZOOL_SENZA_TRUCCHI salta il caricamento (confronto con l'interprete).  Punteggio AGA
$1E732/$1E736/$1E742 (per ZOOL_SCRIVI).
**Livello bonus (10/12)**: nel bonus (mondo 6, la navicella) il su della croce del joypad non e' piu' spento e il filtro del
Salto non interviene: g_amiga_in_gioco = zool_salto_attivo (in gioco e mondo != 6).  Non provato con un joypad vero.
**CD32 16:9, riga in cima (13/12)**: l'aggancio della riga in cima era a $3CF2E, dentro la funzione che comincia a $3CF2A
con movem.l D0-D7/A0-A6,-(A7): saltando la funzione dall'aggancio la pila restava spostata di 60 byte e, salendo, lo
scorrimento verticale si sfasava (schermo a pezzi, rimesso a posto solo da un ridisegno completo).  Ora l'aggancio e' a
$3CF2A (game_cd32.toml e LARGO_V_CD32).  Gli altri agganci dei tile (AGA, ECS, CD32) sono tutti a inizio funzione.
**CD32 16:9, nemici che nascono in vista (13/12)**: i nemici della mappa nascono quando la loro colonna entra nella mappa degli
oggetti a destra (AGA $F978/$F9C8 e ECS $FF66: W/2*12 = 12 colonne, 384 pixel; CD32 $3067A: 5*W = 10 colonne, 320 pixel).  Nel
16:9 del CD32 (bordo a 368) si vedevano nascere 32 pixel sotto il terreno e salire (lo fanno in tutte le versioni, fuori
vista).  Aggancio $30692 (zool_cd32.c): in 16:9 A4 += W, come AGA ed ECS; in 4:3 resta l'originale.  zool_largo_attivo().
A sinistra ($3065A, AGA $F954: -W, 64 pixel) nascevano a 47-63 pixel prima della telecamera, sul bordo del 16:9 (-48):
aggancio $3066A, in 16:9 A4 -= W (nascono a 105-127, vivono e attraversano lo schermo).  Prova: dump, lista $20B1A, x - $209BC.
**CD32, pulsante Salto (13/12)**: tenendo il rosso Zool saltava di continuo.  Ora il rosso passa dal filtro del salto
delle altre versioni (zool_cd32.c salto_rosso -> zool_filtro_salto, su = 0: la croce resta libera; il risultato va al bit
del rosso in joypad()), e il salto da terra $3031C ha l'aggancio $30328 (flag $204F0, zool_salto_a_terra).  Provato:
tenuto 300 quadri = un salto da 100 pixel; pressione breve = 66 pixel; due pressioni = due salti.
Parete: tenendo il rosso Zool ripartiva da ogni parete toccata (attaccarsi e ripartire avvengono nello stesso tick: "parete"
a fine quadro non si vede).  Aggancio anche a $300EE (salto dalla parete, routine $300D8: parete e rosso = salto via),
sempre zool_salto_a_terra.  Provato: tenuto, Zool resta attaccato; rilasciato e ripremuto, salta via.
Ricorda all'utente: le modifiche del sottomodulo recomp-ui (launcher_binds.c, menu delle versioni) vanno committate nel suo fork.

## Le cinque versioni supportate (14/12/2026, scelte dell'utente)
Solo le uscite SPS dei floppy (il numero fra [ ]) e i due CD32; l'ADF "Zool 1 (Gremlin) A/B" (rimasterizzato, col trackdisk)
non e' piu' supportato.  Nel menu "Version" del launcher, in quest'ordine (amiga_glue.c, cercate per CRC anche nelle
sottocartelle: amiga_disco_cerca_crc):
- ECS: Zool (1992)(Gremlin)[compilation Award Winners Gold Edition][2426] (IPF 56145174/A5C7455A) -> codice "ecs".
- AGA: Zool (1992)(Gremlin)[0893] (8906A485/2163A949, la "SPS release 81" di prima) e Zool (1993)(Gremlin)(AGA)[1675]
  (4F08C516/62341012, la "release 83"): stesse tracce, codice "aga".
- CD32 PAL: Europe (.cue CC517093, zool 41398958) -> "cd32".  CD32 NTSC: USA (.cue B6EDA195, un solo .bin, zool 6DA0D475) -> "cd32us".
**ECS 2426**: lo stesso trackloader dell'AGA (lettura $5910, scrittura $5BBE, esito $6056, disco $8BD4 con la cifra a $8AEE:
zool_leggi_traccia/zool_scrivi_traccia/zool_cerca_disco in zool_spec.c).  Il loader a $70000 legge 44 tracce da $5F, FUNGUS,
bra $73B2 a $6FA6 (prepara_immagine.py costruisci_ecs, zool_dischi.c costruisci con ecs=1); protezione: $7084 nop nop,
$7088 jmp $7360.  Nell'immagine anche il loader (traccia 2 a $70000) con la sua lista copper $703A0 come la lascia.
Gli indirizzi sono quelli dell'ADF di prima tradotti con tools/mappa_build.py (allinea i disassemblati) e
tools/traduci_indirizzi.py, controllati con tools/verifica_traduzione.py (stessa istruzione a meno degli indirizzi):
quasi tutto +$16 sotto $2300 e +$32 dopo $7900.  game/zool_ecs_immagine.c, tools/ecs_immagine.c, ecs_avvio.c tolti.
Runner: il copper si ferma su una MOVE a un registro protetto (sotto $80 senza CDANG, sotto $40 anche con CDANG fuori
dall'AGA): il gioco azzera la lista del loader e il copper, scorrendo gli zeri, arrivava ai buffer del disco e scriveva
INTENA (interrupt con vettore 0, salto a $000000).  AGA e CD32 identici a prima.
**CD32 NTSC (USA)**: lo stesso gioco con ~128 tratti di scarti diversi (tools/mappa_build.py).  game_cd32us.toml,
immediati_cd32us.txt, funzioni_scoperte_cd32us.toml tradotti; zool_indirizzi s_cd32us; LARGO_CD32US/LARGO_V_CD32US;
zool_cd32.c ha la tabella s_us (A() traduce un indirizzo europeo, EU() riporta il PC americano all'europeo).
zool_cd32() vale per tutti e due, zool_cd32_us() solo per l'americano.  Differenze: lista del gioco $2C1CE (parte dalla
riga $10), jsr del VBlank $2ABDE (operando $2ABE0, ritorno $2ABE4), lo scambio dei buffer dopo l'attesa e' una
subroutine ($25F3A).  NTSC nel runner (amiga_imposta_ntsc, g_amiga_ntsc): 7.159.090 Hz, 262 righe, 60 quadri/s, Alice
$33 in VPOSR, Paula 3.579.545 Hz, vsync ai multipli di 60, forma del pixel NTSC; ExecBase VBlankFrequency 60;
l'intro CDXL 4,8 quadri a fotogramma.  In PAL il gioco mostra "not compatible with your PAL Amiga CD32".
Il .cue a un solo .bin: zool_cd32_disco.c legge INDEX 00/01 (s_inizio/s_fine di ogni traccia), cd_mixa suona da li'.
Savestate: stato_ecs_<n>.sav e stato_cd32us_<n>.sav (AGA e CD32 europeo: stato_<n>.sav come prima).
Prove: ECS dall'IPF con fuoco a 600, 1000, 1400, 1800 (partita ~2100); CD32 USA fuoco a 400, 800, 1300, 1900, 2050.
**Forma del pixel in NTSC (15/12)**: amiga_imposta_ntsc porta la forma PAL a NTSC (s_imp.aspetto, s_aspetto_auto: nel file resta
PAL finche' il giocatore non sceglie dal menu "Pixel"); prima amiga_video_gl_par la forzava e il menu non cambiava niente.
Diagnostica: ZOOL_STATO_INTERPRETA=1 = dopo il caricamento di uno stato (R:quadro) tutto con Musashi (per separare un errore
del C tradotto da uno stato gia' rovinato).  ZOOL_DEBUG_MISS=1: pila e registri a ogni miss.
**Piattaforma che sale e scende (15/12)**: nel CD32 (PAL e NTSC) in 16:9 non c'era.  Il suo codice (AGA $10878, ECS $10DD4,
CD32 $31588, US $315C4; uguale per un altro oggetto a AGA $18054, ECS $183B8, CD32 $38910, US $3894C) la cancella se e' piu' di
100 pixel a sinistra o 420 a destra della telecamera (addi.w #$64,D1 ... subi.w #$C8,D1): col nostro aggancio della nascita a
sinistra in 16:9 (-W, v1.2) nasceva a ~128 pixel e spariva nello stesso quadro.  Ora quei quattro immediati sono negli
immediati_<v>.txt e nelle tabelle LARGO (+48 per lato in 16:9) di tutte le versioni.  Trovato con ZOOL_OSSERVA sulla cella della
mappa (bit 7 = nato).  Dopo il caricamento di uno stato g_amiga_stato_caricato (runner) -> stato_caricato riscrive la tabella del
formato in uso (per ECS e CD32 le variabili di zool_spec non sono nello stato).
**Launcher, versione che tornava ECS (15/12)**: recomp-ui (fork) lm_disc_index_for_path riconosceva il disco scelto dal nome
senza cartella: i tre floppy si chiamano tutti Zool_Disk1.ipf.  Ora prima il percorso esatto.  Da committare nel fork.
**CD32, animazioni fra i mondi (16/12)**: finito un mondo ($2D0CE EU / $2D0F6 US: mondo 7, area 0) il gioco suona un'animazione
dalla tabella $130000 (voci da 12 byte: nome, fotogrammi, byte per fotogramma; per mondo spin, test1, zol2a, zol2c, zol2d, zol2f;
poi intro, end a $2D12C, dead a $2CF7C) con la routine $1300E6 (anche US): dos Lock del file, fl_Key (lock*4+4) = primo settore,
*2048 = io_Offset; cd.device CMD_READ (2) fotogramma per fotogramma in $13051C, decompresso ($241BA) in $13859C/$14411C,
lista copper $1303B0.  Prima Lock restituiva l'handle (1-16) e CMD_READ era ignorato: niente animazione e la decompressione di
dati a caso (probabile causa dello schermo nero nel bonus dopo un mondo).  Ora Lock = BPTR a una FileLock vera a S_LOCK $9C00
(handle_di per UnLock/Examine), CMD_READ legge dalla traccia dati (zool_cd32_leggi_cd, zool_cd32_settore_file).
Prove: ZOOL_PROVA_ANIM=quadro:voce (la suona al primo punto sicuro del ciclo da quel quadro), ZOOL_MONDO=n[.a] (partenza dal
mondo n, area a; 6 = la caverna con la navicella, 7 = il deserto).  La pausa del CD32 (Play) = lista $2F5E0 EU / $2F608 US.
Dopo il caricamento di uno stato fuori dalla lista del gioco la tabella del 16:9 resta stretta (stato_caricato).
**Niente inerzia (16/12, come Zool 2)**: l'opzione INERTIA del gioco (GAME SETTINGS, flag AGA $9D3C, ECS $9B90, CD32 $2995E,
US $2997A; non 0 = OFF) toglie solo l'accelerazione ($1C0C8: velocita' subito a +-5).  Lasciando la croce ($10E2/$10E3 sx/dx,
ECS $1C82, CD32 $204EC) Zool frenava piano: frenata AGA $1C1F4 (ECS $1C458, CD32 $3C972, US $3C9AE), $7000 a passo ($1000 sul
ghiaccio $1E66D), velocita' long 16.16 AGA $1E474 (ECS $1EC98, CD32 $3F0B8, US $3F0F4).  Con INERTIA OFF zool_frenata_aggancio
(zool_spec.c, frenata/velocita/inerzia_off in zool_indirizzi) azzera la velocita' all'ingresso della frenata: si ferma subito
(misurato: 10 quadri -> 0).  Non in volo dopo un salto da una parete (s_aria_da_parete in stato_zool) ne' nel bonus.  La scelta si
ricorda in trucchi.ini (inerzia_off, scritta nel flag a zool_trucchi_avvia); prove ZOOL_INERZIA_OFF=1.
**CD32, durata delle letture**: CMD_READ fa passare i quadri che servono al lettore 2x (307.200 byte/s): spin.bin dura 280 quadri
PAL (prima ~2 s).  ZOOL_CD_ISTANTANEO=1 per le prove.
**CD32 PAL, livello bonus nero (16/12)**: si entra nel bonus da un oggetto (sequenza segreta, $34EAA -> $34EF8: mondo 6 area 2,
jmp $25D86 che rimette A7 a $20444 con lea).  Se l'oggetto non era ancora tradotto (interpretato da zool_musashi.c, chiamato da
$2630C con A7 = $20440) l'interprete prendeva la pila caricata 4 byte sopra l'ingresso per un ritorno e abbandonava la partenza
del livello dopo $2D8FC: lista copper nera $2C6F2, VBlank $3538C, conto alla rovescia $3F0E4 a 0, il gioco andava avanti al buio.
Ora lea/movea.l su A7 non contano mai come ritorno.  Un salvataggio fatto in quello stato resta rotto.  Prove: ZOOL_PROVA_BONUS=
quadro[:cicli] (ingresso con un oggetto finto), ZOOL_PROVA_BONUS_PILA=1 (con l'interprete: riproduceva il nero).  Il runner ora
isola anche g_split_sp_popped durante un gestore di interrupt (AMIGA_LOG_SPLIT=1 lo stampa se un gestore lo trova o lo lascia).
**Forma del pixel per versione (16/12)**: PAL e NTSC = "il video della versione avviata" (amiga_imposta_ntsc, in tutte e due le
direzioni); nel file si salva sempre PAL, i pixel quadrati restano quadrati.
**CD32, pausa in 16:9 (16/12)**: la pausa (Play) ha la sua lista copper (EU $2F5E0, US $2F608) coi moduli larghi del gioco: il
runner la disegnava stretta (spazzatura) e la tabella tornava stretta.  Ora lista_del_gioco() vale anche per lista_pausa
(zool_largo_t) e barra_larga riconosce la barra scurita.  AGA ed ECS: la pausa e' il tasto P dell'Amiga ($19), niente spazzatura.
**NTSC a schermo pieno (16/12)**: il CD americano lascia la finestra video PAL (DIWSTOP $2C, riga 300) ma il quadro NTSC finisce
alla 262: amiga_hw.c limita l'altezza visibile a fine quadro (218 righe), la finestra e' alta righe_finestra(), AMIGA_PAR_NTSC
= 4/3*218/320 (le 218 righe riempiono il 4:3, come le 256 del PAL; in 16:9 1,735).  L'intro CDXL e' centrata su 218.
Prove: AMIGA_LOG_RIGHE=quadro (righe, colonne e forma del pixel).
**CD32, fruscio dopo il cambio di area (17/12)**: la zona ($209F4) = $C0000+$24B7E ($1416C byte) serve al gioco per la mappa
compressa (mapcN.mgl), per alcuni campioni del mondo (mondo della musica: stab, restartm, spring1, exp2, exp3, spark) e per la
copia dello stato nel bonus ($3A9BC, $282E6/$2830C).  Al cambio di area il gioco rilegge solo la mappa, sopra i campioni: quegli
effetti suonavano dati compressi (probabilmente anche sul CD32 vero).  zool_cd32.c (zona_quadro): entrati in partita dopo un .sam
letto nella zona la si fotografa, a ogni rientro in partita fuori dal bonus (mondo 6) la si rimette; dopo il caricamento di uno
stato la foto e' la memoria dello stato (un salvataggio gia' rovinato resta tale fino al mondo dopo).  Effetti del CD32: LEN
sempre $F000, il canale lo spegne il VBlank ($2CC06 EU) dopo i quadri della tabella $44400 (LC, PER, VOL, quadri; suono = D0*10,
routine $2C9C4).  Prove: AMIGA_AUDIO_LOG=file con AMIGA_AUDIO_LOG_REG=1 (scritture e spegnimenti), ZOOL_SENZA_CD=1 (solo Paula),
ZOOL_LOG_OS stampa anche le Read (indirizzo, byte).  Area finita: EU $423D8, US $42414.
**Zoom out (23/12, issue 1 della repo, commit 4c55a64; nato per l'AGA, gli indirizzi qui sono i suoi)**: game/zool_zoom.c.  Voce "Zoom" del menu in gioco (no, 1.25x, 1.5x;
`zoom` = 100/125/150 in impostazioni.ini, `AMIGA_ZOOM` nelle prove), anche in 4:3, non nel bonus.  Il gioco
disegna come sempre; dopo il disegno (dopo_il_disegno) si compone una vista piu' grande (624x384 a 1.5x; framebuffer ora 640x384) con il
quadro del gioco dentro e attorno tile (mappa), oggetti (lista $1B8C, foto a ogni $BA1C per buffer) e sfondo, coi registri di ogni riga
(amiga_hw_riga).  Conti: schermo -> mappa MX = colonna*16+16-fine, MY = riga*16+1+(($11F-$151C)&15); oggetti x-camera-17.  Il gioco salta
l'ultima riga dei due buffer verticali al giro (288 e 256): la parte attorno la segue.  La vista non esce dalla mappa.
Nemici: le scansioni del gioco ($F954, $F978, $F8DE, $F918) sono sostituite da una 64 pixel oltre i bordi della vista ($6DB6): nascono li',
salgono dal terreno in 2-3 passi fuori vista e sono sempre attivi (fermarli fuori dalla zona originale e' stato provato: all'utente davano
fastidio, e si vedevano salire al risveglio); $1AB8A = finestra della vista.  Quelli nati a inizio livello non si disegnano per 10 quadri.
Fondale e cielo: si ridisegna tutto, anche dentro il quadro del gioco (da li' restano solo gli sprite, amiga_hw_maschera_sprite), per la
telecamera virtuale della vista (s_dx/s_dy): ai bordi della mappa la vista sta ferma mentre la telecamera del gioco va, e il fondale
slittava.  Legge: prima colonna (MX+1)/2, prima riga (MY+15)/2; cielo telecamera/4.
Prove: `ZOOL_ZOOM_PROVA=1` confronta la mia immagine col quadro del gioco (di norma differisce solo Zool, ~700 pixel; 2 = la mostra),
`ZOOL_CAMBIA_ZOOM=q:zoom,...`.  Con lo zoom spento memoria e quadri uguali alla v1.4.
**Zoom, tutte le versioni (24/12)**: zool_zoom.c ha una tabella di indirizzi per versione (dati_t, trovati con tools/mappa_build.py AGA -> ECS/CD32).
CD32: lo stesso motore (NTSC: 218 righe, s_alto).  ECS: niente fondale separato, il cielo e' il colore 9 dei tile (fasce da 26 righe, tabella
puntata da $1EE7A, fase $1EE78, meta' velocita'), il livello comincia dalla riga 0, l'anello non salta righe; il punteggio e' fatto di sprite del
copper (2 nella maschera degli sprite) e va in cima e in fondo alla vista.  Posizione del mezzo passo ECS copiata a $1FFF04/$1FFF08.
Prove: build/zoom/prova_v.sh e giro_v.sh (ignorati da git).
Corretti intanto: CD32 16:9, una striscia del fondale sbagliata (non e' a un multiplo di 80 byte: g_amiga_pf2_base); CD32 USA, i nemici a 50 non
si vedevano (scambia i buffer a fine ciclo, $263EC, come l'ECS: senza_scambio).
Fosse sotto l'ultima riga della mappa (area 1.2, le spine): il gioco non ha un limite in basso e legge la colonna seguente; la vista lo segue
(rettangolo in zool_zoom.c: il quadro del gioco sta sempre dentro la vista).
**Zoom e boss (24/12)**: un boss ferma la telecamera ($24D77 AGA, $241BD ECS, $45F77 CD32, $45FB3 US) appena creato, e Zool resta nei 320 pixel del
gioco: creato prima, l'arena era un'altra (colonna 383 invece di 392 nel mondo 1).  I sei boss (tipo oggetto $18 $4C $86 $87 $8A $8B, uguali in tutte le
versioni; tabella dei tipi di cella $1ED58) nascono dove li creerebbe il gioco (boss_in_attesa, chiamata dalle sue scansioni); durante lo scontro la vista
si chiude in 50 quadri sul quadro del gioco e poi si riapre (s_chiusa).  Un salvataggio fatto prima con il boss gia' nato tiene l'arena sbagliata.
Prove: build/zoom/bossi.py (boss messo vicino all'inizio in ogni mondo e versione: colonna di blocco con e senza zoom).
Da fare: voce nel launcher, sprite oltre il quadro del gioco.
**Cielo a 24 bit (23/12, tutte le versioni)**: game/zool_cielo.c (da z2_sky.c di Zool 2): legge la lista copper a inizio quadro e sfuma riga
per riga i colori che cambiano a bande (g_amiga_colori_inizio/g_amiga_colori_riga nel runner).  Voce "Cielo" nel menu, `cielo24` in
trucchi.ini, di partenza acceso; `ZOOL_CIELO=0/1` nelle prove, spento con ZOOL_SENZA_TRUCCHI.
**Salto da tastiera (24/12)**: come sul joypad: nei livelli a piedi, se il Salto ha un tasto (di partenza Alt), il su della tastiera non
salta piu' (nemmeno dalla parete).  Senza un tasto per il Salto il su salta, passando dal filtro: una pressione = un salto.  AGA ed ECS; nel
CD32 il su non ha mai saltato.  Nel bonus il su muove la navicella.
**Parete e salto tenuto (25/12)**: arrivando su una parete col Salto ancora tenuto (stato 1 del filtro) la direzione opposta staccava Zool
senza una nuova pressione.  Aggancio dentro il salto dalla parete del gioco (AGA $F3E0, ECS $F9C8: `salto_parete`; il CD32 salta solo col
rosso): col pulsante giu' la direzione passa solo se la pressione e' cominciata sulla parete.  Il lato della parete ora e' il byte del gioco
(`verso_destra`, AGA $1E486), non piu' il fotogramma; il filtro vale anche per la levetta.  Prove: build/zoom/parete.sh.
**Menu in gioco, tasto di conferma (25/12)**: il Fuoco scelto nel launcher (tasto, pulsante o grilletto; amiga_ingressi_premuta).  A conferma
solo se e' il Fuoco o se il Fuoco non ha un pulsante, B chiude se non e' il Fuoco.  Prova: build/zoom/menu_prova.c.
**Melodie del mondo della musica**: suonate sui tasti del pianoforte (tabella ECS $23B41, oggetto tipo $43) fanno comparire una nota grigia con
la maniglia, stessa grafica per tre oggetti diversi: tipo $52 teletrasporto (si tocca), $44 vita (va colpita: diventa "1up" che sale), $3F
trasporto (ci si attacca e porta su).  La quarta melodia ($23B54) porta al bonus.  Uguale in tutte le versioni: non e' un errore se alla nota
tipo $44 non ci si attacca.
Tasti (luci) da sinistra: 0 rosso scuro, 1 rosso, 2 arancione, 3 giallo, 4 verde, 5 celeste, 6 blu, 7 nero, 8 grigio, 9 bianco.  Ogni pianoforte ha le sue
melodie (oggetti $43 sulla mappa): ECS 2.2, pianoforte a x 1360 y 591 = 1-3-5-6 (trasporto); pianoforte a x 3408 y 975 = 0-2-4-6 (vita) e
0-3-1-2-4 (teletrasporto).  Un tasto sbagliato toccato fa ricominciare.  Suonata davvero con zoom 1.5x: la nota compare e porta su Zool (build/zoom/suona.sh).
**Zoom, nemici uccisi che non tornavano (29/12)**: il martello (oggetto tipo $81, uguale in tutte le versioni; batte la piattaforma a molla del mondo 6)
ucciso con lo zoom non rinasceva: vicino al bordo della mappa la vista e' ferma e la sua cella non ne usciva mai.  Ora (rinasce in zool_zoom.c) una cella
con il nemico morto conta come uscita quando e' fuori dalla vista senza il limite dei bordi (vx - s_dx); al rientro il nemico rinasce solo se non si
vede.  Il martello rinasce comunque dove lo ricreerebbe il gioco, anche in vista.  Prove: build/zoom/martello.sh (dal salvataggio ECS), martelli.py, m2.py.
**Menu in gioco nella lingua del launcher (30/12)**: ogni testo del menu e dei suoi avvisi passa da amiga_testo("italiano", "inglese") (amiga_menu.h;
amiga_menu_lingua all'avvio, da `lingua` in impostazioni.ini).  Le voci nuove vanno scritte cosi', al massimo 33 caratteri (4:3).  Il menu ora e' largo
quanto l'immagine visibile (prima 640: bordo destro e freccia fuori vista).  Prove: AMIGA_FOTO_MENU=k = menu in quadro.bmp con la voce k piu' in basso.
**Savestate chiesto fuori dalla partita (30/12)**: in ECS e CD32 g_amiga_stato_possibile non era impostata: la richiesta dal titolo restava in attesa e si
eseguiva al primo giro del livello, con la memoria gia' larga ma COP1LC non ancora sulla lista del gioco; al caricamento stato_caricato rimetteva la
tabella stretta = grafica corrotta in 16:9.  Ora: richiesta rifiutata fuori dal gioco, si esegue solo con la lista del gioco, e stato_caricato prende il
formato dalle costanti nella memoria caricata (si riparano anche gli stati fatti cosi', e si passa da 4:3 a 16:9 e viceversa).  Prove: build/zoom/stati.py.
Limite noto dello zoom: sotto i pavimenti si puo' vedere il vuoto (ECS 1.1 a 1.5x: 11 righe di cielo in fondo, il pavimento finisce a y 848).

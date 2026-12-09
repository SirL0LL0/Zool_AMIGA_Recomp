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

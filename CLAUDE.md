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

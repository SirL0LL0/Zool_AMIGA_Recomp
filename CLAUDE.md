# Zool_AMIGA_Recomp — Zool (Amiga, Gremlin 1992) ricompilato per PC, con 16:9 vero

Note per Claude, iniziate il 07/12/2026. Rispondi in italiano. Commit in italiano, brevi, senza prefissi.

## Cos'e'
Port per ricompilazione statica di Zool (versione A500/ECS, 2 floppy) con la stessa catena delle altre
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

## Stato (07/12/2026, sera)
**Primo avvio riuscito**: intro, titolo, "Prepare yourself" (carica dal disco 2, cambio disco automatico),
"Area 1.1 Get ready" e il livello che gira (HUD, timer, punteggio). 242 funzioni ricompilate + quelle
scoperte. Nessun commit ancora.
Problemi aperti, in ordine:
1. Video in gioco: PF2 (sfondo, modulo -4, scroll) mescolato male col primo piano; i cambi di BPLCON0 a
   meta' riga (`WAIT $70D7` nella lista $A164`) e i colori/registri scritti dal copper a meta' riga;
   priorita' sprite/playfield (BPLCON2); sprite attaccati; sprite riposizionati dal copper (i puntini
   dell'intro).
2. Audio non verificato (Paula c'e'; il player e' chiamato dal VBlank, ``).
3. `AMIGA_CPU=0` si blocca all'avvio.
4. Altro codice automodificante noto: `` (jmp al vecchio vettore, solo col player a VBlank),
   `` (catena dei timer CIA), `` (bit di selezione del drive, innocuo).
Poi: launcher recomp-ui, lettura degli IPF dentro il programma, mappa del motore e 16:9.
## Attenzione
- Bash (Git for Windows) funziona dal 07/12/2026. Prima falliva il fork (`0xC0000142`) perche' Windows ha
  l'ASLR obbligatorio di sistema: gli exe di `C:\Program Files\Git\usr\bin` e `bin` ora ne sono esclusi
  (Set-ProcessMitigation, da amministratore). Se aggiornando Git compaiono exe nuovi e il fork torna a
  fallire, ripeti l'esclusione per quegli exe.
- Cancella solo con `Remove-Item -LiteralPath` su un percorso completo verificato.
- WinUAE (`E:\Emu\WINUAE`) e' dell'utente: chiedi prima di usarlo, non chiudere le sue istanze.

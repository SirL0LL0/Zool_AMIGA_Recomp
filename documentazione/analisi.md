# Zool AGA (Amiga 1200, Gremlin 1993) — analisi

Prima analisi del 07/12/2026, dai due IPF originali in `Dischi_Originali/`.

**Sono i dischi di Zool AGA.** La lista copper del gioco (`$C334`, scelta senza controlli a `$7218`) usa
BPLCON0 `$7401` (7 piani, dual playfield), BPLCON3 con i banchi di colore e PF2OF = 5 (colori di PF2 dal
32), BPL7PT, FMODE = 0: su ECS il trucco dei 7 piani darebbe solo 4 piani in DMA e il primo piano
perderebbe i colori 4-7 (nessuno scrive BPL5DAT/BPL6DAT).  La lista `$A160` (6 piani, `$6400`) e' di
un'altra schermata.  Il gioco e' codice 68000.

## Dischi

| File | CRC32 | Contenuto |
|---|---|---|
| `Zool_Disk1.ipf` | `8906A485` | cilindro 0 AmigaDOS (bootblock), tracce 2-158 formato Zool |
| `Zool_Disk2.ipf` | `2163A949` | tracce 0-158 formato Zool |
| `Zool_AGA_Disk1.ipf` | `4F08C516` | stesse tracce del disco 1, bit per bit (dump SPS release 83) |
| `Zool_AGA_Disk2.ipf` | `62341012` | stesse tracce del disco 2, bit per bit |

I due "Zool_Disk" (SPS release 81) e i due "Zool_AGA_Disk" (release 83) sono lo stesso gioco: tutte le
160 tracce e il cilindro 0 coincidono, cambiano solo i metadati dell'IPF.  Il gioco e' Zool AGA.

`python tools/zool_disco.py Dischi_Originali build/dischi` scrive `zool1.trk`, `zool2.trk` (160 tracce
da `$1800` byte, traccia *t* all'offset `t*$1800`) e `zool1.cil0` (i 22 settori AmigaDOS del cilindro 0).
Ogni traccia e' verificata con la sua somma e il suo numero: 0 problemi su entrambi i dischi.
Tracce mai scritte: disco 1 traccia 159, disco 2 traccia 159 (la 0-1 del disco 1 sono AmigaDOS).

### Formato delle tracce (bootblock `$232`, nel gioco `$5332`)
- DMA del disco con sync `$4489`, `DSKLEN = $980C` (`$180C` parole), poi si salta fino alla parola `$5555`.
- `$C00` parole di dati (6144 byte): ogni parola viene da due parole MFM `a`, `b`:
  `valore = (a & $5555) + 2*(b & $5555)`.
- Poi la somma a 16 bit delle parole di dati e il numero della traccia, codificati allo stesso modo.
- Numero di traccia = cilindro*2 + lato logico; il bit 0 acceso imposta SIDE=1 sul CIA-B, cioe' la
  testina 0. Quindi la traccia *t* sta sul lato IPF `1 - t%2`.

## Catena di avvio
1. **Bootblock** (`DOS\0`, KS chiamato con A6=custom, A5=CIA): copia se' stesso a `$100`, legge la
   traccia 2 nel suo buffer (`$3820,A4`), la copia a `$70000` e salta li'.
2. **Loader a `$70000`**: copper e colori, schermata di caricamento (tracce `$96`-`$99` a `$52000` e `$95`
   a `$40000`, decompresse), poi il gioco: 10 + 20 tracce da `$73` a `$1000`, decompressione sul posto,
   `DMACON/INTENA = $7FFF`, `jmp $1002`.
   - Lettura: `$70656` (D0 = traccia, A0 = destinazione, `$1800` byte), `$70668` con D1 = lunghezza.
   - Decompressore "`*FUNGUS*`" a `$70530`: cerca la marca in avanti, poi legge all'indietro (lunghezza
     decompressa, 5 long di stato) e scrive all'indietro. Portato 1:1 in `game/fungus.py`.
3. **Gioco**: `$1002` → `$67B6`. Stack `$14EC`, livello 3 a `$AE62`, `jsr $597C` (init).
   Legge la ExecBase (`$4`) per trovare il secondo mezzo mega: MaxLocMem (`$3E`) = `$80000` vuol dire
   512K di chip, allora cerca slow RAM a `$C00000`/`$D00000` o fast a `$200000`; altrimenti usa `$80000`.
   Ci copia `$92F4` long da `$30F44` (+`$10000`). **Il gioco vuole 1 MB.**

`python game/prepara_immagine.py` rifa' i passi 1-2 e scrive `build/zool_mem.bin` (1 MB di chip, gioco
`$1000`-`$55B5C`, ExecBase finta a `$C00` con MaxLocMem = `$100000`): crc32 `70D0EF40`.

## Il trackloader del gioco
Stesso codice del bootblock, nel gioco:
- `$502E`: D0 = traccia, A0 = destinazione, `$1800` byte. `$503C`: idem con D1 = lunghezza.
- `$5172` posiziona la testina (traccia corrente in `(A4)`), `$521C` legge (fino a 16 tentativi, 4
  ricalibrazioni), `$5332` decodifica, `$5962` = esito (0 ok, `$FFFF`..`$FFFC` errori).
- `$5006` / `$53E2` / `$5442`: **scrittura** di una traccia (codifica MFM in `$5442`, `DSKLEN = $DC00`):
  probabilmente il salvataggio dei record.
- `$5544` sembra preparare A4/A5/A6 (da verificare).

Nel port: aggancio HLE a `$503C` (copia dalla traccia decodificata) e a `$5006` (scrive la traccia nel
file dei salvataggi). Da capire come il gioco riconosce il disco 1 / disco 2 (cambio disco).

Nel gioco ci sono altri blocchi `*FUNGUS*` a `$3EEA0`, `$51DA6`, `$543A2`, `$55ABA`, `$55B54`.

### Filesystem dei dischi (traccia 3)
Ogni disco ha una directory sulla traccia 3: voci da 24 byte (`$18`): nome (16 byte, zero finale),
posizione in byte sul disco (4), lunghezza (4). La prima voce identifica il disco: `disk1.dsk`, `disk2.dsk`.
- `$5858`: carica un file (A0 = nome, A1 = destinazione, D0 = lunghezza o -1 = tutto); posizione / `$1800`
  = traccia, resto = offset nella traccia; usa direttamente `$5172` (testina) e `$521C` (lettura).
- `$576E`: salva un file (legge, sovrascrive, `$5442` codifica, `$54CA` scrive).
- `$88A8`: "c'e' il disco N?" (N = cifra in `$87C2`): legge la directory e cerca `diskN.dsk`; se manca
  mostra la richiesta del disco e riprova.
- Disco 1: grafica (`title.chm`, `zool8col.chm`, `zoolint1.chm`...), moduli (`rock.mod`, `rave.mod`,
  `zool.mod`...). Disco 2: mappe (`mapa1.map` ... `mapd3.map`), campioni (`exp3.sam`...).

Nel port gli agganci stanno su `$521C` (lettura della traccia (A4) in `($3820,A4)`) e `$54CA` (scrittura
del buffer): cosi' passa tutto. `$88A8` cambia il disco da solo.

## Protezione e codice automodificante
(trovato con `ZOOL_SMC`: scritture su byte di istruzioni tradotte)
- **Protezione col manuale** (`$6980`-`$6C2E`, "please enter the code for window NN"): tolta in
  `prepara_immagine.py` con `jmp $6C30` a `$6980` (il percorso del codice giusto). Col codice sbagliato 3
  volte il gioco cancellava la memoria (`clr.l (a0)+` da `$6C44`).
- **`$AED2 jsr $148EC`** nel gestore del VBlank: il gioco riscrive l'operando (`move.l #x,$AED4`) con il
  lavoro del quadro della schermata attuale: `$148EC` (un `rts` condiviso, anche bersaglio di molti
  `beq $148EC`), `$7874`, `$7E56`, `$81CC`, `$B526`, `$DB64` (conto alla rovescia di "prepare yourself",
  `$DB62`), `$F75E` (il gioco). Aggancio all'ingresso di `$148EC` che devia solo se il ritorno e' `$AED8`.
- `$B828 addi.w #3,D0`: l'immediato (`$B82A`, 2 o 3) e' la larghezza dei blit degli oggetti (BLTSIZE in
  `$B9EE`, modulo D 170 o 172); con 3 fisso gli oggetti stretti si deformavano in diagonale.
- **La larghezza della mappa** (`$E92A`-`$E96C`, a ogni livello) e' scritta dentro le istruzioni:
  `$6CF4`/`$1ABF2 divu.w #W`, `$1B044`/`$1B082 mulu.w #W/2`, `$1CC72 mulu.w #W`, `$F9C8 adda.l #W/2*12`,
  `$1C67E adda.l #W*21`; in piu' `$1C4D8 cmpi.l #limite,$1A26` (`$E8B4`), `$5B2C adda.w` (`$CF9E`),
  `$1B5E8 movea.l #tabella` (`$1C298`), `$BC62 move.w #imm,BLTSIZE` (`$BBB0`).  Con le costanti dell'immagine
  (W = `$60`) la telecamera e la mappa erano sbagliate: primo piano vuoto, Zool che cadeva nel nulla.
- `$1AB94 addi.w #$64,D1` e `$1ABA2 subi.w #$C8,D1`: la finestra in cui un oggetto e' "vicino" alla telecamera
  (`$1AB8A`); `$1206E` la allarga per un momento a `$FA`/`$1F4`.  **Da toccare per il 16:9.**
- Come si gestiscono: gli operandi sorgente `#imm` li legge dalla memoria il C generato (elenco in
  `amigarecomp/recompiler/src/salti_calcolati.h`, aggiunta al generatore in `amigarecomp/recompiler/CMakeLists.txt`);
  le istruzioni a immediato (addi/subi/cmpi) le corregge un aggancio all'istruzione dopo (game/zool_spec.c).
- Verifica: `tools/confronta_interprete.py <quadri> <ingressi>` esegue lo stesso input in nativo e con Musashi
  (`ZOOL_INTERPRETA=1`, stesso hardware) e confronta la memoria.  Il 08/12: 0 byte diversi su 5300 quadri
  (intro, titolo, livello 1.1 con salti e una vita persa).
- `$6AF8` scrive un `nop` sopra l'ILLEGAL di `$6C2A` (protezione, ora saltata); `$88A8` riscrive i numeri di
  bit dei `bset/bclr` di selezione del drive (innocuo); il player musicale (`$3B4A`) riscrive `jmp $0` a
  `$3D92` (catena del vecchio livello 3, solo in modo VBlank, non usato) e `jmp` a `$3E7E` (catena dei CIA).
- Il player musicale ($3B4A-$4800) si inizializza con D1 = 0, D2 = 0: niente interrupt suo, lo chiama il
  gioco dal VBlank (`$1A6A` = `$3FB8`). Il livello 2 (`$68` = `$59C8`) e' la tastiera.
- La zona `$CF7C`-`$2D252` e' codice e dati del gioco salvati nella memoria in piu' (`$1A66`) e coperti
  dalla grafica dell'intro, poi rimessi (`$86D4`): il codice che gira li' e' sempre quello dell'immagine.

## Video
Liste copper principali (DIW/DDF):

| Lista | DDF | DIW | BPLCON0 | Note |
|---|---|---|---|---|
| `$A164` | `$30-$D8` | `$4081-$2CC1` | `$6400` | **in gioco**: dual playfield, 6 piani |
| `$8A46` | `$30-$D8` | `$4681-$2CC1` | | come sopra (altra variante) |
| `$C3E8` | `$30-$D8` | `$2C81-$2CC1` | | 4 piani, mod `$84`/`$24` |
| `$8518`, `$A00E`, `$A48A` | `$38-$D0` | `$2C81-$2CC1` | | schermate fisse 320x256 |

In gioco (`$A164`):
- **Fetch largo** `DDFSTRT $30` - `DDFSTOP $D8` = 22 parole (352 px) per lo scroll fine con BPLCON1;
  finestra 320 px (`DIW $81-$C1`), righe `$40`-`$12C` (236 righe).
- **PF1** (piani 1, 3, 5, primo piano a tile): buffer interlacciato, 44 byte per riga di piano,
  `BPL1MOD = $84` (riga = 176 byte). Puntatori scritti dal programma.
- **PF2** (piani 2, 4, 6, sfondo parallasse) a `$70000`, `$70780`, `$70F00`: `BPL2MOD = $FFFC` (-4): ogni
  riga avanza di 40 byte, quindi l'immagine e' larga 320 px e si ripete; scroll con BPLCON1 (`$00F0`).
  Alla riga `$12C` (`WAIT $2C01` dopo il giro) `BPL2MOD = $FFD4` (-44, ripete la stessa riga).
- `WAIT $70D7`: cambi di BPLCON0 a meta' schermo.
- Sprite: `SPR0PTH` scritto a `$AE88` e `$C102`.

## Video in gioco (AGA, lista `$C334`)
- HUD righe `$2C`-`$3B`: 4 piani interlacciati (`$2342E`...), poi riga vuota, da `$3C` BPLCON0 `$7401`.
- PF1 (primo piano, piani 1, 3, 5, 7): buffer interlacciato da `$626FE`, 44 byte per piano, riga 176
  (BPL1MOD `$84`), scroll verticale circolare: il copper rimette i puntatori alla riga del giro.
- PF2 (sfondo, piani 2, 4, 6) a `$F0000`/`$F5000`/`$FA000`: **80 byte per riga = 640 px**, 256 righe
  (BPL2MOD `$24`), giro verticale con il copper (`WAIT $3701` dopo `$FFD7`).
- Colori: banco 0 colori 0-31 (PF1 0-15, sprite 16-31), PF2 dal 32 (PF2OF = 5); BPLCON2 `$0024` (sprite
  davanti a tutto), BPLCON1 diverso per i due playfield.  Cielo a sfumatura: COLOR00 cambiato ogni 16 righe.
- Oggetti: blit cookie-cut larghi 2 o 3 parole (`$B8E2`-`$B9E6`, attesa del blitter a `$B52A`), tile
  dello sfondo copiati a colonne (`$1C6xx`-`$1C8xx`).  Zool e gli sprite: canali hardware.

## Verso il 16:9 (piano)
Larghezza giusta: a 256 righe PAL (pixel 1,067:1 su un 4:3), 16:9 = 256*16/9/1,067 ≈ 427 colonne →
**432 px** (27 parole), cioe' 56 px in piu' per lato. Per le 236 righe di gioco basterebbero ~394, ma il
riferimento e' lo schermo intero.

Cosa vuol dire "16:9 reale" qui: si vede piu' livello ai lati, con nemici e oggetti veri, non bordi
inventati. Pezzi (come la tappa 4 di F1GP, ma per un motore a tile 2D):
1. **Runner**: modo largo nel compositore: oltre la DIW legge altre parole a sinistra e a destra dei
   puntatori dei bitplane (il buffer deve contenerle), sprite fuori dalla finestra normale. Memoria oltre
   1 MB per i buffer allargati (il runner non ha il limite della chip vera).
2. **PF1 piu' largo**: buffer da 44 a ~58 byte per riga di piano (432 + 32 di margine). Vuol dire trovare
   e sostituire in C le routine che: disegnano le colonne/righe di tile quando si scorre (devono riempire
   le nuove colonne ai lati), mettono e tolgono i bob col blitter (modulo/stride), calcolano gli
   indirizzi (176 = `$B0`, 132 = `$84`, 44 = `$2C`).
3. **Telecamera e oggetti**: le finestre di attivazione/ritaglio dei nemici e degli oggetti sono pensate
   per 320 px: vanno allargate, altrimenti i nemici compaiono dal nulla dentro la parte nuova.
4. **PF2**: in AGA lo sfondo e' gia' largo 640 px (80 byte per riga): per 432 colonne basta leggerne di
   piu' (va visto come scorre e dove si ripete).
5. **HUD e schermate fisse**: al centro, con i lati neri (o allargati se la grafica lo permette).

Prima del 16:9 serve il port che gira a 4:3: runner PAL (313 righe, 50 Hz; quello di F1GP e' NTSC),
dual playfield e BPLCON1 per playfield, aggancio del trackloader, e poi la mappa delle routine del
motore (scroll, tile, bob, telecamera, nemici).

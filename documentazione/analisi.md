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

## Il motore di gioco (mappa del 08/12)

**Telecamera**: `$1A2E` X e `$1A30` Y in pixel del mondo (bordo sinistro/alto dello schermo).  Lo sfondo PF2
scorre a meta' (X/2, Y/2).  Lo scroll fine orizzontale e' `$151A` (4 bit), quello verticale `$151C`.

**Primo piano PF1** (`$1C8F4`, scritto nel copper a `$C4D4`):
- tre buffer da 64 KB: `$72700` (copia di lavoro), `$52700` e `$62700` (i due mostrati, scambiati in
  `$1A3E`/`$1A42` a ogni immagine).  4 piani interlacciati, 44 byte per piano, **riga 176** (`mulu #$B0`).
- verticale: buffer circolare di 288 righe (18 tile, `$11F`/`$120`); `$151C` e' la riga in cima, il copper
  rimette i puntatori al giro (`WAIT` dopo `$FFD7`).
- orizzontale: si scorre **spostando il puntatore**: `$1522` cresce di 2 byte per ogni colonna di 16 px
  (il buffer "scivola" nella memoria; i 64 KB lasciano ~14,8 KB di margine = ~7400 colonne).
- puntatore mostrato = `$1A42` + `$1522` + 1 + (`$11F` - riga) * 176; piani a +`$2C`, `$58`, `$84`;
  BPL1MOD `$84` nella lista copper (statico a `$C4C8`).

**Tile** (`$1C72E` posizione, `$1C798` un tile): 16x16, 4 piani, 128 byte, grafica da `$25920` +
indice*128; mappa a colonne (un byte per tile) da `($2341C)+12`, `$1A26` = colonna*W, `$1A2A` = riga,
W = altezza della mappa in tile (scritta nelle istruzioni, vedi sopra).  Ogni tile e' un blit (BLTSIZE
`$1001` = 64 righe x 1 parola, D mod `$2A` = 42: le 4 righe di piano interlacciate da 44 byte) ripetuto nei
tre buffer.
- verso destra (`$1C4D8`): nuova colonna 21 (`$1C65E`, `moveq #$15`) presa dalla mappa a +W*21
  (immediato `$1C680` = W*`$15`, scritto da `$E958`), `$1522` += 2.  Verso sinistra la colonna 0.
- verso il basso/l'alto (`$1C6AE`, `$1C6F6`): una riga di 22 tile (`moveq #$15`).
- schermata intera all'inizio: `$1C614`.

**Oggetti** (`$B570`-`$B9E6`): blit cookie-cut nei due buffer, ritagliati su una finestra di 352 px
(`D6 = x + $160 - camera X`, confronti `$150`/`$160`/`$2B0`/`$2C0`), riga 176 (`$B7A6`...).  Sono "vivi"
solo vicino alla telecamera (`$1AB8A`: `$64`/`$C8` in X, `$96`/`$12C` in Y; immediati riscritti).
Zool e' uno sprite hardware.  **HUD**: righe `$2C`-`$3B`, buffer suo a `$2342E`.

## Verso il 16:9 (piano, 08/12)
Larghezza: 256 righe PAL con pixel 1,067:1 -> 16:9 = 427 colonne -> **432 px = 27 parole** (56 px in piu' per
lato).  Con la parola dello scroll fine il fetch e' di 28 parole = **56 byte per piano, riga 224**.

### Strada scelta: il gioco disegna davvero lo schermo largo
Il gioco stesso deve disegnare tile e oggetti nelle colonne nuove, con nemici vivi e collisioni: e' l'unico
modo per un 16:9 "vero".  Pezzi, in ordine:

1. **Runner, schermo largo** (`g_amiga_largo` = 112 px): il compositore legge 28 parole invece di 22 e
   allarga la finestra di 56 px per lato; l'HUD (righe prima del gioco) resta al centro; PF2 (sfondo da 640 px,
   che si ripete ogni 320) si legge a giro dentro la sua riga quando il fetch la supera.  Finestra e
   presentazione OpenGL a 16:9.
2. **Buffer PF1 piu' larghi**: tre buffer nuovi oltre 1 MB (la memoria del runner cresce a 2 MB), riga 224,
   piani a +56/112/168, BPL1MOD 168.  I siti con 176/44/42/`$84` (motore dei tile, oggetti, copper) diventano
   immediati variabili (`immediato_variabile`) e in modo largo il port li riscrive in memoria all'avvio: lo
   stesso eseguibile fa 4:3 e 16:9, e in 4:3 resta identico (verifica con `tools/confronta_interprete.py`).
3. **Motore dei tile**: 27 colonne (+1) invece di 21 (+1): `moveq #$15` -> `#$1A` per colonne/righe,
   W*21 -> W*26 (`$E956 mulu #$15`), schermata iniziale, mod dei blit 42 -> 54.
4. **Telecamera**: la X della telecamera spostata di 56 px a sinistra, cosi' Zool resta al centro dello schermo
   largo; da trovare dove il gioco centra la telecamera su Zool e i bordi della mappa (inizio e fine livello).
5. **Oggetti**: finestra di ritaglio da 352 a 464 px (`$150`, `$160`, `$2B0`, `$2C0`), finestra di attivazione
   allargata di 56 px per lato (`$1AB96`/`$1ABA4` e la loro versione larga a `$1206E`).
6. **Sprite**: Zool resta al centro; gli altri sprite (da verificare quali) con HSTART oltre `$1FF` hanno
   bisogno di un bit in piu' (aggancio dove il gioco scrive le parole di controllo).
7. **Schermate fisse** (titolo, menu, "get ready"): al centro con i lati neri.

Rischi: altre costanti di larghezza sparse (cercarle con il disassemblato e con le prove in modo largo),
codice automodificante gia' noto da riscrivere anche in modo largo, livelli speciali (bonus, boss).

## Altre versioni (09/12): ECS e CD32

### ECS: "Zool 1 (Gremlin) A/B.adf"
Versione rimasterizzata (non i dischi originali): bootblock con trackdisk (`DoIO`, io_Command lasciato
dal Kickstart = CMD_READ) carica 4 pezzi: `$1600` da `$200` a `$50000`, `$1800` da `$3000` a `$51600`,
`$600` da `$DB000` a `$52E00`, `$4C00` da `$D4E00` a `$60000`; `jsr $60000` e `jmp $50000`.
I pezzi sono eseguibili AmigaDOS caricati crudi (`$3F3` in testa: le prime istruzioni sono `ori.b` innocue)
con un decompressore davanti.  `$60000`: Forbid, OpenLibrary, CloseLibrary, Permit.  `$50000` scompatta in
`$40000`: un'intro col blitter, che esce con due clic del mouse entro 10 quadri (`$40304`, contatore
`-$7192(A5)`).  Poi copia un caricatore a `$800` e a `$70000` ed entra in supervisore (trap #0).
Caricatore `$70000`: `$70650` legge la traccia D0 (`$1800` byte, l'ordine dell'ADF) in A0, `$70278` aspetta
il VBlank (livello 3 scrive `$7FFFF`), `$7051C` scompatta.  Tracce `$5B-$5E` -> `$52000`, `$91` -> `$40000`,
poi `$5F` e altre 41 -> `$1000`, scompatta, `jmp $800`.  A `$800` un caricatore di file (D0 = numero < `$92`,
tabella da 12 byte a `$60000`).  Strumento: tools/ecs_avvio.c (Musashi, exec finto, tracce dall'ADF; il
drive risponde pronto e sulla traccia 0; due clic per l'intro): arriva a `$800` dopo ~18 milioni di
istruzioni, memoria in build/ecs/ecs_mem.bin (usa solo i 512 KB di chip, niente slow).
A `$800` il gioco viene ritoccato: `$72DA` = `bra`, `$5850` = `rts`, `$5908` = `jmp $84C` (il caricatore dei
file del gioco va su quello nuovo), poi `jmp $CE` -> `jmp $1002`: lo stesso ingresso dell'AGA.
`$876`: legge D1 settori dal settore D0 in A0 (MFM, sync `$4489`, 11 settori per traccia); `$828` = file
D0 (< `$92`) * 12 settori.  Nel runner: aggancio a `$876` che copia dall'ADF (come `$521C` nell'AGA).
Meta' dei blocchi del codice AGA si ritrova nell'ECS, quasi tutti spostati di `-$B46`.
Compilare lo strumento: clang -O2 -w tools/ecs_avvio.c external/musashi/m68kcpu.c
build/cmake/musashi/m68kops.c external/musashi/softfloat/softfloat.c -Iexternal/musashi -Ibuild/cmake/musashi

### CD32: bin/cue (traccia 1 ISO9660 MODE1/2352, tracce 2-12 audio)
startup-sequence: setpatch, `loader`, `cdgsxl introham.xl` (intro CDXL HAM), `loader1`, `zool`.
`zool`: un solo hunk CODE in chip da `$12FF14` byte, 7990 rilocazioni verso se stesso
(tools/cd32_immagine.py lo riloca a `$20000` in 2 MB: CRC `1C847948`).  Librerie: lowlevel, dos,
graphics, nonvolatile; cd.device (le tracce audio "TRACK ... 02-12").  File dal CD (.CHM, .MOD, .MGL,
.SAM).  Avvio a `$25C34`: copia `$92F4` long da `$4EB24` a (base allineata a 64 KB) + `$90000`.
Meta' dei blocchi da 32 byte del codice AGA ($1000-$55B5C) si ritrova nel CD32, quasi tutti spostati di
`+$1DBE0` (il resto cambia per gli indirizzi assoluti): stesso motore, agganci da ritrovare per firma.

### Un eseguibile con piu' versioni
Il codice generato di ogni versione ha gli stessi nomi (`func_XXXXXX`, dispatch, `g_game_spec`):
`llvm-objcopy --redefine-syms` sugli oggetti di una versione (provato) li rinomina con un prefisso,
lasciando i simboli del runner (g_cpu, m68k_read...) condivisi.

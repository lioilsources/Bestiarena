# Šedá hra (M2)

Hra běží v mapě `/Game/Maps/Arena`, kterou staví `ue levels` (commandlet, nic ručně). Boj počítá jádro,
Unreal jen kreslí, čte vstup a měří. Kód: `Source/BestiaGame/` (`BestiaSession` smyčka a obrazovky,
`BestiaRig` figury, `BestiaInput` vstup, `BestiaMatch` zápas bez UObjectů, `BestiaGameMode` HUD a ovladač).

## Ovládání

| | Hráč 1 (klávesnice) | Hráč 2 (klávesnice) | Pad |
|---|---|---|---|
| pohyb | W A S D | šipky | páčka nebo kříž |
| krok do hloubky | klepnout W / S | klepnout ↑ / ↓ | klepnout nahoru / dolů |
| skok, skrčení | držet W / S | držet ↑ / ↓ | držet nahoru / dolů |
| LR PR LN PN | U I J K | NumPad 4 5 1 2 | X/□ Y/△ A/× B/○ |
| kryt | držet vzad, nebo L | držet vzad, nebo NumPad 0 | držet vzad, nebo RB |
| hod | U+J | 4+1 | X+A |
| menu | šipky/WASD, Enter/Mezerník/U, Esc zpět | | kříž, A potvrdit, B zpět |
| pauza | Esc nebo P | | Start |
| trénink | F1 kapsle, F2 akce figuríny, F3 snímková data, R znovu na start | | |

Vpřed a vzad se počítají podle strany obrazovky (kamera může po kroku do hloubky obrátit strany).
Hráč 1 hraje na klávesnici nebo na prvním padu. Ve hře dvou hráčů se druhý přidá stiskem tlačítka na volném padu.
Proti počítači a v tréninku ovládá hráče 1 i druhá polovina klávesnice.

## Obrazovky a režimy

Titul (za menu běží ukázkový zápas) → Versus CPU / 2 Players / Training / Demo → výběr postav (a obtížnosti) →
boj → výsledek (odveta, výběr, titul). Pauza: pokračovat, znovu, výběr, titul.
Trénink: figurína stojí, krčí se, kryje, kryje ve skrčení, skáče nebo hraje jako střední AI (F2), zdraví se doplňuje,
čas stojí; kapsle těla zeleně, aktivní kapsle úderu červeně, rozběh žlutě, hrana arény oranžově;
snímková data ukazují stav, úder, snímek úderu a výhodu po posledním zásahu nebo krytu.
Každý zápas se uloží jako záznam do `Saved/Replays/last.bra` (a s časem), stejný formát jako `simcli`.

## Příkazy

```
go run ./Tools/bestia ue levels                       # mapy Empty a Arena, materiály
go run ./Tools/bestia ue test                         # + 20 záznamů simcli přehraných smyčkou hry (Bestia.Game.ReplayParity)
go run ./Tools/bestia ue record [--seconds 60] [--packaged]  # minutové video ukázky bez okna -> run/record/<čas>/demo-60s.mp4
go run ./Tools/bestia ue perf [--res 1920x1200] [--packaged] # čas snímku p50/p95/p99, brána p95 < 16,7 ms
go run ./Tools/bestia ue play skript.txt [--out DIR]  # skriptovaný vstup se snímky (soudce hráč)
go run ./Tools/bestia ue mcp game                     # BestiaToolset v PIE: stav, kroky, záznam, snímek
```

Hra bez okna: `-AgentMode` (render mimo obrazovku) a přepínače `-Bestia…` popsané v `BestiaSession.h`
(`-BestiaMode=title|vs|versus|training|demo|replay`, `-BestiaReplay=`, `-BestiaScript=`, `-BestiaEvents=`,
`-BestiaRecord=`, `-BestiaPerf=`, `-BestiaFrames=`, `-BestiaFixedStep`, `-BestiaQuitOnMatchEnd`).

## Skript vstupu (`ue play`)

Jeden řádek = jedna událost, snímky hry od startu (60 za sekundu; se skriptem jde jádro přesně o krok za snímek,
takže stejný skript dá stejnou hru). `#` je komentář.

```
<snímek> down <klávesa>        # stisk
<snímek> up <klávesa>          # puštění
<snímek> tap <klávesa>         # stisk na 3 snímky
<snímek> hold <klávesa> <n>    # stisk na n snímků
<snímek> shot <jméno>          # PNG s HUD do adresáře --out
<snímek> quit                  # konec hry
```

Klávesy mají jména Unrealu: `W`, `A`, `S`, `D`, `U`, `I`, `J`, `K`, `L`, `Enter`, `SpaceBar`, `Escape`, `P`,
`F1`, `F2`, `F3`, `R`, `Left`, `Right`, `Up`, `Down`, `NumPadFour`…, pad `Gamepad_FaceButton_Bottom` (+ číslo padu).
Výstup: `events.jsonl` (obrazovky, kola, zásahy, konec zápasu, stav každou sekundu), snímky, `game.log`.

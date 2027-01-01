# Hra (M2 šedá, M4 postavy, M5 plná šíře)

Hra běží v mapě `/Game/Maps/Arena`, kterou staví `ue levels` (commandlet, nic ručně). Boj počítá jádro,
Unreal jen kreslí, čte vstup a měří. Kód: `Source/BestiaGame/` (`BestiaSession` smyčka a obrazovky,
`BestiaRig` figury, `BestiaInput` vstup, `BestiaMatch` zápas bez UObjectů, `BestiaGameMode` HUD a ovladač).

## Postavy, aréna, efekty (M4)

`ue assets` (commandlet `BestiaAssets`) importuje z `run/assets` mesh postavy do `/Game/Fighters/<kód>/SK_<kód>`,
každý klip `clips/<kód>/<kód>_<jméno>.fbx` do `/Game/Fighters/<kód>/Anims/` a zvuky `sfx/*.wav` do `/Game/Audio/`.
Hra klipy hledá podle jména (`Data/anim/clips.json`: stav → kandidáti, smyčky, prolnutí, natočení a měřítko meshe,
zvuky k událostem a úderům); úder bere klip podle id po tečce (`st_lp`). Nový klip tedy nechce kód, jen jméno a
`ue assets`. Postava bez importovaného meshe zůstane kapslová figura. `UBestiaAnimInstance` jen kreslí: jádro dá
stav, `FBestiaClipSet::Pick` z něj spočítá klip a snímek (úder = snímek úderu, stavy s délkou poměrem, smyčky podle
počítadla), pohyb kořene klipu se zahodí, tělo stojí tam, kde ho má jádro. Test `Bestia.Game.Anim`.
Aréna `dome`: kruhová hala, svítící hrana kousek vně okraje jádra (tělo nikdy nepřesáhne čáru), stěna s pásy světla,
kopule z žeber. Zásah = jiskry a záblesk (oranžová zásah, žlutá kontra, modrá kryt) z místa úderu, zvuk úderu, zásahu
a hlasu; výsledek kola nejde odmáčknout dřív než po 1,5 s.

## Plná šíře (M5b)

Kód: `BestiaFlow.cpp` (obrazovky, autopilot přehlídky, HUD), `BestiaCinema.cpp` (arény, zvuk, hlášky, kamery,
zpomalené KO, ohnutí, stopy), `BestiaPresent.h` (data prezentace, nastavení a klávesy, filmařský režim). Data:
`Data/anim/present.json` (hlášky, kamery, ohnutí, stopy, velké údery, žebřík, film), `Data/anim/arenas/*.json` (světlo,
mlha, dozvuk, hudba, dlaždice textur), `Data/texts/endings.json` (závěry a hlášky vítěze). Jádro nic z toho nečte.

- **Obrazovky:** titul → výběr postav (a obtížnosti) → výběr arény a vzhledu (aréna se mění naživo) → „proti“ →
  nástupy obou bojovníků s vlastní kamerou (potvrzení přeskočí) → boj → stránka vítěze (klip výhry, kamera, hláška)
  → výsledky se statistikou (zásahy, kryty, protiúdery, vyhození, hody, nejdelší řetěz). Seznam úderů čte přímo
  `Data/moves` (nový úder se ukáže bez kódu) a potvrzením pouští galerii všech klipů postavy. Nastavení: hlasitosti,
  hlasatel, tlačítko krytu (rozhodnutí 5), zpomalené KO, stopy, vzhled arén (rozhodnutí 4: anime, pbr, lowpoly),
  obtížnost; přemapování kláves obou hráčů (potvrdit, stisknout klávesu, Esc zruší, kolize se prohodí). Ukládá se do
  `Saved/Bestia/settings.json`. Pauza ukazuje klávesy obou hráčů.
- **Režimy:** žebřík tří soubojů (`present.json`: soupeř, obtížnost, aréna), prohra = opakovat, po třetí výhře závěr
  postavy. Filmařský režim: odsimuluje 16 zápasů CPU, vybere nejdramatičtější (řetězy, protiúdery, vyhození, těsný
  konec), přehraje ho bez HUD s pruhy, velké okamžiky zpomalí; podklad pro trailer (M6). Proti CPU, dva hráči,
  trénink, ukázka a přehrávání zůstaly.
- **Kamery:** nástup, hod (nízko z boku), velký úder (přes rameno, `big_moves` nebo kontext `power`), poslední úder
  KO zpomaleně třikrát s vlastní kamerou z historie kola, vítěz, výběr, prohlídka arény, závěr. Přechody se prolínají.
- **Hlášky a ohnutí:** COUNTER, LAUNCH, CLEAN HIT (zásah na konci dosahu úderu, čtení enginu), THROW BREAK, WALL HIT
  a GUARD BREAK (napojí se na události jádra z M5a) přijedou ze strany útočníka; zasažený se ohne v páteři v témže
  snímku (vysoký zásah dozadu, střední a nízký dopředu), pak se ohnutí vytratí.
- **Zvuk a efekty:** hlasatel (kola, boj, KO, čas, perfect, vítěz, hlášky), hudba na arénu a pro titul a závěr,
  tón stoupající s každým zásahem řetězu, dozvuk podle arény, stopy za končetinou během úderu.
- **Arény:** `dome` (karanténní hala), `roof` (přistávací plocha na střeše nad vymyšleným městem za soumraku),
  `grove` (zatopený kamenný dvůr chrámu v džungli v noci). Geometrie z `ue levels` s tagem `arena_<id>`, textury
  ve třech vzhledech z `ue assets` (`/Game/Arenas/<id>/T_<id>_<vzhled>_<část>`), vše vlastní návrh.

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

Titul (za menu běží ukázkový zápas) → Ladder / Versus CPU / 2 Players / Training / Film / Demo / Move list /
Settings → výběr postav (a obtížnosti) → výběr arény a vzhledu → „proti“ → nástupy → boj → stránka vítěze →
výsledek (odveta, výběr, titul). Pauza: pokračovat, znovu, výběr, titul, pod menu klávesy obou hráčů.
Podrobně oddíl Plná šíře (M5b) výše.
Trénink: figurína stojí, krčí se, kryje, kryje ve skrčení, skáče nebo hraje jako střední AI (F2), zdraví se doplňuje,
čas stojí; kapsle těla zeleně, aktivní kapsle úderu červeně, rozběh žlutě, hrana arény oranžově;
snímková data ukazují stav, úder, snímek úderu a výhodu po posledním zásahu nebo krytu.
Každý zápas se uloží jako záznam do `Saved/Replays/last.bra` (a s časem), stejný formát jako `simcli`.

## Příkazy

```
go run ./Tools/bestia ue assets                       # meshe, všechny klipy a zvuky z run/assets do Content/ (M4)
go run ./Tools/bestia ue levels                       # mapy Empty a Arena (dóm), materiály
go run ./Tools/bestia ue test                         # + 20 záznamů simcli přehraných smyčkou hry (Bestia.Game.ReplayParity)
go run ./Tools/bestia ue record [--seconds 60] [--packaged]  # minutové video ukázky bez okna -> run/record/<čas>/demo-60s.mp4
go run ./Tools/bestia ue perf [--res 1920x1200] [--packaged] # čas snímku p50/p95/p99, brána p95 < 16,7 ms
go run ./Tools/bestia ue play skript.txt [--out DIR] [--p1 aja --p2 mia] [--no-intro]  # skriptovaný vstup se snímky (soudce hráč)
go run ./Tools/bestia ue sheet [--packaged]          # arch siluet úderů na meshi, brána: žádná dvojice nad 0,75 -> run/sheet/
go run ./Tools/bestia ue mcp game                     # BestiaToolset v PIE: stav, kroky, záznam, snímek
go run ./Tools/bestia ue record --showcase [--seconds N]  # přehlídka M5: titul, seznam úderů s galerií klipů, nastavení,
                                                      # žebřík až po závěr, film; konec sama -> run/record/<čas>/showcase-*.mp4
go run ./Tools/bestia ue soak [--kos 100] [--speed 8] # CPU proti CPU s celou prezentací do 100 KO bez pádu
```

Hra bez okna: `-AgentMode` (render mimo obrazovku) a přepínače `-Bestia…` popsané v `BestiaSession.h`
(`-BestiaMode=title|vs|versus|training|demo|replay|ladder|film`, `-BestiaArena=`, `-BestiaStyle=`, `-BestiaShowcase`,
`-BestiaKOs=`, `-BestiaSpeed=`, `-BestiaNoIntro`, `-BestiaReplay=`, `-BestiaScript=`, `-BestiaEvents=`,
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

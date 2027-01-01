# Jádro boje (M1)

Čisté C++20 v `Source/BestiaSim/`, bez enginu, celá čísla (mm, snímky 60 Hz). Tytéž zdrojáky překládá
`Tools/simcli` a modul enginu. Data čte jádro samo z textů, které mu podá volající (`load_data`).

## Soubory

| Soubor | Co |
|---|---|
| `Fixed.h` | jednotky, `Rng` (splitmix64), `Hasher` (FNV-1a), `isqrt`, vzdálenost dvou úseček |
| `Input.h` | maska vstupu: směry, 4 tlačítka, tlačítko krytu; `MoveInput` (LP, RP, LK, RK, hod LP+LK) |
| `Json.h` | malý čtenář JSON, jen celá čísla (zlomek je chyba s číslem řádku) |
| `Data.h` | postavy, údery, úrovně AI; otisk dat (bílé znaky mimo řetězce se nepočítají) |
| `Match.h` | stav zápasu, `step`, kola, otisk stavu, dotazy pro AI a engine |
| `Ai.h` | AI ve třech úrovních a zkušební boti, `play_match` |
| `Replay.h` | záznam: seed, vstupy, otisk dat, konečný otisk; text `bestia-replay 1` |
| `Tourney.h` | soupiska turnaje a zlaté běhy (`golden.txt`) |

## Pravidla

- **Snímky úderu:** první aktivní snímek je snímek `startup` (i10 zasáhne na 10. snímku). Úder trvá
  `startup + active - 1 + recovery`. Výhoda na kryt = `blockstun - (active - 1 + recovery)`, stejně `data report`.
- **Vstup:** směry jsou vůči postavě. `FORWARD` k soupeři, `UP` krok stranou vlevo od postavy. Engine převádí obrazovku.
  Klepnutí nahoru nebo dolů (nejvýš 5 snímků) = krok stranou, držet nahoru = skok, držet dolů = skrčení,
  dvakrát vpřed nebo vzad do 12 snímků = dash nebo odskok. Tlačítko stisknuté 4 snímky předem se počítá.
- **Prostor:** kruh o poloměru 8 m bez stěn. Těla se neprolnou: vzdálenost středů aspoň součet `push_front_mm`.
  Odtlačení, které narazí na hranu, posune útočníka.
- **Směr:** v klidu, zásahu a krytu se postava natáčí k soupeři. Během úderu ne. Úder s `tracks` se dotáčí
  během rozběhu na danou stranu. Proto krok stranou nechá přímý úder minout.
- **Kapsle:** úder má 1 až 3 kapsle od kosti dopředu o `len_mm`. Kosti jsou zatím tabulka póz v datech postavy
  (`poses`, jedna na kontext); po `ue bake` je nahradí `generated.hit_track`. Tělo má kapsle pro stoj, skrčení,
  vzduch a zem. Bestie je čtyřnohá: dlouhý vodorovný trup, krk a hlava, nohy, vlastní kontexty
  (skrčení `prowl`, skok `pounce`, hod `maul`) a kosti (`claw_l`, `tail`, `jaw`…), stejná maska vstupu.
- **Výšky:** stoj kryje vysoko a střed, skrčení kryje nízko a pod vysokými podleze. Střed zasáhne skrčeného.
  Kryt = držet vzad (v klidu), nebo tlačítko krytu, ve skrčení s dolů.
- **Zásah:** hit stop zmrazí oba. Protiúder (soupeř v rozběhu nebo aktivních snímcích) dá 125 % a účinek `on_counter`
  (zavrávorání +12 snímků, pád, vyhození). Řetěz po zásahu nebo krytu jen v okně `cancel`.
- **Vzduch:** vyhození a údery do letícího, gravitace `juggle_gravity`, škálování 100, 100, 85, 70, 60, 50, 40, 35, 30 %,
  nejvýš 6 zásahů ve vzduchu. Dopad = pád. Na zemi zasáhne ležícího jen úder s `"ground": true` (M5, níže),
  vstává tlačítkem na místě, vpřed nebo vzad kotoulem, sama po 60 snímcích.
- **Hod:** jen na stojícího, nezasaženého. Okno vyproštění `break_window` (výchozí 20 snímků) stejnou dvojicí.
  Úder ve stejném snímku hod přebije, dva hody se navzájem vyprostí.
- **Kola:** 2 vítězná, 60 s, KO. Čas rozhoduje podíl zdraví (postavy mají různé zdraví). Remíza dá bod oběma,
  po 9 kolech je zápas remíza. Hráči jednají současně ze stejného stavu: P1 nemá výhodu.

## M5: plná šíře v jádru

| Co | Pravidlo | Data, konstanty (`Match.h`) |
|---|---|---|
| Arény | `Data/arenas/*.json`: `radius_mm`, `walls`. `dome` 8 m bez stěn (index 0, výchozí), `roof` 4,5 m se stěnami. `start_match(d, p1, p2, arena)`, záznam má řádek `arena` | `arena_radius`, `arena_walls` |
| Stěna | postava hnaná zásahem (`FS_AIR`, nebo `FS_HITSTUN` s odtlačením) narazí na stěnu: `FS_WALL` na `WALL_STUN` snímků, jde zasáhnout, pak sjede do `FS_DOWN`. Zásah na stěně ji odrazí do vzduchu k útočníkovi. Jednou za řetěz. | `EV_WALL`, `wall_hit` |
| Zásah ležícího | úder s `ground` (jen nízký) zasáhne `FS_DOWN` jednou za pád, `GROUND_PCT` 60 % poškození, ležící zůstává ležet | `EV_GROUND`, `ground_hit` |
| Složení | reakce nebo `on_counter` `crumple`: `FS_CRUMPLE` na `CRUMPLE_FRAMES`, první půlka stoj, pak skrčení, zásah ji vyhodí do vzduchu, jinak pád na břicho (`face_down`) | `EV_CRUMPLE`, `power_hit` (od velkého úderu) |
| Výdrž krytu | `guard` postavy (mia 70, bestie 80); krytý úder ubere `guard_damage` (výchozí = poškození). Na nule `FS_GUARDBREAK` na `GUARD_BREAK_FRAMES` (nejde krýt), meter zase plný. Doplňuje se 1 bod za `GUARD_REGEN_STEP` snímků po `GUARD_REGEN_DELAY` bez krytu | `guard_state()`: `GS_FULL` ≥ 2/3, `GS_WORN` ≥ 1/3, `GS_CRACKED`, `GS_BROKEN`; `EV_GUARDBREAK` |
| Místo zásahu | výška zasahující kosti proti výšce stojícího obránce: horní třetina `HZ_HIGH`, střed `HZ_MID`, dole `HZ_LOW`; strana podle končetiny útočníka (`hit_side` +1 levý bok obránce, −1 pravý) | `hit_zone`, `hit_side` |
| Asistence dosahu | úder s `reach_assist_mm` puštěný mimo dosah se během rozběhu dosune (rozběh `burst`), jen k soupeři před sebou (krok stranou dál uhne), strop `reach_assist_cap_mm` postavy (mia 600, bestie 700) | `assist` |
| Velký úder | podržet PR nebo PN `POWER_HOLD` (8) snímků od stisku: běžný úder se v rozběhu vymění za úder z kontextu `power` (mia `pw_rk`, bestie `pw_rp`). Zasažení zvedne filmový příznak `CI_POWER` na `CINE_POWER` snímků | `charge`, `s.cine`, `cine_t`, `cine_who` |
| Poslední úder kola | KO zvedne `CI_KO` na `CINE_KO` (= pauza kola) pro zpomalený záběr | |
| Hod v páru | hod s `pair.gap_mm` postaví oběť na `push_front` obou + `gap_mm` před házejícího, tváří v tvář; klipy `throw_hit` a `thrown` trvají `THROW_PAIR_FRAMES` (54 = `break_window` 20 + `THROW_ANIM`) | `pair` |
| Vstávací útoky | na zemi po `DOWN_MIN` tlačítko úderu z kontextu `wakeup` (LN, PN, PR) vstane s útokem | kontext `wakeup` |
| Řetězy | `st_lp` → `st_rp` → `ch_lk` → `ch_rk` (okna `cancel`), škálování řetězu jako ve vzduchu, `data check` hlídá 60 % zdraví | kontext `chain` |

Údery v1: 22 na postavu (stoj 4, skrčení 4, skok 4, krok stranou 1, dash 2, vstávání 3, řetěz 2, hod 1, velký úder 1),
tabulka `go run ./Tools/bestia data report`. Scénářová tabulka zkouší i dash (vpřed, vpřed, tlačítko), krok stranou,
vstávání a velký úder (podržené tlačítko).

**AI v pěti stupních** `beginner`, `easy`, `medium`, `hard`, `master` (`Data/ai/*.json`). Nová pole: `memory_pm`
(paměť na opakování: tah, který přišel podruhé mezi posledními šesti, čeká předem v jeho výšce: vysoký podleze, nízký
kryje dole, střední kryje; potřetí ho „přečte“, kryje a trestá), `power_pm` (velký úder na dlouhé otevření a proti
složenému, rozraženému nebo přišpendlenému soupeři), `ground_pm` (zásah ležícího), `wakeup_pm` (útok ze země).
Útočí i z dashe a kroku stranou. Novice mačká jen údery ze stoje a skrčení.

## AI a boti

AI vidí soupeře o `reaction_frames` později a posílá stejnou masku jako hráč. To, co cítí vlastní tělo (kryt, zásah),
ví hned, a snímková data úderů zná ze zkušenosti: po krytu trestá úderem, který stihne, nebo aspoň převezme tah.
Pamatuje si, v jaké výšce soupeř útočí, a proti samým vysokým se krčí a útočí ze skrčení.
Kryje na místě tlačítkem krytu, aby necouvala z ringu. Boti: Novice, Masher, Spammer (LP), Turtle (jen kryt), Runner.

Úrovně (M4, `Data/ai/*.json`) se liší reakcí, krytem a trestáním a dvěma poli navíc: `chase_pm` (jak ochotně
dohání couvajícího soupeře úskokem nebo chůzí) a `sloppy_pm` (bere libovolný úder, který dosáhne, místo
nejlepšího). Kryje ve stoje a krčí se jen proti právě přicházejícímu spodnímu úderu nebo proti soupeři, který třikrát
za sebou zopakoval stejný vysoký úder. Proti krytu hází (`adapt_pm`). Novice je začátečník: zdálky jde vpřed, zblízka
mačká náhodné údery a občas couvne.

## Příkazy

```
go run ./Tools/bestia sim test                       # scénáře, fuzz, zlaté otisky
go run ./Tools/bestia sim tourney --matches 100000   # matice, meze, záznamy nejhorších zápasů do run/replays
go run ./Tools/bestia sim match mia hard bestie Turtle --seed 3 --out run/replays/x.bra
go run ./Tools/bestia sim replay run/replays/x.bra
go run ./Tools/bestia data report                    # snímková data úderů
./run/simcli --trace mia medium bestie medium 1 1 600 # snímek po snímku
./run/simcli --reach                                 # dosah úderů
```

## Výsledky M1 (MacBook Pro M1 Pro, 10 jader)

- 259 scénářů (tabulka úder × obránce a mechaniky), 297 kontrol, fuzz 300 zápasů s kontrolou na každém snímku.
- Turnaj: asi 6 300 zápasů/s, 60 M snímků/s, 7 MB RAM; 10 000 zápasů za 1,5 s, 100 000 za 16 s, nic neuvízlo.
- Proti střední AI: Spammer 0,1 %, Turtle 0 %, Runner 0 % výher.
- `bestie` proti `mia` (100 000 zápasů, seed 1): lehká 52,4 %, střední 48,7 %, těžká 53,3 % (±3,5).
- Slabiny k ladění v M4: Masher bere střední AI 87 %, Novice proti lehké 0 % (cíl 60 až 85 %),
  čas rozhoduje 59 % kol (táhnou to Turtle a Runner).

## Výsledky N1 (900 000 zápasů, seed 3, tři postavy, 2 000 zápasů dvojice na stupeň, ±2,2)

- `aja` proti `bestie`: beginner 48,1 %, easy 51,6 %, medium 52,6 %, hard 47,4 %, master 49,5 %.
- `aja` proti `mia`: 48,5 / 48,3 / 53,6 / 52,8 / 48,2 %. `bestie` proti `mia`: 46,0 až 52,5 %. Ája má 160 zdraví.
- Meč: kosti `hilt`, `blade_hi`, `blade_mid`, `blade_lo` jsou jen v datech postavy, kapsle vede od kosti vodorovně
  vpřed. Mez se posuzuje u každé dvojice; počet zápasů proto roste se čtvercem počtu postav.

## Výsledky M5a (100 000 zápasů, seed 1, střídají se arény dome a roof)

- Proti střední AI: Spammer 5,2 %, Turtle 0 %, Runner 0 %. Masher proti střední 58 %, proti těžké 20 %, mistrovi 6 %.
- `bestie` proti `mia` (500 zápasů na stupeň, ±4,4): beginner 48,2 %, easy 54,8 %, medium 52,2 %, hard 50,8 %,
  master 48,8 %; seed 2: 47,2 / 54,0 / 52,8 / 49,0 / 54,4 %. Strana P1 49,9 %. Bestie má 158 zdraví (dřív 140).
- Novice proti lehké 78,6 % (cíl 60 až 85), proti těžké 0,2 %. Mezi úrovněmi AI a Novicem kolo 27,7 s, čas rozhoduje 1,4 %.
- Mez souboje postav se posuzuje od 450 zápasů na stupeň (pět stupňů a 100 000 zápasů dá 500, interval ±4,4 je užší
  než pásmo 45 až 55 %).

## Výsledky M4 (100 000 zápasů, seed 1)

- Proti střední AI: Spammer 5,1 %, Turtle 0 %, Runner 0 %. Masher střední 68 %, těžkou 31 % (dřív 87 a 53 %).
- `bestie` proti `mia`: lehká 54,2 %, střední 49,2 %, těžká 52,8 % (±3,5); strana P1 50,0 %. Bestie má 140 zdraví (dřív 158).
- Novice proti lehké 64,5 % (cíl 60 až 85), proti těžké 0,2 % (mez < 10).
- Mezi úrovněmi AI a Novicem: kolo průměrně 28,7 s (cíl 25 až 60), čas rozhoduje 0,8 % kol (mez < 10 %).
  Páry botů Turtle a Runner proti sobě táhnou na čas z podstaty (jen kryt nebo útěk), proto se do mezí nepočítají
  (AI proti botům 23,5 % na čas, celá soupiska 45,0 s a 52,7 %).
- `sim tourney --matches 2000 --strict` projde; meze strany, souboje postav a Novice potřebují větší vzorek a při
  2000 zápasech se ukážou jako „?“.

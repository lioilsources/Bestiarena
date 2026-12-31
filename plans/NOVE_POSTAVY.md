# Plán: dvě nové postavy (meč a čtyři ruce)

Stav: **schváleno Olinem 31. 12. 2026** (kap. 7), sepsáno nad verzí 1.0.0.
Zadání: „Mia velký meč à la FF VII, nebo nová postava“ a „postava ve stylu Goro, 4 ruce a 2 nohy, nebo bohyně Kálí“.

## 1. Co se staví

| Přání | Rozhodnuto | Proč |
|---|---|---|
| Velký meč | **Nová postava** na Miině kostře, **Ája** (`aja`) | Mia je postavená na rychlých kopech. Meč by znamenal předělat jejích 22 úderů, postoj, chůzi i kryt (57 z 83 klipů), zahodit hodnocení soudců 7,06 a znovu ladit rovnováhu. Nová postava potřebuje stejných 57 klipů a Mia zůstane. |
| Víc rukou | **Původní bojovník se 6 pažemi a 2 nohama**, kluk **Quad** (`quad`) | Volba Olina. Proti 4 pažím je víc práce s pózami, siluety se snáz slévají a síť z obrázku se častěji rozpadne, viz rizika. |
| Kálí | **Ne** | Je to uctívaná bohyně živého náboženství. Bojovka, kde ji soupeř mlátí, urazí část hráčů (hra SMITE kvůli ní čelila protestům). Motiv víc paží jde použít bez ní. |

Pořadí: nejdřív Ája (menší riziko, prověří hru se třemi postavami), potom Quad.

**Originalita** (`docs/originalita.md`): bere se jen archetyp, tedy obří meč a mnohoruký silák. Nepřebírá se tvar
Buster Swordu (široký hranol s dvěma otvory), účes a oblek Clouda, ani Gorův cop, bronzová kůže, bederní pás
a Shokani. Jména těchto her nepatří do dat, hry ani do promptů pro generování obrázků.

## 2. Ája: velký meč

- **Vzhled (návrh):** strážkyně karanténní haly. Meč je vylomený kus hydraulických vrat: asymetrické ostří, na hřbetu
  zbytky ozubení, délka asi 1,5 m. Kostra Mia, ve hře zvětšená asi o 5 % (`scale` v `Data/anim/clips.json`).
- **Styl hry:** nejdelší dosah, pomalý rozběh, velké odtlačení a tlak na výdrž krytu. Slabina: zblízka a po minutí.

| | Mia dnes | Ája, výchozí odhad |
|---|---|---|
| Rozběh základních úderů | direkt `st_rp` i12 | rychlý jílec i13, řezy i16 až i22 |
| Dosah kapsle `len_mm` | 450 (`st_rp`) | jílec 350, řezy 1 000 až 1 300 |
| Zdraví, chůze vpřed | 170, 40 mm/sn | 165, 32 mm/sn |

- 22 úderů ve stejných kontextech jako Mia: asi 14 mečem, zbytek jílec, kop a rameno. Hod s párovou animací, velký úder
  je sek přes hlavu.
- **Z Mii jde převzít** jako základ 26 klipů (19 reakcí, 5 vstávání, 2 klipy oběti), jen s upravenými pažemi kvůli meči.
  **Nově** 57 klipů.

**Technicky:**
- Kostra: nová `Data/skeleton/aja.json` = Mia + kost `bx_weapon` v pravé ruce. Levá ruka se jílce drží přes IK;
  dnes má linka IK jen pro nohy, takže `build_clips.py` potřebuje IK paže.
- Meč je samostatná tuhá síť s vahou 1,0 na `bx_weapon`. Do TRELLIS jde postava **bez meče**, jinak se meč slije s tělem.
- Jádro: kapsle úderu vede od kosti jen **vodorovně dopředu** a kost má jednu polohu na kontext. První verze to obejde
  bez změny pravidel: víc kostí čepele (`blade_hi`, `blade_mid`, `blade_lo`) a až 3 kapsle v různých snímcích úderu.
  Když svislý sek nebude sedět s obrazem, přidá se kapsli volitelný druhý konec.
- Engine: stopa za úderem dnes jde z první kapsle po přímce, pro čepel musí jít od špičky meče po snímcích.
- Zvuky: máchnutí, zásah a kryt kovem, hlas, kroky.

## 3. Quad: šest rukou

- **Vzhled (návrh):** mladý cizí tvor (kluk) z klecí pod arénou, 2,1 m, dvě nohy, tři páry paží: horní mohutný,
  prostřední střední, spodní štíhlý. Chitinové
  pláty a svítící švy, ladí s Bestií. Bez náboženských znaků a šperků.
- **Styl hry:** silák a zápasník. Horní paže bijí, prostřední kryjí, spodní drží. Dva hody místo jednoho by chtěly nový vstup,
  proto první verze má jeden hod se širším dosahem a řetěz „horní, prostřední, spodní“.
- **Výchozí odhad:** zdraví 180, chůze 30 mm/sn, `push_front_mm` kolem 330, údery i13 až i20, velký cíl.
- **Klipy:** všech 83 vlastních. Nohy a trup jdou odvodit z Miiných generátorů, délky a polohy chodidel ne.

**Technicky:**
- Kostra: lidská + dva pletence navíc (`clavicle2_*` až `hand2_*` na `spine_04`, `clavicle3_*` až `hand3_*` na `spine_02`).
- **Největší riziko je síť.** `map_humanoid` v `conform_mesh.py` čeká dvě paže a u šesti by vzal tiše jen dvě nejbližší
  ose. Potřebuje vlastní mapování. UniRig nemusí další páry vůbec najít, stejně jako nenašel paže Bestie; tam pomohlo
  hledání paží přímo v síti (`find_arms`).
- Náhradní cesta: vygenerovat tělo se dvěma pažemi a oba další páry přidat jako zmenšené kopie horního, navázané zvlášť.
- Jádro bez změny: 16 kostí i 3 kapsle na úder stačí.
- Engine: `BestiaRig.cpp` zná dvě paže, přidat další dva páry (šedý režim).
- Siluety: se šesti pažemi si budou údery podobné, mez 0,75 hlídat už u cílových póz. Páry, které nebijí, drží u těla.

## 4. Společný základ: ze dvou postav na čtyři

Jádro má strop **přesně 4 postavy** (`MAX_FIGHTERS`), takže se obě vejdou. Pátá by ho musela zvednout.

| Místo | Dnes | Změna |
|---|---|---|
| `Tools/bestia/anim.go`, `game.go`, `anim_check.py`, `judge_kit.py`, `clip_timing.py` | seznam `mia`, `bestie` napevno | číst z `Data/fighters` |
| `clip_list.json`, `{opp}` | „ten druhý“ | nejdelší hodnota ze všech soupeřů; reakce kratší než hitstun ověřit v enginu |
| Zlaté otisky | postavy 0 a 1 podle abecedy, otisk všech dat | přegenerovat `sim test --update`. Staré záznamy zápasů přestanou platit. Zlaté běhy pokryjí všechny čtyři. |
| Turnaj | 2 postavy, 100 000 zápasů dá 500 na dvojici a stupeň | 6 dvojic postav, 40 účastníků: na stejných 500 je potřeba **400 000** zápasů (asi 65 s) |
| Žebřík | tři souboje: „ten druhý“, zrcadlo, „ten druhý“ | čtyři: tři soupeři a zrcadlo |
| Výběr postavy | dva řádky textu, šipkami dokola | funguje, ale chce mřížku čtyř s náhledem |
| Hlasatel, závěry, barvy stop | `win_mia`, `win_bestie`, `present.json`, `endings.json` | hlášky, texty a barvy pro obě |
| Kamera vítěze | výška hrudi podle `bestie` v kódu | číslo do dat postavy |
| `docs/originalita.md`, `licence.md`, `MANIFEST.yaml` | dvě postavy | doplnit |

## 5. Etapy

| Etapa | Obsah | Hotovo, když |
|---|---|---|
| **N0 Základ** | kap. 4 bez obsahu nových postav | gate projde, Mia a Bestie hrají stejně jako ve verzi 1.0.0 |
| **N1 Ája v šedém** | data, 22 úderů, kapsle, AI, rovnováha, kostra s mečem | `sim test`, turnaj: každá dvojice 45 až 55 %, hratelná šedá figura |
| **N2 Ája vzhled**, STOP | 3 koncepty → výběr Olina → síť, meč, řez 6 klipů | `anim check` 6/6, arch na síti; Olin schválí před zbytkem klipů |
| **N3 Ája celá** | 83 klipů, soudci, zvuky, závěr žebříku | `anim check` 83/83, siluety pod 0,75, soudci průměr aspoň 7 a nejvýš 10 % pod 6 |
| **N4 Quad v šedém** | jako N1; **hned na začátku zkouška sítě se 6 pažemi** | jako N1, a síť bez vrcholu bez váhy, nebo přepnutí na náhradní cestu |
| **N5 Quad vzhled**, STOP | jako N2 | jako N2 |
| **N6 Quad celý** | jako N3 | jako N3 |
| **N7 Vydání 1.1.0** | výběr postavy, žebřík, čerstvý hráč, balíček, trailer | `ue smoke`, `ue perf` p95 pod 16,7 ms, 100 KO bez pádu |

Každá etapa je vlastní PR.

## 6. Kolik to bude stát

Odhad doby běhu, když práci dělá Claude. Vychází z časů v `docs/lab/runs.jsonl`, nezahrnuje čekání na schválení
ani frontu na GPU (na L40S už to jednou byly skoro 2 hodiny).

| Část | Odhad | Podle čeho |
|---|---|---|
| N0 | 1 až 2 h | úpravy nástrojů, sestavení enginu 4 až 25 min |
| Ája (N1 až N3) | 6 až 8 h | pózy Mii včetně oprav 3,3 h, Bestie 2,3 h; k tomu data, meč, IK paže, zvuky, buildy |
| Quad (N4 až N6) | 10 až 14 h | totéž, žádné převzaté klipy, nové mapování sítě, dva páry paží navíc |
| N7 | 2 až 3 h | balíček v průměru 26 min, záznam a hraní |
| **Celkem** | **19 až 27 h** | |

- **GPU:** SPARK koncepty a zvuky, asi 1 h na postavu. L40S síť a kostra, jednotky až desítky minut na pokus.
- **Peníze:** žádná nová služba ani licence. Modely jsou tytéž jako u verze 1.0.0.
- **Od Olina:** odpovědi níže a dvě schválení vzhledu (N2, N5).

**Rizika podle závažnosti:** síť se 6 pažemi (náhradní cesta v kap. 3); meč procházející tělem a zemí (nová kontrola v
`anim check`); rovnováha šesti dvojic, kde dlouhý dosah Áji může dusit pomalého Quada; podobné siluety.

## 7. Rozhodnutí Olina (31. 12. 2026)

| # | Otázka | Rozhodnutí |
|---|---|---|
| 1 | Meč | nová postava, Mia zůstává |
| 2 | Víc rukou | původní bojovník se **6 pažemi** |
| 3 | Rozsah a pořadí | obě postavy, nejdřív meč |
| 4 | Jména | **Ája** (`aja`) a **Quad** (`quad`), Quad je kluk |
| 5 | Verze 1.0.0 | vyjde dřív, nové postavy patří do 1.1.0 |

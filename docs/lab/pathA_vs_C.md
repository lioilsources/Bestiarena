# Cesta A proti cestě C: tři útoky Mii (27. 12.)

Měření z plánu (kap. 3.4, „o poměru cest rozhodne měření v M3“). Cesta A znamená video → pohyb:
herecké video Wan 2.2 (SPARK), GVHMR na L40S (fronta `qctl`, job `bestiarena-b3-pathA`) a potom
`Tools/pipeline/retarget_smplx.py`. Cesta C je produkce, tedy pózy psané jako text (`build_clips.py`).
Srovnávají se `st_lp` (direkt), `st_rp` (přímý zadní) a `st_rk` (vysoký kop zadní nohou).
Čísla jsou v `docs/lab/pathA_vs_C.json`.

## Postup

- **Retarget.** SMPL-X i naše kostra stojí v klidu v T-póze, a proto každá naše kost převezme změnu
  globální rotace svého kloubu SMPL-X. Mezilehlé kosti páteře a krku vznikají slerpem dvou kloubů.
  Prsty, twist kosti, vlasy a šerpa se přebírají z klipu C. Klouby se drží v `limits_deg`.
- **Přečasování.** Zásah je snímek videa, ve kterém je zasahující kost nejdál od výchozí polohy.
  Začátek a konec jsou tam, kde tato vzdálenost klesne pod 10 a 15 % maxima. Recovery končí dřív,
  pokud herec navazuje druhou rukou: Wan natočil u direktu kombinaci direkt, zadní, direkt.
  Kotvy start, hit, active_end a end se proloží monotónní kubikou na snímky dat. Startup, active
  i recovery tak sedí přesně na `Data/moves`. Směr: zasahující kost v okamžiku zásahu míří dopředu (−Y).
- **Úklid.** Nejnižší bod chodidel leží na zemi. Chodidlo, které nekope a je níž než 190 mm, se
  stáhne na zem a drží ho IK (GVHMR nechává chodidla viset 5 až 15 cm nad zemí). Když stojná noha
  nedosáhne, pánev se k ní posune. Začátek a konec klipu se prolnou do střehu klipu C, ze kterého
  vycházejí i ostatní klipy (`--raw` prolnutí vypne). Root motion je stejný jako v jádru, u stojících
  útoků žádný.
- **Výběr záběru.** Ze dvou záběrů vyhrává ten, který projde branou. Pak rozhoduje menší přesah meze
  a nakonec vyšší průměr ViTPose conf v okně úderu.
- **Soudci.** Na každý úder dva čerství soudci Claude (rubrika anim-1, sada `judge_kit.py` na síti).
  Každý viděl obě verze pod náhodnými značkami X a Y a nevěděl, která je která. Klíč k značkám
  a verdikty jsou v `run/judge/pathA_vs_C/`.

## Výsledky

| Úder | Cesta | Záběr (conf) | `anim check` | IoU k cíli | Nejpodobnější jiný úder | Soudci (overall, průměr kritérií) | Skluz mm | Čas | GPU |
|---|---|---|---|---|---|---|---|---|---|
| st_lp | A | take2 (0,939) | ok (v 120, dv 74) | 0,527 | 0,497 (cr_rp) | 4, 5 → **4,42** | 7,7 | retarget 1,4 s / záběr | SPARK 405 s + L40S 109 s |
| st_lp | C | – | ok | 1,0* | 0,651 (cr_rp) | 8, 8 → **7,83** | 0,0 | ~2,3 min agenta | 0 |
| st_rp | A | take1 (0,908) | ok (v 180, dv 101) | 0,540 | 0,545 (throw) | 6, 6 → **6,17** | 14,6 | 1,4 s | SPARK 393 s + L40S 89 s |
| st_rp | C | – | ok | 1,0* | 0,649 (throw) | 8, 7 → **7,33** | 0,0 | ~2,3 min | 0 |
| st_rk | A | take2 (0,924) | ok (v 311, dv 118) | 0,403 | 0,467 (cr_rp) | 6, 6 → **6,17** | 17,1 | 1,6 s | SPARK 393 s + L40S 86 s |
| st_rk | C | – | ok | 1,0* | 0,357 (st_rp) | 8, 8 → **7,75** | 17,0 | ~2,3 min | 0 |

\* V cestě C píše autor nejdřív cíl a z něj odvozuje klíč zásahu, takže IoU 1,0 je dané konstrukcí
(`pipeline.md`, zámek cílů). U cesty A je to první nezávislé měření proti zamčeným cílům.

- **Brána.** Všechny tři klipy A projdou, s prolnutím i bez něj (`--raw`). Z šesti záběrů prošly
  bez úpravy čtyři. `st_rp` take2 neprošel kvůli skoku rychlosti ruky na začátku okna (dv 351,
  chyba odhadu v jednom snímku) a `st_rk` take1 kvůli skluzu stojné nohy (43 mm). A je blíž mezím:
  dv 118 u `st_rk` (mez 120), u C nejvýš 114.
- **Siluety.** Cíl A trefí jen z 40 až 54 %. Direkt z videa má v zásahu ohnutý loket (herec nedopnul),
  zadní míří asi 30° nahoru a kop jde svisle jako přední nebo sekerový kop místo obloukového se záklonem.
  Odlišnost od ostatních útoků je u A u obou úderů rukou lepší (0,50 a 0,55 proti 0,65), protože póza
  je méně kanonická. U kopu je horší (0,47 proti 0,36).
- **Soudci.** C vyhrál u všech tří úderů a u obou soudců. Rozdíl dělají `silhouette_match` (A 3 až 5,
  C 9) a u direktu i `readability` a `flow`: zásah A vypadá jako kryt. `contact` je u obou cest 8.
  Soudci u A chválí stojnou nohu a čitelné fáze kopu, u C vytýkají slabý nápřah.
- **Čas a cena.** A potřebuje na úder asi 6,6 min GPU na SPARKu (start Qwen, 2× Wan) a 1,5 min
  na L40S (2× GVHMR, špička VRAM 5,4 GB). Retarget trvá 1,5 s na záběr. Jednorázově jsem psal
  `retarget_smplx.py` a ladil úklid asi 40 min. C stojí jen čas agenta: 11 690 s na 83 klipů mia
  (M4a + M5a + oprava r3), tedy asi 2,3 min na klip, včetně kol soudců.

## Doporučení

**Pro tyto tři útoky zůstává cesta C, produkční klipy se nemění.** A teď prohrává tam, kde se měří
nejvíc: siluetou zásahu (průměr soudců 5,6 proti 7,6). Důvod není retarget. Herec z Wan 2.2 nehraje
úder přesně: direkt nedopne, kop je jiný typ než zadání a k tomu přidá další údery. Cestu A ponechat
jako nástroj s těmito úkoly:

1. **Krok 5 plánu, IK na cílovou pózu.** Zásah A dotáhnout k zamčenému cíli (ruka nebo noha jako cíl IK
   v okně kolem zásahu). Teprve pak má smysl A znovu měřit: fáze, váha a pohyb trupu z videa se tím
   spojí s tvarem zásahu z C.
2. **Kde A může vyhrát:** klipy bez ostrého cíle, tedy nástupy, výhry, posměch, čekání a možná reakce
   (cesta B). Tam se nehodnotí silueta zásahu, a lidský pohyb z videa je tam výhoda.
3. **Zadání videa:** jeden úder na video, žádná kombinace, a úder pojmenovat anatomicky („roundhouse,
   holeň vodorovně, trup v záklonu“). Wan 2.2 si jinak vybere vlastní variantu.

Licence: data SMPL-X jsou jen pro nekomerční užití. Npz ani SMPL sítě v gitu nejsou. Klipy A na naší
kostře leží jen v `run/assets/clips_pathA/` (mimo git). Do hry nejdou, dokud nebude licence vyřešená
(`docs/licence.md`).

## Reprodukce

```
blender -b --factory-startup -P Tools/pipeline/retarget_smplx.py -- mia st_lp st_rp st_rk --npz run/assets/l40s/pathA/npz
go run ./Tools/bestia anim check mia --clips run/assets/clips_pathA
blender -b --factory-startup -P Tools/pipeline/render_sheets.py -- mia --clips run/assets/clips_pathA/mixed --out run/assets/sheets/mia_pathA_mesh --mesh run/assets/mesh/mia/mia_mesh.fbx
python3 -I Tools/pipeline/judge_kit.py run/judge/pathA_vs_C/A mia --frames run/assets/sheets/mia_pathA_mesh/_frames --clips st_lp,st_rp,st_rk
```

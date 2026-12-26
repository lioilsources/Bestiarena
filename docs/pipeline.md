# Linka assetů (M3): kostry, klipy, měření, archy

Část M3, která nepotřebuje engine ani L40S. Vše jde z textu v repu. Velké soubory (FBX, PNG, MP4) leží
v `run/assets/` (mimo git, externí disk) a každý má řádek v `Assets/MANIFEST.yaml`.

## Příkazy

```
go run ./Tools/bestia anim all                 # rig + clips + check + sheets pro mia a bestie (asi 50 s)
go run ./Tools/bestia anim rig|clips|sheets [mia|bestie] [--mesh FBX]
go run ./Tools/bestia anim check               # měřicí brána, totéž: python3 -I Tools/pipeline/anim_check.py
go run ./Tools/bestia assets verify            # každý řádek manifestu: soubor existuje, sha256 sedí
go run ./Tools/bestia assets add <soubor> --tool T --licence L [--model M] [--prompt P] [--seed N]
go run ./Tools/bestia lab log "<co>" <s> [fail] --machine SPARK --model M --tool T --vram MB --cost '{...}' --ref R
```

Blender 5.3.1 (`brew install --cask blender`) běží jen bez okna: `blender -b --factory-startup -P <skript> -- …`.
Každý krok `anim` je jeden řádek v `docs/lab/runs.jsonl` (nástroj a verze, doba, špička RAM, metriky).
Log Blenderu: `run/logs/anim-*.log`. Python vždy s `-I`.

## Soubory

| Soubor | Co |
|---|---|
| `Data/skeleton/mia.json` | lidská kostra, jména a hierarchie UE5 Mannequina (root, pelvis, spine_01–05, neck_01–02, head, klíční kosti, paže, prsty, twist, nohy, ball, IK kosti), klidová póza T pro 1,70 m, navíc `bx_hair_*`, `bx_sash_01–03` |
| `Data/skeleton/bestie.json` | čtyřnohá kostra: páteř, krk, hlava, `bx_jaw`, rohy, krunýř, 4 nohy (lopatka, nadloktí, předloktí, tlapa; stehno, bérec, hlezno, tlapa), 2 kostěné paže `bx_arm_upper/lower`, `bx_claw`, ocas `bx_tail_01–10` + `bx_tail_club`; výška 2,1 m po lokty paží |
| `Tools/pipeline/bp_common.py` | sdílené: kostra z JSON, kapslová síť s automatickými vahami, FBX ven a zpět, render |
| `Tools/pipeline/build_rig.py` | referenční FBX (kostra + kapsle) → `run/assets/rig/<postava>/` |
| `Tools/pipeline/build_clips.py` | cesta C: pózy → klip FBX → zpětný import → `<klip>.bake.json` pro bránu |
| `Tools/pipeline/poses/<postava>/` | `_lib.json` pojmenované pózy, jeden JSON na klip |
| `Tools/pipeline/anim_check.py` | měřicí brána (jen standardní knihovna) |
| `Tools/pipeline/render_sheets.py` | arch 8 snímků na klip, arch siluet v okamžiku zásahu a jejich překryv |
| `Tools/pipeline/conform_mesh.py` | síť z L40S (TRELLIS + UniRig) převedená na naši kostru a znovu navážená |
| `Tools/pipeline/spark_actor.py` | cesta A: herecká videa Wan 2.2 na SPARKu |

**Kostra v JSON.** Souřadnice v mm, osy Blenderu: Z nahoru, postava hledí do −Y, levá strana je +X.
Natočení kostí (`roll`) je automatické: lokální X je boční pant (svět +X) u všech kostí mimo osu X, paže mají
lokální Z nahoru. Póza = lokální Euler XYZ ve stupních nad klidovou pózou. Každá kost má `limits_deg`
(meze kloubů pro bránu), `r_mm` (poloměr kapsle), nohy (`legs`) jsou řetězce IK se semínkem ohybu a pantem.
`sim_bones` převádí kosti z dat úderů (`hand_l`, `claw_l`, `tail`, `jaw`) na kosti kostry.

**Pózy a klip.** Klip má buď `move` (snímky z `Data/moves`), `frames_from` (reakce trvá hitstun úderu, který ji
vyvolá, např. `bestie.st_lp.hitstun`), nebo `frames` + `loop`. Klíče mají čas jako kotvu na data:
`start` = 1, `hit` = první aktivní snímek (= startup), `active_end`, `end` = startup + active − 1 + recovery,
s posunem (`hit-3`) nebo procentem smyčky (`50%`). Klíč = pojmenovaná póza + přepsané kosti, `pelvis_mm`,
`feet` (kotník v prostoru rootu), `feet_rot`, `ik`, `foot_lock`. Proložení je monotónní kubika (bez překmitu,
spojitá rychlost). Nohy řeší IK; chůze má generátor kroku (chodidlo na zemi stojí ve světě, `bestie` chodí
laterálním krokem LH, LF, RH, RF po čtvrtině cyklu). Výsledek se zapeče do FK na každý snímek, vyveze do FBX
a ten se znovu načte: brána měří to, co je v souboru.

## Měřicí brána (`anim check`)

| Kontrola | Mez |
|---|---|
| délka | počet snímků FBX = data (`startup + active − 1 + recovery`, hitstun, `frames`), rozsah 1…N |
| klidová póza | hlavy kostí v FBX = JSON do 2 mm |
| klouby | každá lokální rotace v `limits_deg` (+1°) |
| zem | žádný konec chodidla víc než 10 mm pod zemí |
| skluz | bod dotyku (kloub palce, špička tlapy) pod `plant_height_mm` se posune nejvýš o `slide_mm` (mia 25, bestie 30 mm) |
| skoky rychlosti | změna rychlosti koncového bodu za snímek pod `max_dv_mm_f` (mia 120 mm/sn² ≈ 430 m/s², tj. horní hranice zrychlení pěsti při úderu; bestie 160), rychlost pod `max_speed_mm_f` (mia 400 mm/sn = 24 m/s, kop; bestie 600 = 36 m/s, konec ocasu jako bič); u smyčky i přes šev |
| chůze | rychlost rootu = `walk_fwd_mm` postavy ±5 % |

Brána také hlásí polohu zasahující kosti v okamžiku zásahu v souřadnicích jádra (`hit_pos_sim_mm` v
`run/assets/clips/check.json`), ať jde porovnat s tabulkou póz v datech postavy.

## Výsledky 26. 12. (proxy kapsle)

12 z 12 klipů projde. Sada MVP na postavu: stoj, chůze vpřed, 3 údery, 1 reakce.

| Klip | Snímky | Klouby + ° | Skluz mm | Max v mm/sn | Max dv |
|---|---|---|---|---|---|
| mia_idle | 48 (smyčka) | 0 | 0 | 2 | 0 |
| mia_walk_fwd | 24 (smyčka, 40 mm/sn) | 0,6 | 0 | 136 | 45 |
| mia_st_lp (direkt) | 23 | 0 | 0 | 185 | 107 |
| mia_st_rp (přímý zadní) | 29 | 0 | 0 | 198 | 106 |
| mia_st_rk (obloukový kop) | 40 | 0,4 | 3 | 225 | 101 |
| mia_hit_high | 22 | 0 | 0 | 182 | 110 |
| bestie_idle | 64 (smyčka) | 0 | 0 | 49 | 9 |
| bestie_walk_fwd | 28 (smyčka, 32 mm/sn) | 0 | 26 | 147 | 48 |
| bestie_st_lp (sek kostěnou paží) | 31 | 0 | 0 | 205 | 117 |
| bestie_st_rp (bodnutí paží) | 40 | 0 | 2,5 | 330 | 134 |
| bestie_st_lk (kyj ocasu přes hřbet) | 47 | 0 | 0 | 455 | 148 |
| bestie_hit_high | 18 | 0 | 1,6 | 188 | 135 |

Siluety (průměr IoU z boku a zepředu, mez 0,75): mia lp/rp 0,54, lp/rk 0,43, rk/rp 0,34;
bestie lp/rp 0,68, lk/rp 0,65, lk/lp 0,59. Nejbližší jsou dva údery paží bestie, dají se oddělit výškou zásahu.

Archy: `run/assets/sheets/<postava>/<postava>_contact.png` a `_silhouettes.png` (+ `_silhouettes.json`),
na skutečné síti Mii `run/assets/sheets/mia_mesh/`.

## Síť z L40S

`conform_mesh.py` vezme `*_rigged_unirig.glb`, přiřadí klouby UniRigu našim kostem podle topologie (kořen
s páteří a dvěma nohama, hrudník s krkem a dvěma pažemi), síť zmenší na `height_mm`, napne ji do naší klidové
pózy, sloučí vrcholy rozdělené na švech UV (0,0005) a naváže automatickými vahami na kostru z JSON. Vrcholy bez
váhy dostanou nejbližší kost. Mia s1: 15 466 vrcholů → 2 578 po sloučení, 0 bez váhy, 2 s.
Bestie zatím ne: UniRig jí nedal řetězce kostěných paží a ocas i paže jsou v síti v jiné póze než naše klidová.
Potřebuje vlastní mapování (čtyřnožec) nebo nový běh UniRigu na síti v klidové póze.

## Co zbývá pro L40S (předávka `handoff/M3-5-l40s-pathA.md`)

- Herecká videa hotová 26. 12. na SPARKu (job `spark:1226-590`): Wan 134,5 s medián na video, Qwen start 126,7 s.
- GVHMR (záloha WHAM) na 6 videích `run/assets/pathA/mia/*/mia_*_take*.mp4` → rotace kloubů, výběr záběru
  měřením, přečasování na data a úklid stejnou bránou.
- Póza zásahu z obrázku jako cíl IK (cesta A, krok 5).
- Bestie: síť v klidové póze (TRELLIS z A-pózy nebo úprava) a auto-rig, pak `conform_mesh.py` s mapováním čtyřnožce.
- Čas a GPU minuty na úder každou cestou (A, B, C) pro srovnání v M3.

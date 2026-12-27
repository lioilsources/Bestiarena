# Linka assetů (M3): kostry, klipy, měření, archy

Část M3, která nepotřebuje engine ani L40S. Vše jde z textu v repu. Velké soubory (FBX, PNG, MP4) leží
v `run/assets/` (mimo git, externí disk) a každý má řádek v `Assets/MANIFEST.yaml`.

## Příkazy

```
go run ./Tools/bestia anim all                 # rig + clips + check + sheets pro mia a bestie (asi 50 s)
go run ./Tools/bestia anim rig|clips|sheets [mia|bestie] [--mesh FBX|auto]   # auto: síť postavy, archy do sheets/<postava>_mesh/
go run ./Tools/bestia anim check               # měřicí brána, totéž: python3 -I Tools/pipeline/anim_check.py
go run ./Tools/bestia anim check mia --clips run/assets/clips_pathA   # brána jen nad klipy jiné sady (cesta A)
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
| `Tools/pipeline/clip_timing.py` | délka klipu a pohyb kořene jádra z dat, sdílí ho `build_clips.py` i brána |
| `Tools/pipeline/gen_sfx.py` | zvuky zásahu, kroky a hlasy ze SPARKu (`sparkctl exec … audio-sfx`) → `run/assets/sfx/` |
| `Tools/pipeline/poses/<postava>/` | `_lib.json` pojmenované pózy, jeden JSON na klip |
| `Tools/pipeline/anim_check.py` | měřicí brána (jen standardní knihovna) |
| `Tools/pipeline/render_sheets.py` | arch 8 snímků na klip, arch siluet v okamžiku zásahu a jejich překryv |
| `Tools/pipeline/conform_mesh.py` | síť z L40S (TRELLIS + UniRig) převedená na naši kostru a znovu navážená (člověk i čtyřnožec) |
| `Tools/pipeline/spark_actor.py` | cesta A: herecká videa Wan 2.2 na SPARKu |
| `Tools/pipeline/gen_arena.py` | arény M5: pozadí, podlaha a stěna každé arény ve třech vzhledech (anime, pbr, lowpoly), Qwen-Image na SPARKu → `run/assets/arenas/<aréna>/<vzhled>/` |
| `Tools/pipeline/gen_audio.py` | hudba (ACE-Step), hlasatel (Kokoro) a zvuky rozhraní a řetězu (MOSS) ze SPARKu → `run/assets/audio/{music,announcer,ui}/` |
| `Tools/pipeline/retarget_smplx.py` | cesta A: GVHMR (SMPL-X) → naše kostra, přečasování na data, úklid nohou → `run/assets/clips_pathA/` |
| `Tools/pipeline/clip_list.json` | seznam 83 klipů na postavu (M5a), proti němu `anim check` hlásí pokrytí |
| `Tools/pipeline/face_shapes.py` | tvarové klíče obličeje (mrknutí, čelist, výrazy) procedurálně z hlavy sítě (M5a) |

**Kostra v JSON.** Souřadnice v mm, osy Blenderu: Z nahoru, postava hledí do −Y, levá strana je +X.
Natočení kostí (`roll`) je automatické: lokální X je boční pant (svět +X) u všech kostí mimo osu X, paže mají
lokální Z nahoru. Póza = lokální Euler XYZ ve stupních nad klidovou pózou. Každá kost má `limits_deg`
(meze kloubů pro bránu), `r_mm` (poloměr kapsle), nohy (`legs`) jsou řetězce IK se semínkem ohybu a pantem.
`sim_bones` převádí kosti z dat úderů (`hand_l`, `claw_l`, `tail`, `jaw`) na kosti kostry.

**Pózy a klip.** Klip má buď `move` (snímky z `Data/moves`), `frames_from` (reakce trvá hitstun úderu, který ji
vyvolá, např. `bestie.st_lp.hitstun`; dál `fighter.dash.frames` z dat postavy, `sim.GETUP_FRAMES` z `Match.h`
a `jump.airtime` = doba ve vzduchu skoku jádra), nebo `frames` + `loop`. `root_motion` přehraje pohyb kořene jádra
přesně po snímcích (`burst` dash, backdash, sidestep, roll; `arc` jump) a brána ověří, že klip urazí totéž (±5 mm).
`feet_space: world` dělá z klíčů `feet` polohy ve světě: stojící chodidlo je jedna opakovaná hodnota, takže neklouže. Klíče mají čas jako kotvu na data:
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
na skutečné síti `run/assets/sheets/mia_mesh/` a `run/assets/sheets/bestie_mesh/`.

## M4a: 29 klipů na postavu a zvuky (26. 12.)

Sada MVP podle plánu kap. 1.4, stejné kódy u obou postav (seznam, délky a mapování na stavy jádra:
`handoff/M4-assets.md`): pohyb 8 (`idle walk_fwd walk_back dash backdash sidestep crouch jump`), údery 8 (data
`Data/moves`, žádná změna dat ani otisků), obrana 3 (`block block_crouch throw_break`), reakce 6 (`hit_high hit_mid
hit_low launch knockdown ko`), vstávání 2 (`getup getup_roll`), prezentace 2 (`intro win`).

- `anim check`: **58 z 58** klipů projde. Na hraně: bestie `hit_mid` dv 158 a `dash` 157 (mez 160), bestie `walk_back`
  skluz 28,8 mm (mez 30), mia `knockdown` dv 120 (mez 120), mia `dash` klouby +0,92° (tolerance 1°).
- Siluety (8 úderů, 28 dvojic, mez 0,75): síť mia nejvýš `cr_rp`/`st_lp` 0,651, bestie `st_lp`/`st_rp` 0,609;
  kapsle mia 0,599, bestie 0,68. Archy `run/assets/sheets/{mia,bestie}{,_mesh}/`.
- Autorství: pózy psal agent (cesta C) s pomocným generátorem, mia 40 min, bestie 11 min (`docs/lab/runs.jsonl`).
- Pasti: Blenderova IK nohou přeskočí na druhou stranu, když je kořen otočený víc než asi 60° nebo koleno hodně složené;
  pády proto drží cíle nohou tam, kde nohy leží v FK, a `getup_roll` mia je kolébka (celý kotoul se do 22 snímků jádra
  nevejde pod mez dv). Pózy `down` a `crouch` v `_lib.json` nesou čísla nohou, na která spoléhají pády a vstávání.
  Brána hlídá zem jen u chodidel: v `down` může ocas nebo břicho sítě bestie zajet pod podlahu.

**Zvuky.** `gen_sfx.py` přes `sparkctl exec bestiarena audio-sfx`, model MOSS-SoundEffect v2 (služba ai-audio):
27 zvuků, 23 ve dvou variantách a 4 v jedné (50 souborů), WAV mono 48 kHz, `run/assets/sfx/` + `sfx.json` (prompt, seed, doba). Jména událostí z dat
(`punch_light` …) jsou jména souborů. Měření: 55 s na požadavek s `variations: 2`, ale obě varianty byly bitově stejné,
a stejné i s jiným seedem; jeden požadavek (`variations: 1`) trvá 28 s, druhá varianta proto mění znění promptu.
Krátké zvuky občas vrátí prázdný výstup z dodatečné úpravy služby (`ffprobe … N/A`, i po dvou zněních u `block`,
`mia_grunt_attack`, `mia_hurt`), nebo skoro ticho (`footstep_mia` −53 dBFS); skript zkusí jiné znění a tichý
výsledek zahodí.
Výstupy jsou krátké (úder 0,1 až 0,4 s), služba ořízne ticho sama.

## Síť z L40S

`conform_mesh.py` vezme `*_rigged_unirig.glb`, přiřadí klouby UniRigu našim kostem podle topologie (kořen
s páteří a dvěma nohama, hrudník s krkem a dvěma pažemi), síť zmenší na `height_mm`, napne ji do naší klidové
pózy, sloučí vrcholy rozdělené na švech UV (0,0005) a naváže automatickými vahami na kostru z JSON. Vrcholy bez
váhy dostanou nejbližší kost. Mia s1: 15 466 vrcholů → 2 578 po sloučení, 0 bez váhy, 2 s.

**Bestie (čtyřnožec, 26. 12.).** Síť `bestie_quad_q20_4_s1` (L40S, TRELLIS + UniRig, 37 kostí) z kola 2 obrázků:
dvě kostěné paže, ocas s kyjem, nejčistší silueta (`q20_1` má stejnou topologii kostí a jde stejnou cestou).
Mapování čtyřnožce (`map_quadruped`) jde jen podle topologie: kyčelní uzel (první kost s 3+ dětmi) má dvě boční
děti = zadní nohy, středové dítě dopředu = páteř a dozadu = ocas; páteř končí ramenním uzlem (boční děti = přední
nohy s lopatkou, středové = krk), krk končí hlavou (středové dítě = čelist, boční = rohy). UniRig kostěným pažím
řetězec nedal (jen 8 listů: 4 tlapy, 2 rohy, čelist, ocas), proto `find_arms` hledá paže v síti: vrcholy víc než
0,25 m nad páteří, za krkem a víc než 0,12 m od osy, rozdělené na strany; středová lomená čára podél hlavní osy
(12 přihrádek) prodloužená 0,15 m do ramene. Řetězce s víc našimi kostmi než klouby UniRigu (páteř, ocas 10 + kyj,
paže) se dělí podle podílů délky naší klidové kostry. Měřítko: průměrná výška kloubů čtyř nohou = JSON (980 mm).
Kosti bez protějšku (lopatky, čelist, krunýř) drží odsazení z JSON od rodiče, otočené zpět rotací rodiče z klidové
pózy do pózy sítě, takže je napnutí do klidové pózy nese tuhě s rodičem. Napnutí otočí paže (v síti nahoru a dozadu)
i visící ocas do naší klidové pózy. Výsledek: 27 862 vrcholů → 4 640 po sloučení, **0 bez váhy** (i před napnutím),
46 skupin, výška 2 092 mm, 0,6 s. Mia se stejným skriptem dává stejný report jako dřív (2 578 vrcholů, 0 bez váhy).

```
blender -b --factory-startup -P Tools/pipeline/conform_mesh.py -- bestie run/assets/l40s/rig/bestie_quad/rig/bestie_quad_q20_4_s1_rigged_unirig.glb
blender -b --factory-startup -P Tools/pipeline/render_sheets.py -- bestie --out run/assets/sheets/bestie_mesh --mesh run/assets/mesh/bestie/bestie_mesh.fbx
```

Všech 6 klipů bestie na síti projde branou (brána měří kostru, síť je na ni navázaná), archy
`run/assets/sheets/bestie_mesh/`: siluety na síti lk/lp 0,53, lk/rp 0,58, lp/rp 0,61 (mez 0,75). Známé vady: drobné
plovoucí kousky krunýře ze sítě TRELLIS (3 komponenty, 19 vrcholů) a ostny krunýře u kořene paží se při napnutí
paží zvednou.

## M5a: 83 klipů mia, cílové siluety, pokrytí, tvary obličeje (26. 12.)

**Nástroje.** Každý soubor úderu (22 úderů) má nahoře klíč `"target"`: jeden klíč bez `"at"` (stejná pole jako klíč),
zamýšlená póza zásahu. `build_clips.py` z něj upeče jednosnímkový `<char>_<klip>.target.fbx` a cestu zapíše do
`bake.json` (`target_fbx`). `render_sheets.py` cíl vykreslí stejnou kamerou jako zásah (šedé řádky pod siluetami),
spočte IoU(cíl, klip ve snímku zásahu) pro obě kamery a do `<char>_silhouettes.json` zapíše `targets`,
`target_iou_min`, `target_iou_avg` a `max_pair` (nejpodobnější dvojice úderů, mez dál 0,75).
`anim_check.py` hlásí pokrytí proti `Tools/pipeline/clip_list.json` (83 klipů na postavu; `{me}`, `{opp}`,
`{power}` = `pw_rk` u mia, `pw_rp` u bestie; `a|b` = ten úder, který existuje): chybějící klipy, délky mimo zdroj
snímků ze seznamu a klipy navíc. Pokrytí návratový kód nemění. U `idle` seznam délku nepředepisuje (smyčka);
`block`/`block_crouch` trvají `{opp}.max.blockstun`, nejdelší blockstun soupeře (teď 20 snímků), kratší blockstun
z klipu vyblenduje dřív (dřív bestie brala délku z jednoho úderu mia, `st_lk`, a to byla chyba).

**Výsledky mia.** 54 nových souborů pózy (14 úderů M4/M5, 40 pohybů, reakcí, vstávání a prezentací), všech 83 klipů
projde branou (`anim check`: 166/166 s bestie, pokrytí mia 83/83, bestie 83/83). Siluety na síti: nejpodobnější
dvojice `cr_rp`/`st_lp` 0,651 (mez 0,75). Cílové IoU viz níže (zámek cílů).

**Poučení z autorství (cesta C).** Mezi IK a FK nohou přepínat jen tam, kde FK póza odpovídá IK výsledku: přesné
FK nohou ve stoji a podřepu jsou přečtené z upečených klipů (rotace `thigh/calf/foot` snímku 1), jinak IK
s částečným vlivem přeskočí na druhé řešení a brána hlásí skoky. Zvednutá noha v IK potřebuje `foot_lock` 0
a FK nápovědu blízko cíle; v hlubokém podřepu cíl výš než ~170 mm IK nedosáhne. Patu zvednout přes
`pivot_on_ball`, ne `feet_rot` samotný (špička jde do země). Brána měří zrychlení jako vektor, takže úder potřebuje
3–5 snímků náběhu s klesající rychlostí do zásahu (`blend` mezi klíči, smoothstep). Klíče `feet` jsou v prostoru
kořene posunuté jen o `root_mm`, rotace kořene je neotáčí. Dávka s `root_motion` (`roll_fwd`) dosedne až tam,
kde se kořen skoro zastavil (snímek 18 z 22), jinak noha klouže.

**Tvary obličeje.** `Tools/pipeline/face_shapes.py` (Blender bez okna) přidá síti `blink_l`, `blink_r`, `jaw_open`,
`angry`, `pain`, `smile` jako tvarové klíče z procedurálních posunů v souřadnicích hlavy a zapíše
`run/assets/mesh/mia/mia_mesh_face.fbx`, `mia_face_shapes.png` a `mia_face_shapes.json`. Mezera: síť mia má
na celou hlavu 411 vrcholů a obličej je pár desítek trojúhelníků, oči a ústa jsou jen v textuře. Klíče hýbou
4–24 vrcholy, mrknutí ani úsměv nejsou vidět, `jaw_open` jen lehce spustí bradu. Pro výraz je potřeba hlava
s vyšším rozlišením (retopo obličeje) nebo výrazy v textuře (výměna UV/obtisku očí a úst). Bestie má čelist
jako kost `bx_jaw`, takže otevření tlamy jde klipem bez tvarových klíčů.

```
blender -b --factory-startup -P Tools/pipeline/face_shapes.py -- mia
```

## M5a: generátory póz, zámek cílů, sada pro soudce, kola soudců (27. 12.)

**Generátory.** Soubory póz nepíše nikdo ručně: `python3 -I Tools/pipeline/gen_poses_mia.py` (moduly
`mia_gen_*.py`) a `python3 -I Tools/pipeline/gen_poses_bestie.py` je zapíšou celé znovu, dva běhy po sobě dají
bajtově stejné soubory (pořadí přes slovníky, ne množiny). Ruční jsou jen `_lib.json` a `block*.json`.

**Cíl napřed, zámek cílů.** Plán kap. 1.4: úder začíná siluetou a končí porovnáním s ní. V cestě C píše autor (agent)
cílovou pózu jako první a klíč zásahu z ní odvodí, proto je IoU(cíl, zásah) 1,0 a samo o sobě nic neměří. Měřítkem
se stává teprve tím, že cíl zůstane pevný: `Tools/pipeline/targets.lock.json` drží otisk (sha256) cíle každého
úderu a `anim check` selže, když útok cíl nemá, když v zámku chybí, nebo když se cíl od zamčení změnil. Úprava
klipu (přečasování dat, ladění klíčů, IK) se tak proti cíli opravdu změří; posunout cíl ke klipu jde jen vědomě
(`python3 -I Tools/pipeline/anim_check.py --lock`, důvod do commitu). Nezávislý cíl (obraz z cesty A, ruční póza)
přijde s L40S; pak IoU pod 1 je očekávané a mez se nastaví kalibrací.

**Sada pro soudce.** `go run ./Tools/bestia anim kit [postava] --out run/judge/<kolo>` (`judge_kit.py`): na úder
jeden obrázek, 8 snímků v mřížce 4×2 oříznutých kolem postavy (jeden výřez pro všechny snímky, pohyb zůstane
vidět), pod nimi cíl z boku a zepředu a vedle silueta zásahu klipu ze stejných kamer, plus `index.json`.
Dřívější pruh 8×1 zmenšil model soudce tak, že končetiny nebyly čitelné, a soudci porovnávali pohled 3/4
s ortografickým cílem.

**Kola soudců** (rubrika anim-1, čerství soudci Claude, verdikty v `docs/builds/b005`–`b008/`):

| Kolo (build) | Sada | mia průměr, pod 6 | bestie průměr, pod 6 |
|---|---|---|---|
| r1 (b005) | pruh 8×1 | 6,14, 3/22 | 6,14, 4/22 |
| r2 (b006) | pruh 8×1 | 6,73, 1/22 | 6,50, 0/22 |
| r3 (b007) | pruh 8×1 | – | 6,09, 3/22 |
| r4 (b008), dvojice 1 (`anim_<postava>_A/B.json`) | mřížka + siluety | 6,86, 0/22 | 6,71, 0/22 |
| r4 (b008), dvojice 2 (`<postava>_scores_a/b.json`) | mřížka + siluety | 7,25, 0/22 | 7,03, 0/22 |
| **r4 (b008), všichni 4 soudci** (`<postava>_avg.json`) | mřížka + siluety | **7,06, 0/22** | **6,86, 0/22** |

Cíl M5a (průměr ≥ 7, nejvýš 10 % pod 6) se měří průměrem všech čtyř soudců r4 (dvě nezávislé dvojice, každý
soudce čerstvý, stejná sada): podmínka „pod 6“ splněná u obou (0/44, všechny klipy `pass` u všech soudců),
průměr splněný u mia (7,06), u bestie chybí 0,14 (6,86). Dvojice se liší o 0,3–0,4 bodu (první dvojice by
nesplnila ani mia, druhá obě postavy), proto se nehlásí jedna z nich. r4 je poslední kolo M5a. `silhouette_match` je v r4 všude 8–9; body berou `distinctness`
(mia: `ds_rp`≈`st_rp`, `jp_lk`≈`jp_rk`, `ch_lk`/`st_lk`/`cr_lk`; bestie: tři vzepětí `po_lp`/`po_rp`/`pr_rp`)
a čitelnost (bestie `wu_rp` průnik hlavy do hrudi, `pr_rk` ocas nahoře u nízkého úderu, `st_rp` paže schovaná za
tělem ve 3/4; mia `wu_lk`, `wu_rp` pěst se natáhne až po zásahu, `jp_rp`). Rozptyl mezi soudci je ±0,3–0,4
(bestie r2 6,5 → r3 6,09 na podobných klipech), rubrika ještě neprošla kalibrací na 18 klipech (WORKFLOW kap. 5),
takže číslo je druhé oko, ne brána. Otevřené vady: dosed `getup_roll_fwd` až snímek 18 z 22, lýtka mia vleže
zvednutá o 200–300 mm, `wu_rk` bestie skluz zadních nohou 25 mm (mez 30), kyj bestie se v `pw_rp`/`st_rk` boří
do podlahy (brána kolizi ocasu se zemí neměří).

## Cesta A: retarget GVHMR (27. 12.)

`retarget_smplx.py` (Blender bez okna) čte npz z GVHMR (`smpl_params_global__*`, 16 fps). Rotace přenese
na naši kostru přes změnu globální rotace (obě kostry mají klidovou T-pózu), najde okno úderu, přečasuje ho
kotvami start, hit, active_end a end na snímky dat, postaví chodidla na zem a zamkne je IK. Začátek a konec
prolne do střehu klipu C, vybere záběr podle brány a ViTPose a zapíše `run/assets/clips_pathA/` a sadu
`mixed/` pro siluety proti všem útokům. Produkční klipy nikdy nepřepisuje. Srovnání s cestou C a doporučení:
`docs/lab/pathA_vs_C.md`. Všechny tři klipy A projdou branou, soudci ale dávají přednost C (5,6 proti 7,6),
protože zásah A neodpovídá cíli.

## Co zbývá pro L40S (předávka `handoff/M3-5-l40s-pathA.md`)

- Herecká videa hotová 26. 12. na SPARKu (job `spark:1226-590`): Wan 134,5 s medián na video, Qwen start 126,7 s.
- GVHMR (záloha WHAM) na 6 videích `run/assets/pathA/mia/*/mia_*_take*.mp4` → rotace kloubů, výběr záběru
  měřením, přečasování na data a úklid stejnou bránou.
- Póza zásahu z obrázku jako cíl IK (cesta A, krok 5).
- Čas a GPU minuty na úder každou cestou (A, B, C) pro srovnání v M3.

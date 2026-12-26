# M4-assets: klipy a zvuky pro engine

- **Role:** Pohyb → Engine (import)
- **Zadal:** Integrátor, 2026-12-26
- **Položka:** `M4a` v `plans/progress.yaml`
- **Brief role:** `docs/roles/`

## Cíl
Engine agent naimportuje 29 klipů na postavu (FBX) a sadu zvuků zásahu do `Content/` (mimo git) a napojí je
na stavy jádra. Tahle předávka říká, kde soubory leží a jak se jmenují. Import ani `ue` příkazy tahle položka nedělala.

## Soubory (vše v `run/assets/`, mimo git, každý soubor má řádek s sha256 v `Assets/MANIFEST.yaml`)

| Co | Cesta |
|---|---|
| Síť navázaná na kostru | `run/assets/mesh/<postava>/<postava>_mesh.fbx` |
| Klip (kostra + kapslová proxy, 60 fps) | `run/assets/clips/<postava>/<postava>_<klip>.fbx` |
| Měření klipu (po zpětném importu) | `run/assets/clips/<postava>/<postava>_<klip>.bake.json`, souhrn `run/assets/clips/check.json` |
| Archy snímků a siluet na síti | `run/assets/sheets/<postava>_mesh/` |
| Zvuky (WAV mono 48 kHz 16 bit, 2 varianty) | `run/assets/sfx/<zvuk>_1.wav`, `<zvuk>_2.wav`; popis `run/assets/sfx/sfx.json` |

Armatura v každém FBX se jmenuje `Armature` (UE nepřidá další kořen), akce `<postava>_<klip>`, snímky 1…N.
Kostra: `Data/skeleton/<postava>.json` (mia = jména UE5 Mannequina, bestie = vlastní čtyřnožec).

## Klipy (stejné kódy u obou postav, `<postava>_<klip>`)

| Skupina | Klipy | Délka podle |
|---|---|---|
| Pohyb (8) | `idle`, `walk_fwd`, `walk_back` (smyčky), `dash`, `backdash`, `sidestep`, `crouch` (smyčka), `jump` | `Data/fighters` (`dash.frames` …), `jump.airtime` = doba ve vzduchu jádra |
| Údery (8) | mia: `st_lp st_rp st_lk st_rk cr_lk cr_rp jp_rk throw`; bestie: `st_lp st_rp st_lk st_rk pr_lk pr_rp po_rk maul` | `Data/moves/<postava>/<úder>.json`: startup + active − 1 + recovery (pole `anim` úderu = jméno klipu) |
| Obrana (3) | `block`, `block_crouch`, `throw_break` | blockstun úderu soupeře, `BREAK_RECOVER` |
| Reakce (6) | `hit_high`, `hit_mid`, `hit_low`, `launch`, `knockdown`, `ko` | hitstun úderu soupeře, `ROUND_PAUSE` |
| Vstávání (2) | `getup`, `getup_roll` | `GETUP_FRAMES`, `ROLL_FRAMES` (`Match.h`) |
| Prezentace (2) | `intro` (90), `win` (120) | pevně |

Přesný zdroj délky každého klipu je pole `move`, `frames_from` nebo `frames` v `Tools/pipeline/poses/<postava>/<klip>.json`
(výpočet `Tools/pipeline/clip_timing.py`). Stav jádra → klip: `FS_STAND` idle/walk podle rychlosti, `FS_CROUCH` crouch,
`FS_DASH` dash, `FS_BACKDASH` backdash, `FS_SIDESTEP` sidestep (pro krok vpravo zrcadlit kořen), `FS_JUMP` jump,
`FS_ATTACK` úder, `FS_BLOCKSTUN` block / block_crouch (`crouch_block`), `FS_HITSTUN` hit_* podle `reaction` úderu,
`FS_AIR` launch, `FS_DOWN` poslední snímek knockdown, `FS_GETUP` getup, `FS_ROLL` getup_roll, `FS_RECOVER` throw_break,
`FS_KO` ko. Reakce podle `reaction`: `high_light`/`high_heavy` → hit_high, `mid_heavy` → hit_mid, `low_*` → hit_low,
`launch` → launch, `knockdown` → knockdown.

**Kořen.** Klipy nesou pohyb kořene jádra (chůze `walk_*_mm`, dash/backdash/sidestep/roll přesně podle `burst()`,
oblouk skoku podle `jump.vy` a `gravity`; snímek k = stav před k-tým tikem). Polohu postavy ale řídí jádro: v enginu
kořen klipu odečíst (root motion vypnout, in-place) a brát polohu ze `FighterState`. Vzdušné údery (`jp_rk`, `po_rk`)
mají kořen zvednutý o stálou výšku, aby silueta seděla; v enginu výšku dává jádro (`y`).

## Zvuky (`run/assets/sfx/`)

Jména událostí z `Data/moves` (`events[].sfx`) jsou 1:1 jména souborů: `punch_light punch_heavy kick_light kick_heavy
claw_light claw_heavy tail_whip tail_sweep bite headbutt pounce maul throw`. Navíc společné: `hit_light hit_heavy block
whoosh_light whoosh_heavy ko footstep_mia footstep_bestie`, hlasy `mia_grunt_attack mia_grunt_effort mia_hurt
bestie_roar bestie_snarl bestie_hurt`. Většina ve dvou variantách (`_1`, `_2`) na náhodné střídání; jen jednu
variantu (`_1`) mají `block`, `mia_grunt_attack`, `mia_hurt` a `footstep_mia` (druhá vyšla prázdná nebo tichá). Seznam
souborů na zvuk je `files` v `run/assets/sfx/sfx.json`, ať engine počet variant nečte natvrdo.

## Hotovo, když
- [ ] engine test: každý klip existuje, má délku z dat a kosti (plán kap. 2.6)
- [ ] zvuk zásahu, krytu a KO zní ve hře ze stavu jádra (`EV_HIT`, `EV_BLOCK`, `FS_KO`)

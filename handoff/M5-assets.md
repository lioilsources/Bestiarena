# M5-assets: 83 klipů na postavu, nové stavy jádra a filmové příznaky pro engine

- **Role:** Pohyb a Jádro → Engine (M5b, import a napojení)
- **Zadal:** Integrátor, 2026-12-26
- **Položky:** `M5a-1` až `M5a-4` v `plans/progress.yaml`
- **Předchozí předávka:** `handoff/M4-assets.md` (cesty, armatura, zvuky platí dál)

## Cíl
Engine naimportuje plnou sadu 83 klipů na postavu a napojí je na nové stavy, události a příznaky jádra M5a.
Tahle položka engine nespouštěla (žádný `ue` příkaz). Klipy jsou cestou C, každý prošel `anim check`.

## Soubory (v `run/assets/`, mimo git, řádky s sha256 v `Assets/MANIFEST.yaml`)

| Co | Cesta |
|---|---|
| Klip (60 fps, armatura `Armature`, akce `<postava>_<klip>`) | `run/assets/clips/<postava>/<postava>_<klip>.fbx` (+ `.bake.json`) |
| Seznam 83 klipů, skupiny a zdroj délky | `Tools/pipeline/clip_list.json` |
| Pózy (zdroj klipu) | `Tools/pipeline/poses/<postava>/<klip>.json` |
| Archy snímků, siluet a cílových siluet na síti | `run/assets/sheets/<postava>_mesh/` |
| Síť mia s tvary obličeje | viz `docs/pipeline.md`, oddíl M5a |

## Klipy (stejné kódy u obou postav)

| Skupina | Klipy |
|---|---|
| Pohyb (14) | `idle idle_b walk_fwd walk_back dash backdash sidestep sidestep_r crouch jump jump_fwd jump_back turn land` |
| Útoky (29) | 22 úderů (pole `anim` v `Data/moves`), `throw_hit`, `thrown`, `power_victim`, `whiff_st_rp whiff_st_rk whiff_ds_rp whiff_power` |
| Obrana (6) | `block block_crouch guard guard_crouch guard_break throw_break` |
| Reakce (19) | `hit_high hit_mid hit_low hit_high_heavy hit_mid_light hit_low_heavy hit_side_l hit_side_r hit_air launch knockdown fall_back fall_face crumple wall trip down_hit ko ko_face` |
| Vstávání (5) | `getup getup_roll getup_roll_fwd getup_side getup_face` |
| Prezentace (10) | `intro intro_b win win_b lose select select_b taunt wait outro` |

Údery mia: `st_lp st_rp st_lk st_rk cr_lp cr_rp cr_lk cr_rk jp_lp jp_rp jp_lk jp_rk ss_rk ds_rp ds_lk wu_lk wu_rk wu_rp ch_lk ch_rk throw pw_rk`.
Bestie: `st_lp st_rp st_lk st_rk pr_lp pr_rp pr_lk pr_rk po_lp po_rp po_lk po_rk ss_rk ds_rp ds_lk wu_lk wu_rk wu_rp ch_lk ch_rk maul pw_rp`.

## Stav jádra → klip (`Data/anim/clips.json`, klíče `states`)

Platí mapování z M4 a navíc:

| Jádro (`FighterState`) | Klip |
|---|---|
| `FS_ATTACK` | úder podle `move` (krátké jméno po tečce); velký úder `pw_*` přijde z běžného úderu v rozběhu (výměna klipu v půlce) |
| `FS_ATTACK`, úder minul (`connected == false`) a snímek > poslední aktivní | `whiff_*` podle `whiff` v `clips.json` od prvního snímku zotavení |
| `FS_SIDESTEP` se `sdir == -1` | `sidestep_r` |
| `FS_JUMP` s `vf > 0` / `vf < 0` | `jump_fwd` / `jump_back` |
| `FS_LAND` | `land` |
| stoj a držený kryt (vstup vzad nebo tlačítko krytu, ne v blockstunu) | `guard`, skrčený `guard_crouch` |
| `FS_BLOCKSTUN` | `block`, skrčený `block_crouch`; klip trvá nejdelší blockstun soupeře (`<soupeř>.max.blockstun`, teď 20 snímků), kratší blockstun z něj vyblenduje dřív |
| `FS_GUARDBREAK` (nový) | `guard_break` |
| `FS_HITSTUN` | podle `hit_zone` (`HZ_HIGH/MID/LOW`) a váhy reakce úderu: lehký `hit_high`/`hit_mid_light`/`hit_low`, těžký `hit_high_heavy`/`hit_mid`/`hit_low_heavy`; `hit_side != 0` u lehkého zásahu do středu → `hit_side_l` (+1) / `hit_side_r` (−1) |
| `FS_AIR` po druhém a dalším zásahu ve vzduchu (`juggle > 0`) | `hit_air`, jinak `launch`; dopad podle `face_down`: `fall_face`, jinak `fall_back` |
| `FS_AIR` po nízkém pádovém úderu (`reaction` knockdown a `level` low) | `trip` |
| `FS_CRUMPLE` (nový) | `power_victim`, když `power_hit`, jinak `crumple` |
| `FS_WALL` (nový) | `wall` |
| `FS_DOWN` | poslední snímek `knockdown` (`face_down`: `fall_face`); událost `EV_GROUND` → `down_hit` |
| `FS_GETUP` | `getup`, z břicha (`face_down`) `getup_face` |
| `FS_ROLL` | `sdir == 1` `getup_roll_fwd`, jinak `getup_roll` |
| `FS_THROWING` / `FS_THROWN` | `throw_hit` / `thrown` (párové, `THROW_PAIR_FRAMES` = 54 snímků od chycení) |
| `FS_KO` | `ko`, s `face_down` `ko_face` |

**Hod v páru.** Při chycení jádro postaví oběť do vzdálenosti `push_front(útočník) + push_front(oběť) + pair.gap_mm`
(80 mm, `Data/moves/<postava>/<hod>.json`, pole `pair`) před útočníka, tváří v tvář. Klipy `throw_hit` a `thrown`
jsou napsané pro tuto vzdálenost (mia proti bestii 860 mm); přehrát je od snímku chycení obě naráz.

## Nové události (`FighterState::event`, jeden snímek)

| Událost | Kdy | Návrh pro engine |
|---|---|---|
| `EV_WALL` | náraz na stěnu (jen aréna se stěnami, `arena_walls()`) | hláška „stěna“, prach, zvuk `hit_heavy` |
| `EV_GROUND` | zásah ležícího | `down_hit`, zvuk `hit_heavy` |
| `EV_CRUMPLE` | složení po těžkém zásahu | zvuk `hit_heavy`, hlas `hurt_*` |
| `EV_GUARDBREAK` | rozražený kryt | hláška, zvuk `block` + `hit_heavy` |

## Filmové příznaky (`MatchState`)

| Pole | Význam |
|---|---|
| `cine` | `CI_NONE`, `CI_POWER` (zasáhl velký úder), `CI_KO` (poslední rána kola) |
| `cine_t` | snímky do konce příznaku (`CINE_POWER` 60, `CINE_KO` 60 = pauza kola) |
| `cine_who` | útočník (0 nebo 1; u remízy KO −1) |

Jádro během příznaku běží dál stejným tempem (determinismus). Zpomalení a kamera jsou čistě obraz.

## Další stav pro HUD a obraz

- `guard_state(s, d, i)`: `GS_FULL`, `GS_WORN`, `GS_CRACKED`, `GS_BROKEN` (meter `guard` z 70 mia / 80 bestie).
- `arena_radius(s, d)`, `arena_walls(s, d)`: aréna z `Data/arenas` (`dome` index 0 bez stěn, `roof` 4,5 m se stěnami);
  `start_match(d, p1, p2, arena)`, záznam nese řádek `arena <jméno>`.
- `hit_zone`, `hit_side`, `face_down`, `power_hit`, `wall_hit`, `ground_hit` v `FighterState`.
- Nové stupně AI: `beginner`, `easy`, `medium`, `hard`, `master` (výběr v menu, `-BestiaAI=`).

## Stav assetů (27. 12.)
- `anim check` 166/166, pokrytí 83/83 u obou postav, cíle zamčené (`Tools/pipeline/targets.lock.json`).
- Siluety na síti: nejpodobnější pár mia `cr_rp`/`st_lp` 0,651, bestie `maul`/`st_rp` 0,653 (mez 0,75).
- Soudci r4 (b008, 4 čerství soudci na postavu ve dvou dvojicích): mia 7,06 (dvojice 6,86 a 7,25), bestie 6,86 (6,71 a 7,03), žádný úder pod 6 (0/44). Cíl průměru 7 splněn u mia, u bestie chybí 0,14 (`docs/pipeline.md`, `docs/builds/b008/`).
- Pózy generují `Tools/pipeline/gen_poses_mia.py` a `gen_poses_bestie.py` (reprodukovatelné).
- Klipy, sítě, rig, zvuky a archy jsou ve sdíleném `run/assets` hlavního checkoutu; `assets verify` 296/296 řádků.

## Hotovo, když
- [ ] engine test: každý z 83 klipů na postavu existuje, má délku z dat a kosti
- [ ] nové stavy (`FS_WALL`, `FS_CRUMPLE`, `FS_GUARDBREAK`) hrají své klipy, `EV_GROUND` hraje `down_hit`
- [ ] `throw_hit` a `thrown` sedí na sebe (snímek z `ue sheet` při chycení)
- [ ] `CI_POWER` a `CI_KO` přepnou kameru (záznam `ue record`)

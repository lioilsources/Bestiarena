# M3-5-l40s-pathA: cesta A na L40S a síť bestie

- **Role:** Pohyb (žádost pro L40S session)
- **Zadal:** Pohyb, 2026-12-26
- **Položka:** `M3-5`, `M3-7`
- **Rozpočet:** 2 h práce, L40S asi 40 GPU minut, VRAM do 24 GB
- **Brief role:** `docs/roles/motion.md`

## Cíl
Z hereckých videí Wan 2.2 přečíst rotace kloubů (cesta A) pro tři údery Mii a dodat síť bestie v klidové
póze s kostrou, aby šla navázat na `Data/skeleton/bestie.json` stejně jako Mia.

## Vstupy
- `run/assets/pathA/mia/{st_lp,st_rp,st_rk}/mia_*_take{1,2}.mp4` (480×832, 81 snímků, 16 fps; prompt a seed v `*.json` vedle)
- `run/assets/pathA/mia/*/mia_*_start.png` (startovní snímek herce, Qwen-Image)
- `Data/skeleton/mia.json` (cílová kostra, jména UE5 Mannequina), `Data/moves/mia/*.json` (snímky)
- Bestie: `run/concepts/bestie/anime/` (koncept carapace), `run/assets/l40s/trellis/bestie_anime_carapace_s1.glb`

## Hotovo, když
- [ ] GVHMR (záloha WHAM) na 6 videích: rotace kloubů SMPL na snímek, jeden soubor na záběr (`.npz` nebo BVH)
- [ ] u každého záběru zapsané: doba, VRAM, chyba odhadu (pokud ji model dává)
- [ ] bestie: síť v klidové póze (paže a ocas od těla jako v `bestie_ref.fbx`), auto-rig UniRig, GLB
- [ ] řádky v `docs/lab/runs.jsonl` (`machine: L40S`, `ref` z fronty `qctl`)

## Odevzdat
- Soubory: `run/assets/l40s/pathA/` (pohyb) a `run/assets/l40s/rig/` (bestie), kopie na studený disk L40S
- PR: nic; Pohyb pak přečasuje (`Tools/pipeline`), změří (`bestia anim check`) a zapíše manifest

## Odevzdáno

## Výsledek

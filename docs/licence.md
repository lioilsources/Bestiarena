# Licence modelů, nástrojů a obsahu

Rozhodnutí 3: hra je nekomerční, bere se nejlepší kvalita, licence se evidují tady. Řádek patří sem dřív,
než výstup modelu vstoupí do hry. **OVĚŘ** = licence převzatá z popisu modelu, neprověřená ve zdroji.
Licence repa: `LICENSE` (kód MIT, assety a hotová hra CC BY-NC 4.0, viz konec stránky).

## Co je v balíčku hry (`Bestiarena-<verze>-mac-arm64.zip`)

| Část | Zdroj | Licence | Poznámka |
|---|---|---|---|
| Kód hry a jádra (`Source/`), data (`Data/`) | vlastní | MIT | |
| Unreal Engine 5.9, běhové knihovny a engine obsah v balíčku | Epic Games | Unreal Engine EULA | nekomerční hra: bez poplatků; zdrojáky enginu v repu nejsou |
| FreeType (v enginu) | freetype.org | FreeType License | `NOTICES.txt` v balíčku |
| Písmo HUD (Roboto z `Engine/Content/Slate/Fonts`) | Google, součást enginu | Apache-2.0 | |
| Sítě Mii a Bestie | TRELLIS image-large → UniRig → `conform_mesh.py` (Blender) | MIT + vlastní práce | TRELLIS používá nvdiffrast (NVIDIA Source Code License, jen nekomerčně): sedí na rozhodnutí 3 |
| Kostry, váhy, 83 klipů na postavu (cesta C) | `build_clips.py`, pózy jako text, Blender | vlastní (CC BY-NC 4.0 jako ostatní assety) | žádná data z SMPL/SMPL-X |
| Textury arén (3 arény × 3 vzhledy) | Qwen-Image fp8, ComfyUI na SPARKu (`gen_arena.py`) | Apache-2.0 (model), výstupy naše | |
| Hudba (titul, 3 arény, závěr) | ACE-Step 1.5 turbo (`gen_audio.py`) | MIT podle karty modelu; výstupy smí i komerčně | repo vah nemá vlastní soubor LICENSE (diskuse na HF), pro nekomerční hru bez dopadu |
| Hlasatel (23 hlášek) | Kokoro 82M, hlas `am_onyx` (`gen_audio.py`) | Apache-2.0 | |
| Zvuky zásahů, kroků, hlasů, UI (56) | MOSS-SoundEffect v2.0 (`gen_sfx.py`, `gen_audio.py`) | Apache-2.0 (karta modelu ověřena 27. 12.) | |
| Texty (konce, hlášky vítězů) | vlastní | CC BY-NC 4.0 | |

Seznam souborů s otisky: `Assets/MANIFEST.yaml` (mimo git leží jen soubory, ne licence).

## Nástroje a modely mimo balíček

| Model / nástroj | Kde | K čemu | Licence | Výstup do hry |
|---|---|---|---|---|
| Blender 5.3.1 | MacBook | kostry, náhradní sítě, klipy, archy (`Tools/pipeline`) | GPL-3.0 (nástroj); výstupy jsou naše | ano |
| ComfyUI 0.19.3 | SPARK, L40S | běh obrazových a video modelů | GPL-3.0 (nástroj) | ne (nástroj) |
| Qwen-Image (fp8 e4m3fn) | SPARK, L40S | koncepty, startovní snímky herce | Apache-2.0 | koncepty ne, jen předloha |
| Qwen-Image-Lightning 8 kroků | L40S | zrychlený Qwen (benchmark) | Apache-2.0 **OVĚŘ** | ne |
| Wan 2.2 I2V A14B (fp8 scaled) | SPARK, L40S | herecká videa cesty A | Apache-2.0 | ne (jen zdroj pohybu) |
| Wan2.2-I2V-A14B 4steps LoRA Seko (lightx2v) | SPARK | zrychlení Wan na 4 kroky | Apache-2.0 **OVĚŘ** | ne |
| TRELLIS image-large | L40S | obrázek → síť (hrubý model) | MIT (závislosti nvdiffrast a další jen nekomerčně) | ano, přes `conform_mesh.py` |
| UniRig (VAST-AI) articulation-xl | L40S | auto-rig sítě z TRELLIS | MIT | váhy ano, kostru nahrazuje naše |
| BiRefNet | L40S | výřez pozadí konceptu pro TRELLIS | MIT **OVĚŘ** | ne |
| GVHMR (SMPL-X), WHAM jako záloha | L40S | cesta A: video → pohyb (`retarget_smplx.py`) | kód volný, tělové modely SMPL/SMPL-X jen nekomerčně | **ne**: cesta A prohrála se soudci (`docs/lab/pathA_vs_C.md`) |
| ACE-Step 1.5, Kokoro, MOSS-SoundEffect (AiStack ai-audio) | SPARK | zvuk, viz tabulka výše | viz výše | ano |
| Unreal Engine 5.9 editor, UBT, UAT | MacBook | build, cook, balíček | Unreal Engine EULA | engine běh ano |
| Go 1.26, `gopkg.in/yaml.v3` | MacBook, CI | `Tools/bestia` | BSD-3-Clause; yaml.v3 MIT a Apache-2.0 | ne |
| Python 3, numpy, Pillow | MacBook | `Tools/pipeline`, trailer | PSF; BSD-3-Clause; MIT-CMU (HPND) | ne |
| ffmpeg 8.1 | MacBook | záznamy, trailer (`trailer.py`) | LGPL/GPL (podle buildu) | jen trailer |
| Claude Opus 5.5 (agenti, soudci) | Anthropic | kód, data, pózy, kontroly | výstupy patří nám (obchodní podmínky Anthropic) | ano (kód a data) |

## Data z SMPL a SMPL-X (kontrola M6, 27. 12.)

Cesta A převádí výstup GVHMR (parametry SMPL-X, licence jen nekomerční) na naši kostru. Kontrola:

- **Repo:** žádné `.npz`, `.pkl`, sítě ani rendery těla SMPL. V gitu je jen kód převodu (`Tools/pipeline/retarget_smplx.py`)
  a souhrnná čísla srovnání (`docs/lab/pathA_vs_C.json`: skóre, časy, IoU, žádné rotace kloubů).
- **Balíček:** klipy ve hře pocházejí z `run/assets/clips/` (cesta C). Klipy cesty A (`run/assets/clips_pathA/`)
  mají jiné otisky sha256 než produkční `mia_st_lp`, `mia_st_rp`, `mia_st_rk` a do `Content/` se neimportují.
  Manifesty balíčku nemají žádnou položku `pathA`, `smpl` ani `gvhmr`.
- Videa herce a rotace cesty A zůstávají jen v `run/` (mimo git, mimo balíček).

Výsledek: nic odvozeného z SMPL/SMPL-X se neveze ani v repu, ani v balíčku.

## Licence repa a hry

- **Kód** (`Source/`, `Tools/`, `Config/`, `Data/`, `.github/`): MIT.
- **Assety a hotová hra** (sítě, klipy, textury, hudba, hlasy, zvuky, texty, trailer, balíček): CC BY-NC 4.0, tedy
  nekomerčně podle rozhodnutí 3. Engine v balíčku má vlastní licenci Epicu (EULA), ta má přednost.
- Vzor dělení kód a média převzat z ostatních her `lioilsources` (BabylonWars, DoggioWars).

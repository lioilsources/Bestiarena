# Licence modelů a nástrojů

Rozhodnutí 3: hra je nekomerční, bere se nejlepší kvalita, licence se evidují tady. Řádek patří sem dřív,
než výstup modelu vstoupí do hry. **OVĚŘ** = licence převzatá z popisu modelu, neprověřená ve zdroji.

| Model / nástroj | Kde | K čemu | Licence | Výstup do hry |
|---|---|---|---|---|
| Blender 5.3.1 | MacBook | kostry, náhradní sítě, klipy, archy (`Tools/pipeline`) | GPL-3.0 (nástroj); výstupy jsou naše | ano |
| Qwen-Image (fp8 e4m3fn) | SPARK, L40S | koncepty, startovní snímky herce | Apache-2.0 | koncepty ne, jen předloha |
| Qwen-Image-Lightning 8 kroků | L40S | zrychlený Qwen (benchmark) | Apache-2.0 **OVĚŘ** | ne |
| Wan 2.2 I2V A14B (fp8 scaled) | SPARK, L40S | herecká videa cesty A | Apache-2.0 | ne (jen zdroj pohybu) |
| Wan2.2-I2V-A14B 4steps LoRA Seko (lightx2v) | SPARK | zrychlení Wan na 4 kroky | Apache-2.0 **OVĚŘ** | ne |
| TRELLIS image-large | L40S | obrázek → síť (hrubý model) | MIT | zatím jen hrubý model |
| UniRig (VAST-AI) articulation-xl | L40S | auto-rig sítě z TRELLIS | MIT | ne (kostru nahrazuje naše) |
| BiRefNet | L40S | výřez pozadí konceptu pro TRELLIS | MIT **OVĚŘ** | ne |
| MOSS-SoundEffect v2.0 (AiStack ai-audio) | SPARK, doplněk `audio-sfx` | zvuky zásahu, kroky, hlasy (`Tools/pipeline/gen_sfx.py`) | Apache-2.0 (podle služby) **OVĚŘ** | ano |
| GVHMR, WHAM (plán) | L40S | video → pohyb | kód volný, tělové modely SMPL/SMPL-X jen nekomerčně | až po zápisu sem |

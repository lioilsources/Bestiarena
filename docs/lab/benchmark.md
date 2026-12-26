# Benchmark SPARK proti L40S (rozhodnutí 10)

Stejné grafy ComfyUI, stejná rozlišení. Medián teplých běhů (model už v paměti), studený = první běh
s načtením modelu. Surová data: SPARK `run/concepts/bench_spark.jsonl` (25. 12., lease `spark:1225-570`)
a běhy linky v `run/assets/pathA/mia/runs.jsonl`; L40S `/cold/bestiarena/results.jsonl` u L40S session
(kopie `run/assets/l40s/results.jsonl`, 26. 12., fronta `qctl`).

| Úloha | Model | Rozlišení, kroky | SPARK medián s (studený) | L40S medián s (studený) | L40S rychlejší | VRAM MiB SPARK / L40S |
|---|---|---|---|---|---|---|
| Qwen-Image | fp8 e4m3fn, cfg 2,5 | 1024², 20 | 68,8 (92,8) | 20,4 (49,0) | 3,4× | 20 490 / 28 079 |
| Qwen-Image | fp8 e4m3fn, cfg 2,5 | 1328², 20 | 133,1 (135,1) | 34,6 (34,6) | 3,8× | 19 753 / 28 335 |
| Qwen-Image | fp8 e4m3fn, cfg 2,5 | 1664×928, 20 | 113,2 (123,0) | 31,9 (32,4) | 3,5× | 24 750 / 29 551 |
| Qwen-Image | + Lightning 8 kroků, cfg 1 | 1024², 8 | – | 4,6 (36,5) | – | – / 28 683 |
| Wan 2.2 I2V A14B | fp8 + 4krokové LoRA (SPARK Seko, L40S lightx2v) | 832×480, 81 sn. | 128,4 (131,6) | 46,9 (79,9) | 2,7× | 24 812 / 40 343 |
| Wan 2.2 I2V A14B | totéž | 1280×720, 81 sn. | – | 161,4 (170,2) | – | – / 45 431 |
| TRELLIS image-large | docker, simplify 0,95, textura 1024 | 1 RGBA obrázek | – (aarch64, nejde) | 29,4 (31,9 + 42 načtení) | – | – / 17 173 |
| UniRig skeleton + skin | articulation-xl | síť z TRELLIS | – (CUDA rozšíření) | 36,9 + 53,9 | – | – / 4 293, 5 835 |

Běhy linky 26. 12. na SPARKu (lease `spark:1226-590`, souběžně s cizí úlohou promoclown v ComfyUI):

| Úloha | Rozlišení, kroky | Počet | Medián s | Špička VRAM MiB |
|---|---|---|---|---|
| Qwen-Image start herce | 928×1664, 20 | 3 | 126,7 | 10 832 |
| Wan 2.2 I2V herec | 480×832, 4, 81 sn. | 6 | 134,5 (124 až 142) | 32 336 |

Závěr: L40S je na stejné úloze 2,7× (Wan) až 3,8× (Qwen) rychlejší a TRELLIS i UniRig jdou jen na něm.
SPARK zato nemá frontu (čekání 5,6 min proti 110 až 118 min na L40S za cizím oknem) a výsledky jsou hned
na Macu. Celá dávka 3 starty + 6 videí trvala 46 min (2 782 s) včetně čekání na cizí frontu ComfyUI. Pro dávky do 20 minut je výhodnější SPARK, pro velké dávky Wan a vše 3D L40S.

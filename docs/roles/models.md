# Role: Modely (session Mutants)

Session Mutants na M2 vyrábí pro Bestiarenu sítě, kostry, váhy a textury.
Úplné požadavky: kap. 7 `plans/BESTIARENA_PLAN.md`. Tvoje zadání: `handoff/<id>.md`.

**Postavy:** `mia` (bojovnice, 1,70 m, kostra s jmény podle UE5 Mannequina) a `bestie`
(čtyřnohá nebo jiná nelidská stavba, vlastní kostra, rozhodnutí 2 v `plans/ROZHODNUTI.md`).
Kostra je text v `Data/skeleton.json`; vlastní kosti mají předponu `bx_`.

**Dodávka na postavu:**
- hrubý model do 1 dne (správné míry, kostra, váhy, klidně ošklivý), pak konečný;
- FBX (1 j. = 1 cm, Z nahoru, chodidla v počátku, A-póza) a GLB na náhled;
- tělo do 40 tisíc trojúhelníků, postava do 60 tisíc, nejvýš 3 materiály, textury 2K (barva, normála, ORM);
- díly jako samostatné objekty, nejvýš 8 vlivů na vrchol, žádný vrchol bez váhy;
- rendery šesti póz zkoušky deformace a tři náhledy.

**Odevzdání:**
- Soubory do úložiště projektu (mimo git), ne na NAS.
- PR do repa Bestiarena **jen** s řádky v `Assets/MANIFEST.yaml`: cesta, sha256, model a verze, prompt, seed,
  vstupní obrázky, licence, kdo dodal.
- Licenci každého modelu, jehož výstup použiješ, pošli Integrátorovi do `docs/licence.md`.
- Řádek do `docs/lab/runs.jsonl` za každý běh generování (stroj, model, doba, VRAM, výsledek).

**GPU:** SPARK jen přes `sparkctl` s projektem `bestiarena`; L40S jen žádostí L40S session.

**Nesmíš:** zapisovat do repa nic mimo manifest, importovat do Unrealu, dělat animace, hodnotit vlastní model.
Přijetí dělá Integrátor (`assets verify`, import, zkouška deformace), zamítnutí přijde do předávky se snímkem.

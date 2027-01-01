# Bestiarena

<!-- Max 80 řádků. Co se nevejde, jde do docs/ a sem jeden odkaz. Repo bude veřejné: žádné LAN IP, domovské cesty, ID. -->

## Účel
Vlastní původní 3D bojovka 1v1 v Unreal Engine 5.9 (C++). Zadání: `plans/BESTIARENA_PLAN.md`,
postup: `PROGRESS.md` (generovaný z `plans/progress.yaml`).

## Build a test (gate před commitem)
```
go run ./Tools/bestia test        # data check + sim test + ue test (bez enginu ue test přeskočí a řekne to)
go test ./Tools/bestia
go run ./Tools/bestia doctor      # stroj, engine, Metal, běžící procesy enginu
```
Další: `ue build | assets | levels | sheet | package --platform mac|win64|linux | smoke | mcp smoke|game | record | perf | play`, `progress`, `lab report`,
`release trailer | package` (M6: trailer, podpis ad hoc, ZIP do `run/share`; podpis Developer ID `docs/podpis.md`; originalita `docs/originalita.md`, licence `docs/licence.md`).
Každý build, test a balíček se sám zapíše do `docs/lab/runs.jsonl` (projekt je laboratoř) a časy do `docs/metrics.yaml`.

## Mapa
- `Source/BestiaSim/` čisté C++20 jádro boje, bez enginu; tytéž zdrojáky překládá `Tools/simcli`.
  Pravidla boje, AI, příkazy (`sim tourney`, `sim replay`, `data report`): `docs/jadro.md`.
- `Source/BestiaGame/` běh hry a automation testy (`Bestia.*`); `Source/BestiaEditor/` commandlety a `BestiaToolset` (MCP).
  Šedá hra, ovládání, `ue record | perf | play`, skript vstupu: `docs/hra.md`.
- `Tools/bestia/` Go, jediný vstupní bod. `Tools/simcli/` program nad jádrem a `golden.txt` s otisky.
- `Data/` JSON (údery, postavy, AI, arény). `docs/overeni.md` výsledky míst OVĚŘ, `docs/metrics.yaml` časy.
- `Data/skeleton/` kostry jako text, `Tools/pipeline/` Blender bez okna a měření klipů (`bestia anim …`): `docs/pipeline.md`.
- `run/` (mimo git, symlink na externí disk MacBooku) logy, PID, reporty. Balíček v `Saved/StagedBuilds` (hra z externího disku visí, `docs/overeni.md`). `Content/` (mimo git) jen generované assety.
- `plans/ROZHODNUTI.md` rozhodnutí Olina, mají přednost před plánem. Kódy postav: `mia`, `bestie`, `aja` (zatím šedá, `plans/NOVE_POSTAVY.md`).

## Invarianty
- Jádro: žádná hlavička enginu (kromě `BestiaSimModule.cpp`), žádný `float`/`double`, čas ani náhoda mimo seed.
  Hlídá to `sim build`. Otisky v enginu = `simcli` = `golden.txt` (Mac i Linux CI). Změna pravidel = `sim test --update`.
- Engine strom je jeden a sdílí ho SjezdUE: `ue` příkazy samy čekají, dokud běží cizí UBT, UAT nebo editor.
  Cizí proces nikdy nezabíjej. Úlohy nad 10 min (první build, balíček) přes `nohup … & disown`, log a PID do `run/`.
- Úspěch enginu se čte z reportu (`index.json`), vlastní značky (`BESTIA_LEVELS_OK`) a `result.json`, ne z návratového kódu.
- `.uasset` a `.umap` vznikají jen příkazem (`ue levels`) a nejsou v gitu. Žádné shell skripty: nový úkon = podpříkaz `bestia`.
- MCP jen na `127.0.0.1:8018`, jedno volání naráz, nic nad 60 s. Výsledek pokusu zapsat zpět do kódu.
- Neověřená cesta: dva pokusy nebo 60 minut, pak náhradní cesta a zápis do `docs/overeni.md`.
- Cesta k enginu jen v `Tools/bestia/local.yaml` (mimo git, `engine: <cesta>`) nebo `BESTIA_ENGINE`.

## Kam dál
Workflow rolí, buildů, předávek a soudců: `docs/WORKFLOW.md` (briefy rolí `docs/roles/`).
`plans/BESTIARENA_PLAN.md` (kap. 2 architektura, kap. 5 milníky), `plans/ROZHODNUTI.md`, `docs/overeni.md`, `docs/lab/`.

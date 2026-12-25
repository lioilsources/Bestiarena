# Workflow Bestiareny

Trvalé pokyny pro vedoucí session (Integrátor) a její subagenty. Vlastní soubor projektu
(rozhodnutí Olina č. 9 v `plans/ROZHODNUTI.md`), nahrazuje místa **[WF]** v kap. 4 plánu.
Pořadí přednosti: `plans/ROZHODNUTI.md` > tento soubor > `plans/BESTIARENA_PLAN.md`.

Krátké zadání každé role, vložitelné jako prompt subagenta: `docs/roles/`.

## 1. Zásady

- **Pokračuj bez ptaní.** Olina potřebuješ jen na přihlášení (včetně 2FA), peníze a mazání
  (repo, větev cizí práce, data v úložišti). Všechno ostatní rozhodni, zapiš a jdi dál.
  Otázky sbírej do jednoho seznamu na konec dne (formát podle konvencí: číslovaně, volba a) první).
- **Body STOP z kap. 5** (pocit z hraní, vzhled, cesta pohybu, hraní na padu) jsou hodnocení, ne svolení.
  Build pošli, výhrady zapiš do `feedback/` a mezitím pokračuj na tom, co na verdiktu nezávisí.
- **Laboratoř.** Každý běh se zapíše do `docs/lab/runs.jsonl` (kap. 6). Co není zapsané, neproběhlo.
- **Nikdo nehodnotí vlastní práci.** Hodnotí čerstvý soudce bez kontextu autora (kap. 4).
- **Tvrdá brána jsou čísla** (testy, měření, matice botů). Soudci z obrázků jsou druhé oko. Poslední slovo má Olin.
- Neověřená cesta: dva pokusy nebo 60 minut, pak náhradní cesta a zápis do `docs/overeni.md`.

## 2. Role a vlastnictví

| Role | Kde | Vlastní (jediný zapisovatel) | Nesmí |
|---|---|---|---|
| **Integrátor** (session Bestiarena) | MacBook | `main`, `Source/BestiaGame`, `Source/BestiaEditor`, `Content/`, `Tools/bestia`, buildy, přijímání předávek, `feedback/`, `docs/builds/` | hodnotit vlastní práci, přepsat verdikt soudce |
| **Jádro** (subagent ve worktree) | MacBook | `Source/BestiaSim`, `Data/` mimo bloky `generated`, `Tools/simcli`, boti, scénáře a `golden.txt` | spustit engine (`ue …`), sahat do `Content/` |
| **Modely** (session Mutants) | M2 | sítě, kostry, váhy, textury podle kap. 7 plánu | zapisovat do repa jinak než PR do `Assets/MANIFEST.yaml` |
| **Pohyb** (vlastní session nebo subagent) | MacBook, M2; GPU přes broker a L40S session | `Tools/pipeline/`, klipy, pózy, siluety, zvuk, bloky `generated` jen přes `ue bake` u Integrátora | spustit engine, měnit data úderů mimo `generated` |
| **Soudci** (čerství subagenti) | MacBook | zprávy v `docs/builds/<build>/` podle `docs/rubric/` | opravovat, co posuzují; číst kód nebo historii, pokud to rubrika nedovoluje |

Soudci mají tři podoby (zadání v `docs/roles/`):
- **Čerstvý hráč** (`judge-playtest.md`): zná jen ovládání, hraje build, píše pevný seznam chyb.
- **Soudce animace** (`judge-animation.md`): dostane arch snímků jednoho klipu a siluetu zadání. Nic víc.
- **Revizor kódu**: skill `code-review` nad PR Jádra nebo Pohybu, nikdy nad vlastním PR své session.

Každý soudce posuzuje jednu věc (jeden klip, jeden build, jeden PR) a hned končí. Nový úsudek = nový subagent.

## 3. Rytmus buildu

Build má id `b<NNN>` (b001, b002, …), stejné v gitu (tag `build/b<NNN>`), v `docs/builds/` a v `run/builds/`.
Cíl: build pro Olina nejdéle po dvou dnech práce, jinak dřív, když je co ukázat.

1. **Build.** Integrátor sloučí přijaté předávky, `go run ./Tools/bestia test`, `ue build`, `ue test`,
   `ue levels`, balíček pro Mac (nad 10 min přes `nohup … & disown`, log a PID v `run/`).
2. **Matice botů.** `bestia sim tourney` (kap. 2.6 plánu). Mez neprošla = build se Olinovi neposílá,
   vznikne položka pro Jádro. Souhrn matice jde do `docs/builds/b<NNN>.md`.
3. **Obraz.** Arch siluet, pevné pohledy proti referenci, čas snímku p95. Překryv siluet nad prahem = položka pro Pohyb.
4. **Čerstvý hráč.** Nový subagent bez znalosti kódu zahraje balíček (`InputToolset` nebo skript vstupů)
   a vrátí JSON podle `docs/rubric/playtest.md`. Vstupy každé chyby se uloží, aby šla oprava ověřit stejně.
5. **Soudci animace** na klipy nové nebo změněné od minulého buildu (kap. 5).
6. **Olin.** Integrátor mu pošle jednu zprávu: co je nového, odkaz na balíček a video, tři čísla
   (matice, chyby hráče, průměr soudců), na co se dívat. Výhrady zapíše doslova do `feedback/` (viz `feedback/README.md`).
7. **Další build.** Z výhrad, chyb hráče a zamítnutých klipů vzniknou položky `plans/progress.yaml`
   a předávky. Opravy z bodu 4 se ověří stejnými vstupy a výsledek (opraveno / lepší / beze změny) jde do `docs/builds/`.

`docs/builds/b<NNN>.md` obsahuje: commit, seznam změn, souhrn matice, počty chyb a skóre, odkazy na
snímky před a po (v `run/builds/b<NNN>/`, mimo git) a výhrady Olina. Malé JSON zprávy soudců leží v `docs/builds/b<NNN>/`.

## 4. Předávky

Zadání = položka v `plans/progress.yaml` + soubor `handoff/<id>.md` podle `handoff/TEMPLATE.md`.
Id je id položky a krátký název: `M3-4-mia-st-lp`. Jedna předávka = jeden výsledek a jeden PR.

**Zadává** Integrátor (nebo Jádro pro vlastní subagenty). Předávka obsahuje cíl, vstupy, pevné
„hotovo, když“ (měřitelné), kam odevzdat a rozpočet (čas, GPU minuty).

**Odevzdání:**
- Zdrojové binární soubory (GLB, FBX, PNG, WAV, MP4) do úložiště projektu mimo git (`run/assets/`, externí disk).
- PR s řádky v `Assets/MANIFEST.yaml` (cesta, sha256, model a verze, prompt, seed, licence, kdo).
- Do předávky sekce **Odevzdáno**: co, kde, naměřená čísla, co nevyšlo. Řádky do `docs/lab/runs.jsonl`.

**Přijetí (Integrátor):**
1. `bestia assets verify` (soubor bez řádku nebo s jiným otiskem = zamítnutí bez dalšího čtení).
2. Import, retarget, bake, testy. U klipů měření (kap. 5): tvrdá brána.
3. Soudce podle rubriky. Skóre pod prahem rubriky = zamítnutí, i když měření prošlo.
4. Přijato: merge PR, stav položky `hotovo` s důkazem (příkaz nebo soubor), předávka do sekce **Výsledek**.

**Zamítnutí** jde zpět do téže předávky, sekce **Výsledek**: verdikt, číslo z měření nebo JSON soudce,
snímek (cesta v `run/`), co přesně změnit. Třetí zamítnutí téže věci = změna cesty (např. pohyb z cesty A na C),
zápis do `docs/overeni.md`. Autor se se soudcem nepře: když nesouhlasí, napíše proč a Integrátor pustí
druhého čerstvého soudce. Při neshodě dvou soudců rozhoduje měření, při neměřitelné věci Olin v příštím buildu.

## 5. Soudci

**Vstupy jsou jen to, co dovoluje rubrika.** Soudce animace: arch 6 až 8 snímků klipu (`bestia judge sheet`),
černá silueta zadání a jméno úderu. Ne kód, ne předávka, ne historie oprav, ne názor autora.
Čerstvý hráč: balíček, tabulka ovládání, doba hraní. Ne kód, ne plán, ne předchozí seznam chyb.

**Pořadí kontroly klipu:**
1. Měření (Python v lince, znovu po retargetu): meze kloubů (loket, koleno, zápěstí, rameno; u bestie
   meze z její vlastní kostry), skluz chodidel, skoky rychlosti končetin, délka = součet snímků z dat,
   úhel kloubů v okamžiku zásahu proti póze zadání. Cokoli mimo mez = zamítnutí, soudce se nepouští.
2. Model `vl` na SPARKu oskóruje arch podle `docs/rubric/animation.md`.
3. Soudce Claude (čerstvý subagent) projde klipy pod 6 z 10 a sporné případy.

**Kalibrace.** Než se skóre soudce použije jako brána, projde sadu 18 klipů se známou pravdou
(schválně dobré i zkažené, `docs/rubric/calibration/`). Potřeba aspoň 14 z 18. Výsledek do `docs/lab/runs.jsonl`.
**Znění dotazu se verzuje** (`prompt_version` v každém JSON). Malá změna formulace mění skóre o body:
nová verze dotazu = nová kalibrace a staré skóre se s novým nesrovnává.

**Výstup** je vždy JSON podle schématu v rubrice, nic jiného. Integrátor ho uloží beze změny.
**Poslední slovo:** měření > soudci > autor. Olin přebije všechno a jeho slovo jde do `feedback/`.

## 6. Laboratoř: `docs/lab/runs.jsonl`

Olin: „je to lab, trackuj co můžeš“. Jeden řádek JSON na běh. Příkazy `bestia` (build, test, balíček)
se zapisují samy. Ostatní běhy (GPU, generování, soudci, agenti, dávky v Blenderu) zapisuje ten, kdo je pustil:
`go run ./Tools/bestia lab log "<co>" <sekundy> [fail]`, a chybí-li pole, doplní řádek ručně se stejnými klíči.

| Klíč | Co | Příklad |
|---|---|---|
| `what` | druh běhu, stabilní název | `gpu wan-i2v`, `judge animation`, `agent playtest` |
| `at` | začátek, RFC 3339 | `2026-12-26T09:12:00+01:00` |
| `machine` | stroj | `SPARK`, `L40S`, `M2`, `MacBook` |
| `duration_s` | doba | `1520` |
| `ok` | výsledek | `true` |
| `model` | model a verze | `wan2.2-i2v-14b`, `claude-opus-5-5` |
| `peak_rss_mb`, `vram_mb` | špička paměti | `21000` |
| `cost` | tokeny, GPU minuty nebo energie | `{"tokens_in": 120000, "tokens_out": 4000}` |
| `ref` | předávka, build nebo job brokeru | `M3-4-mia-st-lp`, `b004`, `spark:1234` |
| `commit`, `error` | | |

Souhrn: `go run ./Tools/bestia lab report` → `docs/lab/summary.md`. Benchmarky SPARK proti L40S
(rozhodnutí 10) jsou běhy se stejným `what` a jiným `machine`.

## 7. Sdílené prostředky

**`Content/` má jediného zapisovatele: Integrátora.** Importy, retarget, bake, mapy a materiály pouští jen on.
`.uasset` a `.umap` se neupravují ručně ani neslučují: smažou se a vyrobí znovu příkazem.
Co nejde vyrobit kódem, má recept v repu a řádek v manifestu.

**Engine: jedna úloha naráz.** Strom enginu sdílí SjezdUE. `bestia ue …` samo čeká na cizí UBT, UAT
a editor. Cizí proces nikdy nezabíjej, nečekej na něj ručně ve smyčce, neobcházej čekání.
Jen Integrátor spouští `ue` příkazy; worktree ostatních rolí engine nikdy nespouští.
MCP jen na `127.0.0.1:8018`, jedno volání naráz, nic nad 60 s.

**GPU: SPARK jen přes broker**, projekt `bestiarena`:
```
id=$(sparkctl lease bestiarena <služby> <minuty> [priorita] "<název>")   # nebo:
sparkctl exec bestiarena <služby> <min> [priorita] "<název>" -- <příkaz>
sparkctl hb $id            # aspoň každých 5 min
sparkctl done $id '{"videos":{"ok":N,"failed":M}}'   # nebo sparkctl fail $id "<co>"
```
Nespouštěj ani nezastavuj kontejnery a modely, prioritu nezvedej nad strop projektu, `approve` a `window`
jen na Olinova doslovná slova. Dávky idempotentní a navazovatelné, výstup hned do úložiště projektu.
Úloha ve stavu `waiting` po deadlinu = řekni to Olinovi.

**L40S jen přes L40S session.** Ta spravuje frontu `qctl`; my `qctl` nevoláme. Žádost = předávka
(`handoff/<id>.md`: model, vstupy, odhad minut a VRAM, kam výstupy) a krátká zpráva L40S session s odkazem.
Nepředbíhat. Okna dělit po nejvýš 3 hodinách s pravdivým odhadem. Výsledek se zapíše do `docs/lab/runs.jsonl`
s `machine: L40S` a `ref` z její fronty.

## 8. Šetření tokenů

- Kontext role = její brief z `docs/roles/` + předávka. Ne celý plán, ne historie chatu.
- Subagent dostane cesty k souborům, ne jejich obsah. Výsledek vrací krátce: co, kde, čísla.
- Soudci dostanou jen obrázky a rubriku. Čerstvý hráč jen balíček a tabulku ovládání.
- Ve vlně subagentů se testy píšou, ale pouštějí jednou po vlně (Integrátor).
- Dlouhé výstupy (logy, matice, reporty enginu) do `run/`; do kontextu jen souhrn a cesta.
- Opakované čtení dominuje spotřebě: stabilní soubory (`CLAUDE.md`, brief, rubrika) na začátek promptu kvůli cache.
- Spotřebu tokenů agentů zapisuj do `cost` v `docs/lab/runs.jsonl`.

## 9. Co potřebuje Olina

| Olin | Bez ptaní |
|---|---|
| přihlášení, 2FA, podpis balíčku jeho účtem | merge vlastního PR se zelenou bránou a CI |
| peníze (placené služby, stroje) | výběr modelu, cesty, parametrů; změna workflow v tomto souboru |
| mazání repa, cizí práce, dat v úložišti | dávky na SPARKu a žádosti L40S session v mezích stropu |
| hodnocení v bodech STOP (nečeká se na ně) | přijetí a zamítnutí předávek, oprava rubrik |

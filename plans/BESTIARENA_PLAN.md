# BESTIARENA_PLAN.md

**Bestiarena**: vlastní původní 3D bojovka jeden na jednoho v Unreal Engine 5.9, v duchu Tekkenu.
Verze 1, 2026-12-25. Zadání: Olin. Repo: `lioilsources/Bestiarena` (zatím neexistuje).

Vstupy: rozhodnutí Olina z 25. 12. 2026; poznámky z průzkumu předlohy (`GRINMOON_NOTES.md`, kap. 2F, 2G, 4, 5, 6); test UE 5.9 v repu `SjezdUE` na MacBooku Pro M1 Pro; sdílené konvence a soukromá infra dokumentace.

Značky:
- **MVP** = první hratelná verze se dvěma postavami (M4). **Později** = plná šíře (M5).
- **OVĚŘ** = nevyzkoušeno. Ověř, než na tom stavíš, a výsledek zapiš do `docs/overeni.md`.
- **[WF]** = místo, které může změnit workflow soubor autora předlohy, až ho Olin dodá.
- **STOP** = čeká se na Olina.

Časová pojistka (ze SjezdUE): neověřená cesta má dva pokusy nebo 60 minut, pak náhradní cesta a zápis.

## 0. Cíl a necíle

**Cíl v1.** Hratelná 3D bojovka 1v1 se dvěma postavami a jednou až dvěma arénami, rozsahem mechanik srovnatelná s předlohou: údery podle končetin, kryt, hody, krok do hloubky, vyhození a údery do vzduchu, kola, soupeř řízený počítačem ve třech obtížnostech, dva hráči na jednom stroji, obrazovky od titulu po vítěze. Grafika, modely, animace i zvuk vznikají na vlastních strojích (SPARK, L40S, Macy).

**První milník je malý.** M0 je jen repo a kostra projektu, která se na MacBooku přeloží, otestuje a zabalí bez okna. První hratelná věc (M2) je šedá: figury z primitiv, žádná grafika.

**Co musí zůstat původní.** Z předlohy se bere jen žánrový seznam funkcí a výrobní metoda. Nepřebírá se název, postavy, arény, motivy, názvy úderů, příběh, hudba ani vzhled. Z jejího buildu se nic neotvírá ani nevytahuje. Před vydáním projde seznam jmen a motivů kontrolou proti předloze (M6).

**Necíle v1:**
- online hra a rollback (jádro je na ně připravené determinismem, víc ne);
- příběh, třetí postava, telefon, konzole;
- Windows build (otázka 6);
- 4K při 120 fps: cíl je 1920×1200 při 60 fps na M1 Pro, 4K jen jako offline render záznamu;
- obsah od Epicu nebo z Fabu v repu, placené cloudové generátory, ruční práce v editoru.

Bojovnice je dospělá postava a výstupy jsou bez NSFW (veřejné repo, obchody).

## 1. Rozsah v1

Podklad je kap. 2F poznámek z průzkumu. Všechno je přejmenované a navržené znovu.

### 1.1 Postavy a arény (pracovní kódy, jména viz otázka 8)

| Kód | Co | Míra | Návrh stylu |
|---|---|---|---|
| `senshi` | bojovnice v manga/anime stylu | 1,70 m | rychlá, dlouhé kopy, krátké řetězy, slabší jednotlivé údery |
| `xeno` | bio-mimozemská bestie, dvounohá (otázka 2) | 2,10 m | pomalejší, dlouhý dosah paží, těžké údery, ocas jako doplněk |
| `dome` | aréna 1: kruhová karanténní hala | poloměr 8 m | MVP bez stěn (neviditelná hrana) |
| `roof` | aréna 2 | | Později, se stěnami a odrazem |

### 1.2 Ovládání (vlastní návrh podle žánrového standardu)

- Pohyb: vpřed a vzad; klepnutí nahoru nebo dolů = krok do hloubky; držet nahoru = skok; držet dolů = skrčení; dvakrát vpřed = dash, dvakrát vzad = odskok.
- Čtyři tlačítka podle končetin: LR, PR, LN, PN (levá a pravá ruka, levá a pravá noha). Klávesnice `U I J K`, na padu čtyři čelní tlačítka.
- Kryt: držet vzad ve stoje, vzad a dolů ve skrčení (otázka 5).
- Hod: LR+LN zblízka, vyproštění stejnou dvojicí v okně. Velký úder: podržet PR nebo PN (Později).
- Hráč 1 má klávesnici nebo pad, hráč 2 pad. Druhý hráč se přidá stiskem tlačítka na volném zařízení.

### 1.3 Funkce

| Oblast | MVP (M1–M4) | Později (M5) |
|---|---|---|
| Zásah | kapsle útoku a těla (hitbox a hurtbox) z dat; tři výšky (vysoko, střed, nízko); hit stop; odtlačení; protiúder s vyšším účinkem | reakce podle místa zásahu; ohnutí zasaženého v témže snímku; hlášky na obrazovce (protiúder, vyhození, stěna, čistý zásah) |
| Vyhození a vzduch | vyhazovací údery, údery do letícího, gravitace a škálování poškození v řetězu, pád, vstávání na místě a kotoulem | odraz od stěny, zásah ležícího, složení po těžkém zásahu |
| Kryt | ve stoje a ve skrčení, nevýhoda ve snímcích po vykrytí, vlastní postoj krytu na postavu | výdrž krytu se stavy od celé po proraženou |
| Hody | systém v jádru (dosah, okno vyproštění) s náhradní animací | párové animace hodu pro každou postavu |
| Pohyb | chůze, dash, odskok, skrčení, skok, krok do hloubky; údery sledující vlevo nebo vpravo; těla se neprolínají | asistence dosahu: úder z dálky doplní chybějící kroky, strop v datech |
| Kola | dvě vítězná kola, časovač 60 s, KO, remíza | poslední úder zpomaleně s vlastní kamerou; velký úder s filmovým záběrem |
| Soupeř | tři obtížnosti jako sady parametrů; hraje stejným vstupem jako hráč, se zpožděním reakce | paměť na opakování (od druhého opakování kryje nebo trestá), pět stupňů, ladění turnajem |
| Režimy | proti počítači, dva hráči, trénink s kresbou kapslí a čísly snímků, ukázka počítač proti počítači | žebřík tří soubojů se závěrem pro každou postavu; filmařský režim (nejlepší z N odsimulovaných kol, skrytý HUD, zpomalení) |
| HUD a obrazovky | zdraví, kola, časovač; titul → výběr postavy → boj → výsledek; pauza | výběr arény, obrazovka „proti“, nástupy, stránky vítěze, seznam úderů, nastavení, klávesy obou hráčů v pauze |
| Kamera | boční kamera držící oba, vzdálenost podle rozestupu, měkké dotočení po kroku do hloubky, klid u hrany | kamery hodu, velkého úderu, KO a vítěze |
| Zvuk a efekty | 8 zvuků zásahu, kroky, kryt; jiskra a prach z kódu; jedna hudební smyčka | hlasy, hlasatel, hudba na arénu, tón stoupající v řetězu, dozvuk arény, stopy za končetinami |
| Vstup | klávesnice a pad, dva hráči, ověřeno člověkem | přemapování kláves |

### 1.4 Údery a animace na postavu

Údery v1: **22** (stoj 4, skrčení 4, skok 4, po kroku stranou 1, z dashe 2, při vstávání 3, pokračování řetězu 2, hod 1, velký úder 1). MVP: **8** (stoj 4, skrčení 2 včetně vyhazovacího, skok 1, vstávání 1).

| Skupina klipů | v1 | MVP | Sdílí obě postavy? |
|---|---|---|---|
| Postoj a pohyb (stoj, chůze ±, dash, odskok, krok stranou ×2, skrčení, skok ×3, otočka, varianty stoje) | 14 | 8 | ne, nese styl postavy |
| Útoky (22, oběť hodu a velkého úderu, 5 zakončení minutého úderu) | 29 | 8 | ne |
| Obrana (kryt ×2, zásah do krytu ×2, proražený kryt, vyproštění) | 6 | 3 | zčásti |
| Reakce na zásah (tři výšky × lehký a těžký, vzduch, vyhození, pády, složení, stěna, podmet, zásah na zemi, KO ×2) | 19 | 6 | ano, společný základ přes retarget |
| Vstávání | 5 | 2 | ano |
| Prezentace (nástup ×2, výhra ×2, prohra, výběr ×2, posměch, čekání) | 10 | 2 | ne |
| **Celkem** | **83** | **29** | |

Tvary obličeje (mrknutí, řev, bolest, úsměv; 4 až 8 tvarů) jsou Později. Předloha měla 90 až 103 pohybů na postavu; 83 je srovnatelná šíře při sdílení reakcí.

Pravidla úderů:
- Každý úder má napřed zadání jako černou siluetu v okamžiku zásahu a hotový úder se s ní porovnává.
- Žádné dva údery jedné postavy nesmí mít podobnou siluetu.
- Délka klipu se rovná součtu snímků z dat.

## 2. Architektura v UE 5.9

### 2.1 Rozhodnutí

| # | Rozhodnutí |
|---|---|
| B1 | UE 5.9 z Launcheru, projekt v C++. Blueprinty nejsou zdroj logiky. |
| B2 | Boj počítá jádro `BestiaSim`: čisté C++20 bez hlaviček enginu, pevný krok 60 Hz, celá čísla (milimetry, snímky), žádný čas, náhoda jen ze seedu. Unreal je obraz, zvuk a vstup. Chaos, CharacterMovement ani GAS do pravidel boje nevstupují. |
| B3 | Tytéž zdrojáky se překládají dvakrát: jako modul enginu a jako samostatný program `simcli`. Shodu hlídá test otisků stavu. |
| B4 | Data jsou text v `Data/**/*.json` (údery, postavy, AI, arény, texty). Žádné DataTable assety. JSON načítá jádro přímo a za běhu ho jde načíst znovu. |
| B5 | Kód a data jsou zdroj pravdy. Každý `.uasset` vzniká příkazem (import, retarget, bake, mapy) a dá se smazat a vyrobit znovu. `.uasset` a `.umap` nejsou v gitu (otázka 1). |
| B6 | Hra jde přeložit a hrát bez výtvarných assetů (šedý režim). CI i cizí klon tak fungují bez úložiště. |
| B7 | Jediný vstupní bod je nástroj v Go `Tools/bestia`. Žádné shell skripty. Python jen v lince assetů a jako náhradní cesta v editoru. |
| B8 | Rozhraní ve Slate v C++. Vstup čtením zařízení v C++ (`IInputProcessor`, pad na Macu **OVĚŘ**). Mapy a materiály z kódu commandletem. Animaci přehrává vlastní `UAnimInstance` v C++: póza = klip a snímek podle jádra, prolnutí podle dat **OVĚŘ**. Náhradní cesta: jeden malý Animation Blueprint vyrobený přes nástroje MCP, s receptem v repu. |
| B9 | Kapsle útoku a posun kořene se z animace vypečou do JSON (`bestia ue bake`): commandlet vzorkuje kosti po snímcích. Jádro počítá s tím, co je vidět, a engine k tomu nepotřebuje. |
| B10 | MCP jsou oči a ruce (snímky, zkoušení, vstup do běžící hry), ne místo, kde assety trvale vznikají. Server jen na `127.0.0.1`, vlastní port 8018 (SjezdUE má 8017). |
| B11 | M1 Pro: bez Nanite, Virtual Shadow Maps, hardwarového ray tracingu a MegaLights. Rozpočet: postava do 60 tisíc trojúhelníků, aréna do 400 tisíc. |
| B12 | Jen vlastní výstupy a CC0. Nic od Epicu (ani Mannequin) a nic z Fabu se necommituje. U každého assetu původ a licence. |

Proč B2: ve SjezdUE trvá změna C++ v enginu a test 5 až 6 minut, změna v jádru bez enginu vteřiny. Pravidla boje proto patří do jádra.

### 2.2 Repo

```
CLAUDE.md  PROGRESS.md (generovaný)  plans/BESTIARENA_PLAN.md  plans/progress.yaml
Bestiarena.uproject  Config/  .mcp.json
Source/BestiaSim/     čisté C++: Fixed, Input, Fighter, Moves, Hit, Match, Ai, Replay
Source/BestiaGame/    běh: Session (smyčka), Puppet (figury), Anim, Camera, Input, Ui, Audio, Fx, Tests
Source/BestiaEditor/  jen editor: Import, Retarget, Bake, Levels, Materials, Shots, Mcp (BestiaToolset)
Data/                 fighters/  moves/<postava>/  ai/  arenas/  texts/{cs,en}.json  skeleton.json
Assets/MANIFEST.yaml  každý zdrojový soubor: místo v úložišti, sha256, čím vznikl, licence
Assets/placeholder/   malé vlastní náhrady, aby šedý režim šel z čistého klonu
Tools/bestia/         Go: jediný vstupní bod
Tools/simcli/         samostatný program nad BestiaSim
Tools/pipeline/       Python a Blender skripty linky assetů
docs/                 overeni.md  metrics.yaml  licence.md  roles/  rubric/  shots/
handoff/  feedback/   zadání rolím a výhrady Olina (kap. 4)
```

| Příkaz `bestia` | Co dělá |
|---|---|
| `doctor` | stroj, engine, Xcode, místo na disku, běžící cizí procesy enginu |
| `data check`, `data report` | schéma, odkazy a pravidla z kap. 2.3; tabulka snímkových výhod |
| `sim build`, `test`, `match`, `tourney`, `replay` | všechno bez enginu |
| `ue build`, `test`, `import`, `retarget`, `bake`, `levels`, `run`, `shots`, `record`, `package` | obaly příkazů enginu |
| `assets pull`, `push`, `verify` | úložiště zdrojů podle manifestu |
| `judge sheet`, `score`, `calibrate` | archy snímků, skóre, kalibrace soudce |
| `test` | brána před commitem: `data check` + `sim test` + `ue test` (bez enginu ho přeskočí a řekne to) |
| `progress` | `PROGRESS.md` z `plans/progress.yaml` |

### 2.3 Data úderu

```json
{ "id": "senshi.st_pn", "anim": "senshi_st_pn", "context": "stand", "input": "PN",
  "frames": { "startup": 14, "active": 3, "recovery": 22 },
  "level": "mid", "damage": 21, "hitstop": 8, "blockstun": 16, "hitstun": 29,
  "on_counter": "launch", "reaction": "mid_heavy", "pushback_mm": 450,
  "tracks": "left", "reach_assist_mm": 1200,
  "cancel": [ { "from": 16, "to": 20, "into": ["senshi.st_pn_2"] } ],
  "hit": [ { "f": [14, 16], "bone": "foot_r", "r_mm": 140, "len_mm": 300 } ],
  "events": [ { "f": 14, "sfx": "kick_heavy", "fx": "spark_mid" } ],
  "generated": { "root_mm": [], "hit_track": [] } }
```

- Blok `generated` plní `bestia ue bake` z animace. Ostatní píše člověk nebo agent.
- `data check` hlídá:
  - součet snímků se rovná délce klipu;
  - každý úder má siluetu, zvuk a reakci;
  - výhoda na krytu nejvýš +3;
  - žádný řetěz nad 60 % zdraví;
  - odkazy `into` existují.
- `data report` vypíše snímkové výhody (na zásah, na kryt) jako tabulku pro ladění.
- Vstup je bitová maska na snímek a hráče. Stejný tvar má vstup AI i záznam zápasu.

### 2.4 Jak agent řídí engine

Kořen enginu je v `Tools/bestia/local.yaml` (mimo git).

| Účel | Tvar příkazu |
|---|---|
| Překlad editoru | `Engine/Build/BatchFiles/Mac/Build.sh BestiarenaEditor Mac Development -project=<abs> -UBADisableRemote` |
| Testy bez okna | `UnrealEditor-Cmd <uproject> -ExecCmds="Automation RunTests Bestia; Quit" -nullrhi -ReportExportPath=<dir>` a MCP server vypnutý přes `-ini:` |
| Commandlet | `UnrealEditor-Cmd <uproject> -run=<Jméno> -AgentMode -nullrhi -ExitTimeout=<s> -NoProgressTimeout=<s>` |
| Hra bez okna, záznam | `UnrealEditor <uproject> <mapa> -game -AgentMode -ResX= -ResY= -ExitTimeout=<s>` (render mimo obrazovku na Metalu **OVĚŘ**) |
| Balíček | `RunUAT.sh BuildCookRun -project= -platform=Mac -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory= -unattended` |

**Ověřeno ve SjezdUE na témže MacBooku (25. 12. 2026):**
- Projekt jde založit z textu: `.uproject`, cíle a moduly psané ručně. Editor se přeložil na Xcode 27.3 a macOS 27.2, i když je dokumentace Epicu pro 5.9 neuvádí.
- Přírůstkový překlad editoru trvá 181 až 248 s, bez změny 13,5 s. `ue test` 97 až 167 s, první běh 566 s.
- Čisté C++ jádro dává v enginu stejné bity jako samostatný program (18 z 18 běhů). Potřebuje `FPSemantics = Precise` a vlastní PCH modulu.
- Návratový kód nestačí. Test, který nespustil nic, vrátil 0: čte se `index.json` reportu. Commandlet mapu uložil a vrátil 1, protože engine počítá cizí `LogInit: Error`: úspěch hlásí vlastní značka.
- `.uproject` s `DisableEnginePluginsByDefault` a jmenovitě zapnutými pluginy `ModelContextProtocol`, `ToolsetRegistry`, `EditorToolset`, `SceneCaptureToolset`, `PerfToolset`, `AutomationTestToolset`, `ConfigSettingsToolset`, `BlueprintToolsets` se přeloží a testy s ním projdou.
- Vlastní sada nástrojů se registruje až po `OnPostEngineInit`. Port MCP 8000 koliduje s jinými službami.
- UAT při balení otevře akcelerátor sestavení na všech rozhraních (port 1345): vypnout vzdálené sestavení i tam **OVĚŘ přepínač**.
- Neověřeno: výsledek balíčku pro Mac (25. 12. večer ještě běžel) a celá zkouška MCP. Obojí je úkol M0.
- Stroj: svazek s enginem nesmí rozlišovat velikost písmen; engine s mezipamětí chce kolem 150 GB.

**Zjištěno v instalaci 5.9 (zdroják enginu a `Engine/Extras/AgentTools`), chování na Macu OVĚŘ:**
- `-AgentMode` nebo `UE_AGENT_MODE=1` přidá `-unattended -nosplash -nopause`, log jako JSON na stdout a render mimo obrazovku, pokud není `-nullrhi`. Seed náhody zapíše do logu a `-AgentSeed=<n>` běh zopakuje.
- Zapíše `Saved/Logs/<exe>-<pid>.result.json` a tiskne značky `UE_RUN`. Kódy: 0 v pořádku, 1 chyba, 3 pád, 124 časový limit, 125 bez postupu, 126 zatuhnutí, 130 zabito. Podle Epicu nula sama úspěch neznamená: čte se `reason` a počty chyb.
- Engine dodává nástroje pro agenty: `run/native_run.py` (jeden běh do `result.json`), `look/compare.py` (porovnání snímků s prahy z opakovaných běhů), `mcp/mcp_smoke.py`, výtah z logu a skilly `unreal-headless-run`, `unreal-build-diagnosis`, `unreal-log-triage`. `bestia` je volá, nekopíruje.
- Další sady nástrojů v instalaci, všechny experimentální: `InputToolset` (vkládá klávesy a akce do běžící hry: cesta pro agenta hráče), `AnimBlueprintToolset`, `NiagaraToolsets`, `MetaSoundToolset`, `SlateInspectorToolset`, `RewindDebuggerToolset`, `MovieRenderPipelineToolset`, plugin `AgentLook` (`Look.Run <views.json>`).
- Jeden strom enginu snese jeden UnrealBuildTool naráz. Každý editor má vlastní port MCP (`-ModelContextProtocolPort=`).

**Pravidla:**
- MCP: jedno volání naráz, nic nad 60 s, výsledek pokusu zapsat zpět do kódu nebo dat.
- Úlohy nad 10 minut (cook, balíček, dávky) přes `nohup` a `disown` s logem a PID v `run/`.
- Vlastní `BestiaToolset`: `GetMatchState`, `LoadReplay`, `StepFrames`, `SetPose(úder, snímek)`, `CaptureShot`, `FrameStats`, `ReloadData`.

### 2.5 Testy

| Vrstva | Co hlídá | Kde běží | Kdy |
|---|---|---|---|
| Data | pravidla z kap. 2.3 | Go, kdekoli | každý commit |
| Jádro: scénáře | úder X ze vzdálenosti d proti stojícímu, skrčenému, skákajícímu a po kroku stranou jako tabulka očekávání; kryt, hod, vyproštění, vyhození, KO, časovač | `simcli` | každý commit |
| Jádro: determinismus | stejné vstupy a seed dají stejný otisk; uložené záznamy dají uložené otisky na Macu i na Linuxu | `simcli`, CI | každý commit |
| Jádro: fuzz | 10 000 zápasů s náhodným vstupem: zápas vždy skončí, nikdo neuvízne, těla se neprolnou, nikdo neopustí arénu | `simcli` | commit zkráceně, noc plně |
| Rovnováha | turnaj botů a matice výher (kap. 2.6) | `simcli` | před buildem pro Olina |
| Engine | modul dává stejné otisky jako `simcli`; data se načtou; každý klip existuje, má správnou délku a kosti | automation test, `-nullrhi` | před pushem |
| Animace | meze kloubů (loket, koleno, zápěstí, rameno), skluz chodidel, skoky rychlosti, shoda pózy zásahu se zadáním | Python v lince, znovu po retargetu | každý klip před přijetím |
| Obraz | arch siluet (překryv dvou siluet pod prahem), pevné pohledy proti referenci, čas snímku p95 | MacBook, render mimo obrazovku | každý build |
| Hraní | čerstvý agent bez znalosti kódu zahraje build a sepíše pevný seznam chyb; opravy se ověřují stejnými vstupy | `InputToolset` nebo skript vstupů a snímky | build pro Olina |
| Člověk | pad, dva hráči, zvuk | Olin | body STOP |

### 2.6 Boti a tisíce zápasů

- AI je součást `BestiaSim`. Čte stav zpožděný o N snímků a vydává stejnou bitovou masku jako hráč, takže neumí nic, co hráč ne. Obtížnosti jsou soubory `Data/ai/*.json`: zpoždění reakce, pravděpodobnost krytu, trestání, dokončení řetězu, paměť na opakování.
- Zkušební boti: `Novice` (napodobuje začátečníka), `Masher` (náhodná tlačítka), `Spammer` (jeden úder), `Turtle` (jen kryt), `Runner` (jen couvá).
- `bestia sim tourney --matches N --seed S` odehraje všechny dvojice na všech jádrech, vypíše matici a uloží nejhorší zápasy jako záznamy. Cíl rychlosti: 10 000 zápasů do 5 minut na MacBooku (odhad, změř v M1).
- Meze:
  - `senshi` proti `xeno` 45 až 55 % na každé obtížnosti;
  - strana P1 proti P2 48 až 52 %;
  - `Novice` proti lehké 60 až 85 %, proti těžké do 10 %;
  - `Spammer`, `Turtle` a `Runner` proti střední do 25 %;
  - kolo trvá 25 až 60 s, časový limit rozhodne do 10 % kol.
- Běží na MacBooku a v noci v GitHub Actions na Linuxu. GPU stroje se na boty nepoužívají.
- Záznam = seed + vstupy + otisk dat. Engine přehraje libovolný záznam (`bestia ue run --replay`). Filmařský režim vybírá nejlepší z N odsimulovaných kol podle skóre podívané (protiúdery, vyhození, střídání vedení, těsný konec).

## 3. Linka assetů

### 3.1 Kdo co dělá

| Krok | Stroj a služba | Nástroj | Výstup |
|---|---|---|---|
| Koncepty, pohledy ze stran, klíčové pózy, siluety | SPARK, `sparkctl`, profil `comfy` | ComfyUI: Qwen-Image; úpravy Qwen-Image-Edit **OVĚŘ, že je nainstalovaný** | PNG s metadaty |
| Obrázek → 3D síť | L40S přes `qctl`, nebo podle toho, co má Mutants | TRELLIS nebo TRELLIS.2; Hunyuan3D 2.x (licence **OVĚŘ**) | GLB |
| Úklid sítě, UV, textury, kostra, váhy | M2 (Mutants), Blender bez okna | skripty v Blenderu; UniRig jako pomoc **OVĚŘ** | FBX |
| Video pohybu | SPARK, profil `comfy` | Wan 2.2 I2V a T2V 14B, zrychlená varianta se 4 kroky **OVĚŘ kvalitu** | MP4 |
| Video → pohyb | L40S | GVHMR; záloha WHAM nebo 4D-Humans; SAM 3D Body **OVĚŘ**; GEM-X z předlohy **OVĚŘ** | rotace kloubů |
| Text → pohyb | L40S, případně editor | HY-Motion **OVĚŘ**; plugin `Kimodo` v UE 5.9 **OVĚŘ** | BVH nebo FBX |
| Čištění a časování na snímky z dat | MacBook nebo L40S, Blender bez okna | vlastní skripty | FBX na klip |
| Import, retarget, bake | MacBook, commandlety | Interchange, IK Retargeter | `.uasset` (mimo git), JSON |
| Snímky a hodnocení | MacBook (render), SPARK doplněk `vl` (Qwen2.5-VL), soudce Claude | `bestia judge` | archy PNG, skóre |
| Zvuk | SPARK, doplňky `audio-sfx`, `audio-music`, služba `tts` | modely za službami **OVĚŘ** | WAV |

**SPARK:**
- Jen přes `sparkctl` (`lease`, `exec` nebo `run`, heartbeat do 5 minut, `done` nebo `fail`). Nový projekt má strop priority 20.
- V ComfyUI jeden job naráz. Výstupy idempotentní a hned kopírované do úložiště projektu. Číst `node_errors`.
- Dávka musí jít navázat, vyšší priorita ji může odsunout. Wan job běží kolem 25 minut bez záchytného bodu.
- Doplněk `vl` občas nenaběhne: zkusit třikrát a úlohu na něm nenechat viset.
- SPARK je aarch64 a oficiální Blender pro něj není. Modely s vlastními CUDA rozšířeními proto patří na L40S a Blender na Macy nebo L40S.

**L40S:**
- GPU okna jen přes dispečer `qctl`, o který se žádá L40S session.
- Před během přečíst její poznámky k modelům. Pracovní adresář napřed synchronizovat z Macu. Výstupy na studený disk.
- Stroj má málo systémové paměti: velké modely načítat po jednom.

### 3.2 Koncept (SPARK)

1. Tři směry vzhledu pro každou postavu, Olin vybere (STOP v M3).
2. Arch pohledů v A-póze (zepředu, z boku, zezadu, tříčtvrteční), hlava zvlášť zblízka.
3. Arch 22 siluet úderů pro každou postavu.

Prompt, seed a model se ukládají vedle obrázku. Text do obrázků se nesází.

### 3.3 Model a kostra (Mutants, kap. 7)

- Jména a hierarchie kostí podle UE5 Mannequina (`root`, `pelvis`, `spine_01` až `spine_05`, `neck_01`, `neck_02`, `head`, paže, prsty, nohy, twist a IK kosti). Vlastní kosti navíc mají předponu `bx_` (vlasy, sukně nebo úbor, čelist, ocas).
- Definice je text: `Data/skeleton.json` (jména, rodiče, klidová póza každé postavy). Nástroj z ní vyveze referenční FBX pro Mutants.
- Mannequin od Epicu je v instalaci enginu jen k místnímu porovnání. Do repa nepatří.
- Proč kompatibilita: nástroje IK Rigu v enginu poznají řetězce kostí samy, obě postavy sdílejí základ reakcí a místně jdou zkoušet hotové animace.
- Bestie má dvounohou stavbu s jinými poměry (dlouhé paže, shrbená páteř). Ocas je řetěz `bx_tail_*` a hýbe se procedurálně, jen na pohled, mimo jádro.

### 3.4 Animace: tři cesty

O poměru cest rozhodne měření v M3.

**A. Video → pohyb** (místní obdoba linky předlohy), pro údery a nástupy:
1. Klíčová póza zásahu jako obrázek podle siluety.
2. Wan 2.2 natočí „herce“: neutrální lidskou postavu v přiléhavém oblečení, celé tělo, pevná kamera, prázdné pozadí, pomalé a přehnané podání. Odhad pózy je na skutečných lidech nejpřesnější. Vzhled postavy v téhle cestě nehraje roli.
3. Dva až tři záběry na úder. Model na L40S z nich přečte rotace kloubů.
4. Skript vybere záběr podle měření a přečasuje ho na snímky z dat.
5. Póza zásahu se dotáhne na klíčovou pózu: z obrázku pózy se přečte 3D póza a slouží jako cíl IK.
6. Úklid: chodidla na zemi, meze kloubů, vyhlazení mimo okamžik zásahu.

**B. Text → pohyb**, pro chůzi, stoje, reakce a vstávání:
- Krátký popis → model → stejný úklid jako v A.

**C. Klíčování z textu**, náhradní a dokončovací cesta bez licenčního rizika:
- Úder jsou 3 až 5 póz (nápřah, zásah, dojezd, návrat) zapsaných jako čísla v `Tools/pipeline/poses/*.json`.
- Blender je proloží a agent je ladí smyčkou render → soudce → oprava.
- Předloha zjistila, že film sám nestačí a zásah se stejně doposovává ručně.

**Rozpočet GPU:**
- MVP: 16 úderů × 3 záběry = 48 videí, kolem 20 hodin SPARKu bez zrychlení.
- v1: 44 úderů × 3 záběry = 132 videí, kolem 55 hodin.
- Zrychlená varianta to má zkrátit několikrát **OVĚŘ**.

**Licence:**
- Tělové modely SMPL a SMPL-X, na kterých stojí GVHMR i WHAM, jsou ve výchozím stavu jen pro nekomerční užití.
- Licence Hunyuan podle všeho neplatí pro EU **OVĚŘ**.
- Do `docs/licence.md` patří řádek pro každý model dřív, než jeho výstup vstoupí do hry (otázka 3).

### 3.5 Retarget, kontrola a soudce

- Pohyb přichází na jedné zdrojové kostře `mocap`. Commandlet `BestiaRetarget` vyrobí IK Rig a Retargeter pro každou postavu a dávkou převede klipy. Třídy řadičů a dávky v instalaci jsou, volání z commandletu **OVĚŘ**. Náhradní cesta je retarget v Blenderu.
- Pořadí kontrol:
  1. měření (klouby, skluz, skoky, délka), tvrdá brána;
  2. arch 6 až 8 snímků na klip ohodnotí model `vl` podle pevné rubriky v `docs/rubric/` (čitelnost z dálky, anatomie, kontakt, plynulost, odlišnost);
  3. soudce Claude projde, co má pod 6 z 10.
- Soudce z obrázků je druhé oko, ne brána. Napřed kalibrace na 18 klipech se známou pravdou (schválně dobré i zkažené). Znění dotazu se verzuje, protože mění skóre až o 3 body.

### 3.6 Úložiště a evidence

- Zdroje (GLB, FBX, PNG, WAV, MP4) leží mimo git v úložišti na NAS (otázka 1). V gitu je jen `Assets/MANIFEST.yaml`: cesta, sha256, model a verze, prompt, seed, datum, licence, kdo dodal.
- `bestia assets verify` odmítne soubor bez řádku nebo s jiným otiskem.

## 4. Organizace agentů

Jeden člověk a čtyři role, ne 54 agentů.

| Role | Kde běží | Vlastní | Nesmí |
|---|---|---|---|
| **Integrátor** (session Bestiarena) | MacBook | větev `main`, `Source/BestiaGame`, `Source/BestiaEditor`, `Content/`, buildy, přijímání assetů | hodnotit vlastní práci |
| **Jádro** (subagenti a worktree téže session) | MacBook | `Source/BestiaSim`, `Data/`, `Tools/simcli`, boti, testy jádra | spouštět engine |
| **Modely** (session Mutants) | M2 | sítě, kostry, váhy, textury (kap. 7) | zapisovat do herního repa jinak než PR do manifestu |
| **Pohyb** (vlastní session) | MacBook nebo M2; GPU přes `sparkctl` a `qctl` | `Tools/pipeline`, klipy, zvuk | spouštět engine, měnit data úderů mimo blok `generated` |
| **Soudci** (čerství subagenti bez kontextu) | MacBook | zprávy: seznam chyb z hraní, skóre úderů, revize kódu | opravovat, co posuzují |

**Předávky jsou soubory:**
1. Zadání je položka v `plans/progress.yaml` a soubor `handoff/<id>.md`: co, vstupy, hotovo když, kam odevzdat.
2. Odevzdání jsou soubory v úložišti a PR s řádky v manifestu.
3. Přijetí: Integrátor spustí `assets verify`, import a testy. Zamítnutí se vrací se snímkem a číslem z měření.
4. Výhrady Olina se zapisují doslova s časem do `feedback/<datum>.md` a stávají se položkami příštího buildu.

**Binární soubory bez konfliktů:**
- `.uasset` a `.umap` jsou odvozené výstupy, nikdo je neupravuje ručně a neslučují se: vyrobí se znovu.
- Importy, bake a mapy pouští jen Integrátor. Jeden zapisovatel do `Content/`.
- Engine běží v jedné úloze naráz. `bestia` před startem čeká na cizí UnrealBuildTool a editor, i ze SjezdUE.
- Ostatní role pracují jen s textem a se zdrojovými soubory v úložišti. Jejich worktree engine nespouští.
- Co nejde vyrobit kódem (například efekt přes nástroje MCP), má recept v repu a řádek v manifestu.

**Trvalá pravidla (metoda předlohy, upravená):**
- Agent nikdy nehodnotí vlastní práci.
- Úder začíná siluetou a končí porovnáním s ní.
- Každý klip se před přijetím měří.
- Po každém buildu pro Olina hraje čerstvý agent a píše pevný seznam chyb.
- Před buildem běží matice botů.
- Každý build má seznam změn a snímky před a po.
- Pad, dva hráče a zvuk ověřuje člověk.

**Šetření tokenů:**
- CLAUDE.md do 80 řádků, role v `docs/roles/`.
- Soudci dostávají jen obrázky a rubriku.
- Ve vlnách subagentů se testy píšou, ale spouštějí jednou po vlně.

**[WF]** Workflow soubor autora může změnit: počet a řez rolí; kdo má poslední slovo (soudce, nebo integrátor); tvar předávky; rytmus buildů; zadávání vzhledu cílovými obrázky; způsob, jakým agent ovládal editor. Do té doby platí tato kapitola.

## 5. Milníky

Pořadí M0 → M1 → M2 → M4 → M5 → M6. M3 běží souběžně od M0, protože hru nepotřebuje. M4 potřebuje M2 i M3. Odhady jsou dny práce sessions, ne kalendář.

| Milník | Stroj | Odhad | Hotovo, když |
|---|---|---|---|
| **M0 Kostra** | MacBook | 1 den | viz níže |
| **M1 Jádro boje bez enginu** | MacBook, CI | 3–4 dny | viz níže |
| **M2 Šedý Unreal**, STOP | MacBook | 4–5 dní | viz níže |
| **M3 Linka assetů na jednom řezu**, STOP | SPARK, L40S, M2, MacBook | 5–8 dní | viz níže |
| **M4 Dvě postavy, MVP**, STOP | všechny | 8–12 dní | viz níže |
| **M5 Plná šíře** | všechny | 12–18 dní | viz níže |
| **M6 Vydání** | MacBook | 3–5 dní | viz níže |

**M0.** Repo skillem `bootstrap-repo` (viditelnost řekne Olin, otázka 1), projekt z textu se třemi moduly, prázdná mapa z commandletu, jeden automation test, CI na Linuxu pro `sim test`, `.mcp.json` na portu 8018. Hotovo, když:
- `bestia test` projde;
- `ue build` a `ue test` proběhnou bez okna a report hlásí aspoň jeden prošlý test;
- `ue package --platform mac` vyrobí aplikaci, která se spustí s `-AgentMode -ExitTimeout=60`, vypíše `UE_RUN READY` a skončí s `result.json` bez chyb;
- zkouška MCP proběhne (vypsat nástroje, přidat a smazat krychli, snímek, vložit stisk klávesy);
- časy jsou v `docs/metrics.yaml` a `docs/overeni.md` má vyřešená OVĚŘ z kap. 2.4.

**M1.** Pohyb, kapsle, 8 náhradních úderů na postavu z JSON, kryt, hit stop, vyhození, pád a vstávání, hod, kola, AI a zkušební boti, záznamy. Hotovo, když:
- projde aspoň 60 scénářových testů;
- 1 000 náhodných zápasů dá dvakrát stejné otisky na Macu a stejné v CI na Linuxu;
- turnaj 10 000 zápasů doběhne a žádný zápas neuvízne;
- `Spammer`, `Turtle` a `Runner` mají proti střední obtížnosti pod 25 %.

**M2.** Figury z primitiv řízené jádrem, kamera, klávesnice a pad, dva hráči, HUD, trénink s kapslemi, šedá aréna z kódu, ukázka, záznam. Hotovo, když:
- test v enginu potvrdí shodné otisky s `simcli` na 20 záznamech;
- čas snímku p95 je pod 16,7 ms při 1920×1200;
- `bestia ue record` vyrobí bez okna minutové video zápasu počítačů;
- čerstvý agent odehraje zápas a sepíše seznam chyb.

STOP: Olin hraje sám i ve dvou na padu a hodnotí pocit 1 až 5.

**M3.** `senshi` nahrubo od konceptu po hru: model s kostrou, stoj, chůze, 3 údery, 1 reakce. Cesty A, B a C se porovnají na třech pohybech. Hotovo, když:
- všechny klipy projdou měřením;
- soudce má na kalibrační sadě aspoň 14 z 18 správně;
- je změřený čas a GPU minuty na jeden úder každou cestou;
- `docs/licence.md` má řádek pro každý použitý model;
- existuje video ze hry.

STOP: Olin schválí vzhled a vybere cestu pohybu.

**M4.** Obě postavy s 8 údery a 29 klipy, aréna `dome`, zvuky a efekty zásahu, tři obtížnosti. Hotovo, když:
- matice z 2 000 zápasů splní meze z kap. 2.6;
- arch siluet nemá dvojici nad prahem;
- seznam chyb od čerstvého agenta je z 80 % opravený a ověřený stejnými vstupy;
- existuje balíček pro Mac.

STOP: Olin a druhý člověk hrají na padu.

**M5.** Hotovo, když:
- všechny položky sloupce Později z kap. 1.3 a 83 klipů na postavu jsou vidět v jednom záznamu od titulu přes žebřík po závěr;
- automat odehraje 100 KO bez pádu;
- průměr soudce je aspoň 7 z 10 a nejvýš desetina úderů má pod 6;
- výkon z M2 drží.

**M6.** Kontrola originality jmen a motivů, licence, README, trailer z filmařského režimu, podepsaný balíček (podpis přes Olinův účet). Hotovo, když existuje stažitelný build a trailer.

Součet je 36 až 53 dní práce, kalendářně zhruba 6 až 9 týdnů při souběhu M3. Největší nejistota je M3.

## 6. Rizika a otázky pro Olina

Doporučená volba je vždy a). Bez odpovědi se použije.

1. **Repo a velké soubory.** a) veřejné repo, zdroje assetů mimo git na NAS s manifestem, `.uasset` se generují; b) soukromé repo s Git LFS; c) veřejné repo s placeným LFS.
2. **Tělo bestie.** a) dvounohá na kostře kompatibilní s Mannequinem, ocas a doplňky navíc (čtení pohybu z videa umí jen lidskou kostru); b) čtyřnohá nebo jiná stavba, animace ručně, zhruba dvakrát až třikrát dražší.
3. **Licence modelů pohybu a 3D** (část je jen nekomerční nebo vylučuje EU). a) do vydání jen výstupy modelů s jasnou komerční licencí, ostatní jen na pokusy; b) hra zůstane nekomerční a bere se nejlepší kvalita; c) pohyby jen klíčované cestou C.
4. **Vzhled.** a) stylizovaná anime kresba s vlastní paletou, levná na M1 Pro, tři návrhy v M3; b) realistický PBR; c) low-poly.
5. **Kryt.** a) držet vzad jako v Tekkenu a volitelně tlačítko krytu pro začátečníky; b) jen tlačítko; c) jen vzad.
6. **Windows build.** a) v1 jen macOS, Windows po vydání; b) půjčený nebo pronajatý stroj s Windows na balíček a 4K záběry; c) Linux editor na L40S jen pro render záběrů.
7. **Hlava bojovnice** (generované sítě mívají špatný obličej; předloha ji dělala jedenáctkrát). a) hlava jako samostatný kus s tvary obličeje; b) parametrický základ postavy a generovat jen úbor a textury; c) statický obličej.
8. **Jména postav, arén a úderů.** a) pracovní kódy do M4, pak pět návrhů od Clauda; b) dodá Olin hned.
9. **Workflow soubor autora předlohy.** a) nečekat, po dodání revize kap. 4 a míst [WF]; b) počkat s M3.
10. **Souběh se SjezdUE na témže MacBooku** (jeden strom enginu, 32 GB paměti). a) jedna úloha enginu naráz, `bestia` čeká; b) SjezdUE pozastavit; c) druhý stroj.
11. **L40S pro hru.** a) ano, okna přes `qctl` po dohodě s L40S session; b) ne, vše na SPARKu (pomalejší, část modelů na aarch64 nemusí jít).

Rizika bez rozhodnutí:
- Rychlé údery se ve videu se 16 snímky za sekundu rozmažou. Proto pomalé podání, přečasování a dotažená póza zásahu.
- Fronta GPU pustí jeden job naráz. Rozpočet záběrů je v kap. 3.4.
- UE 5.9 je čerstvá a nástroje pro agenty jsou experimentální. Nic trvalého na nich nestojí, každá má náhradní cestu.
- Vlastní `UAnimInstance` v C++ a vstup dvou hráčů přes `IInputProcessor` jsou neověřené. Ověří je M2 jako první.
- Soudce z obrázků se mýlí (v předloze 14 z 18). Tvrdá brána jsou měření a Olin.
- Balíček pro Mac na Xcode 27 není potvrzený. Ověří ho M0. Když neprojde: Xcode podle dokumentace Epicu vedle stávajícího.

## 7. Zadání pro session Mutants

**Napřed odpověď, do jednoho dne:**
1. Které modely obrázek → 3D má rozchozené, na kterém stroji, jak dlouho trvá jedna síť a s jakou licencí.
2. Jakou kostru a váhy umí vyrobit a čím (Blender bez okna, verze, doplňky).
3. Co potřebuje od nás navíc.

**Od nás dostane:**
- archy pohledů a hlavy z kap. 3.2;
- `Data/skeleton.json` a referenční FBX kostry;
- tabulku měr níže.

**Dodávka na postavu, ve dvou krocích:**
- **Hrubý model do 1 dne** (pro M3): síť s kostrou a váhami, klidně ošklivá, ve správných mírách.
- **Konečný model** (pro M4).

| Položka | Požadavek |
|---|---|
| Formát | FBX (síť, kostra, váhy) a GLB na náhled; 1 jednotka = 1 cm; osa Z nahoru; chodidla v počátku; A-póza; orientace při importu do UE **OVĚŘ na hrubém modelu** |
| Míry | `senshi` 1,70 m, `xeno` 2,10 m |
| Trojúhelníky | tělo do 40 tisíc, postava celkem do 60 tisíc; bez LOD |
| Materiály | nejvýš 3 na postavu; textury 2K: barva, normála, ORM |
| Díly | tělo, hlava (ústní dutina, oči zvlášť), vlasy, úbor, drápy nebo zbraň, ocas: každý jako samostatný objekt |
| Kostra | jména a hierarchie podle `Data/skeleton.json`; vlastní kosti s předponou `bx_`; ocas aspoň 6 článků; vlasy a úbor v řetězech |
| Váhy | nejvýš 8 vlivů na vrchol, normalizované; žádný vrchol bez váhy |
| Zkouška deformace | rendery šesti póz: A-póza, hluboký dřep, vysoký kop, ruce nad hlavou, úklon s rotací trupu, kryt |
| Body | značky `hand_r`, `hand_l`, `foot_r`, `foot_l` pro kapsle zásahu; `bx_weapon`, pokud má zbraň |
| Obličej (Později) | tvary `blink_l`, `blink_r`, `jaw_open`, `angry`, `pain`, `smile` |
| Evidence | u každého souboru model a verze, prompt, seed, vstupní obrázky, licence, sha256 |
| Odevzdání | soubory do úložiště, PR s řádky do `Assets/MANIFEST.yaml`, k tomu tři náhledy |

**Později (M5):** rekvizity arén, 10 až 20 kusů, dohromady do 150 tisíc trojúhelníků, modulární.

**Mutants nedělá:** animace, import do Unrealu, materiály ve hře. Do herního repa zapisuje jen PR do manifestu.

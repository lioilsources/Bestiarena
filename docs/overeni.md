# Ověření míst označených OVĚŘ (kap. 2.4)

Časová pojistka: neověřená cesta má dva pokusy nebo 60 minut, pak náhradní cesta a zápis sem.
Stroj: MacBook Pro M1 Pro, 32 GB, macOS 27.2, Xcode 27.3, UE 5.9.0 (CL 61469031). Běhy jsou v `docs/lab/runs.jsonl`.

| Místo v plánu | Stav | Jak to je |
|---|---|---|
| 2.4 balíček pro Mac na Xcode 27 | ověřeno | PACKAGE_RESULT |
| 2.4 UAT a akcelerátor sestavení na všech rozhraních (port 1345) | ověřeno | S `-ubtargs=-UBADisableRemote` UBA na 1345 nenaslouchá: v logu balíčku žádné `Listening on 0.0.0.0` a `lsof` během dvou balení (SjezdUE a Bestiarena, kontrola každých 5 s) port neviděl. |
| 2.4 `-AgentMode` na Macu: `result.json`, značky `UE_RUN` | ověřeno | Hra s `-AgentMode` tiskne `UE_RUN CONFIG`, `SEED`, `READY map=Empty` a `DONE 0`. Engine sám píše `result.json` (`UE::RunResult`, `-ResultFile=` nebo `Saved/Logs/<exe>-<pid>.result.json`). `ue smoke` pouští hru přes `Engine/Extras/AgentTools/run/native_run.py` (fixture `boot`), ten píše svůj `result.json` v1 a výsledek hry vkládá do `process_result`. SMOKE_RESULT |
| 2.4 render mimo obrazovku na Metalu | ověřeno, s výhradou | Zabalená hra s `-AgentMode` bez `-nullrhi` běží na Metalu (SM5, okno bez rámu), 300 snímků za 19 s včetně startu, `UE_RUN DONE 0`. Výhrada: Metal na M1 odmítne 4 compute kernely enginu (threadgroup memory 49152 > 32768 B) a zaloguje je jako chyby. Brána `ue smoke` proto běží s null RHI; kernely dohledat v M2 (kandidáti: Lumen, TSR). |
| 2.4 zkouška MCP (nástroje, krychle, snímek, klávesa) | MCP_STATE | MCP_RESULT |

## Nalezené pasti

- **Archiv balíčku na Macu je prázdná aplikace.** `BuildCookRun -archive` v 5.9 kopíruje `Binaries/Mac/Bestiarena.app` bez `Contents/UE` (bez paků a projektu). Taková hra skončí hláškou „Failed to open descriptor file“. Úplná aplikace je ve stagingu. `ue package` proto používá `-stagingdirectory=run/package` a `ue smoke` aplikaci bez `Contents/UE` nebere.
- **App Sandbox ve vývojovém buildu.** Výchozí `Sandbox.Server.entitlements` zapne sandbox i pro Development. Sandboxovaná hra spuštěná z `run/` (externí svazek) visí před otevřením logu (`sandbox_extension_issue_file_to_process failed`) a nemůže psát mimo svůj kontejner (`-ResultFile=`). `Config/DefaultEngine.ini` proto dává vývojovým buildům `Unrestricted.entitlements`; Shipping dál `Sandbox.NoNet`.
- Doba v `runs.jsonl` u `ue` příkazů zahrnuje čekání na cizí proces enginu (sdílený strom se SjezdUE). Čistý čas balení je `BuildCookRun time` v logu.

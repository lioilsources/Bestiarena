# Rozhodnutí Olina

Odpovědi na otázky z kap. 6 plánu `BESTIARENA_PLAN.md`. Mají přednost před plánem.

## 2026-12-25

| # | Otázka | Rozhodnutí |
|---|---|---|
| 1 | Repo a velké soubory | Veřejné repo `lioilsources/Bestiarena`. **Nic na NAS.** Zdroje assetů mimo git na externím disku MacBooku (`run/` přes symlink, viz infra konvence), v gitu jen `Assets/MANIFEST.yaml`. |
| 2 | Tělo bestie | **Čtyřnohá** nebo jiná nelidská stavba. Čtení pohybu z videa (lidská kostra) pro ni neplatí: animace cestou C (klíčování z textu) a text→pohyb pro zvířata, kde to jde. Kostra bestie je vlastní (ne Mannequin), reakce se nesdílejí. |
| 3 | Licence modelů | **Hra zůstává nekomerční**, bere se nejlepší kvalita. Licence se dál evidují v `docs/licence.md`. |
| 4 | Vzhled | **Připravit všechny varianty**: stylizované anime, realistické PBR i low-poly. Výběr až podle výsledků. |
| 5 | Kryt | Držet vzad jako v Tekkenu, volitelně tlačítko krytu pro začátečníky. |
| 6 | Platformy | **macOS, Windows i Linux.** Windows a Linux build potřebují vlastní stroj (Linux: L40S nebo CI; Windows: stroj s Windows). |
| 7 | Hlava bojovnice | Samostatný díl s tvary obličeje. |
| 8 | Jména | Bojovnice **Mia**, bestie **Bestie**. Kódy v datech: `mia`, `bestie`. |
| 9 | Workflow soubor předlohy | Nemáme ho. **Napíšeme vlastní** (`docs/WORKFLOW.md`). |
| 10 | GPU | **Paralelně SPARK i L40S.** Benchmarky porovnávající oba stroje. |
| 11 | Kostra a váhy | Bez odpovědi, platí doporučené: vlastní nástroj na auto-rig (Blender bez okna, automatické váhy, případně auto-rig model). |

## Projekt je laboratoř

Olin: „je to lab, trackuj co můžeš“. Každý běh (GPU, build, test, generování, agent) se zapisuje do `docs/lab/runs.jsonl`:
co, kdy, stroj, model a verze, doba, paměť (VRAM, RAM), cena nebo energie, výsledek. Souhrny a grafy v `docs/lab/`.

Olin: „pokračuj bez ptaní až do konce“. Zastavuje se jen u věcí, které chtějí jeho přihlášení, peníze nebo mazání.

## 2026-12-31

| # | Otázka | Rozhodnutí |
|---|---|---|
| 12 | Nové postavy | **Ája** (`aja`), bojovnice s velkým mečem, nová postava, Mia se nemění. Pak **Quad** (`quad`), kluk se **6 pažemi** a 2 nohama, původní návrh, ne Kálí. Plán: `plans/NOVE_POSTAVY.md`. |
| 13 | Verze 1.0.0 | Vyjde dřív, nové postavy až do 1.1.0. |

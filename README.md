# Bestiarena

Původní 3D bojovka jeden na jednoho v Unreal Engine 5.9. Proti sobě stojí **Mia**, rychlá bojovnice
v anime stylu, a **Bestie**, čtyřnohá bio-mimozemská bestie s krunýřem, chapadlovými pažemi a ocasem.
Hraje se ve třech arénách: Quarantine Dome, Skyline Pad a Glowroot Court. Každá má tři vzhledy (anime, PBR, low-poly).

Hra má údery podle končetin, kryt, hody, krok do hloubky, vyhození a údery do vzduchu, stěny a odrazy a kola.
K tomu soupeře řízeného počítačem v pěti úrovních, dva hráče na jednom stroji, žebříček s koncem pro každou postavu,
trénink se snímkovými daty, seznam úderů s galerií klipů a filmařský režim, který sám vybere a natočí nejlepší zápas.

Boj počítá samostatné jádro v C++ (`Source/BestiaSim`) s pevným krokem 60 Hz a jen s celými čísly. Je proto
deterministické a každý zápas jde přehrát ze záznamu vstupů. Unreal kreslí, hraje zvuk a čte vstup.

Trailer a stažení: [Releases](https://github.com/lioilsources/Bestiarena/releases).

## Stažení a spuštění (macOS, Apple Silicon)

1. Stáhni `Bestiarena-<verze>-mac-arm64.zip` z Releases a ověř otisk:
   `shasum -a 256 Bestiarena-*-mac-arm64.zip` (musí se shodovat s `.sha256` u vydání).
2. Rozbal ZIP a přesuň `Bestiarena.app` třeba do Aplikací. Hra potřebuje interní disk, z externího disku se nespustí.
3. Aplikace má zatím jen podpis ad hoc, ne podpis vývojáře Apple, a není notarizovaná. Proto ji macOS napoprvé
   nepustí. Otevři ji takto:
   - klikni na `Bestiarena.app` pravým tlačítkem (nebo s Ctrl), zvol **Otevřít** a v dialogu znovu **Otevřít**;
   - novější macOS tuto zkratku nenabízí. Pak hru jednou zkus spustit, otevři **Nastavení systému → Soukromí
     a zabezpečení** a u hlášky o Bestiareně klikni na **Přesto otevřít**;
   - nebo v Terminálu: `xattr -dr com.apple.quarantine Bestiarena.app`.

Potřebuje macOS 14 nebo novější a Mac s čipem Apple. Windows a Linux build zatím nejsou.

## Ovládání

| | Hráč 1 (klávesnice) | Hráč 2 (klávesnice) | Pad |
|---|---|---|---|
| pohyb | W A S D | šipky | páčka nebo kříž |
| krok do hloubky | klepnout W / S | klepnout ↑ / ↓ | klepnout nahoru / dolů |
| skok, skrčení | držet W / S | držet ↑ / ↓ | držet nahoru / dolů |
| levá ruka, pravá ruka, levá noha, pravá noha | U I J K | NumPad 4 5 1 2 | X/□ Y/△ A/× B/○ |
| kryt | držet vzad, nebo L | držet vzad, nebo NumPad 0 | držet vzad, nebo RB |
| hod | U+J | 4+1 | X+A |
| menu | šipky nebo WASD, Enter/Mezerník/U potvrdit, Esc zpět | | kříž, A potvrdit, B zpět |
| pauza | Esc nebo P | | Start |
| trénink | F1 kapsle zásahů, F2 akce figuríny, F3 snímková data, R znovu na start | | |

Druhý hráč se přidá stiskem tlačítka na volném padu. Klávesy jdou přemapovat v Settings → Keys.
Podrobnosti: `docs/hra.md`.

## Sestavení ze zdrojů

Potřeba: macOS na Apple Silicon, Xcode s Metal Toolchain (`xcodebuild -downloadComponent MetalToolchain`),
Unreal Engine 5.9 z Launcheru na svazku, který nerozlišuje velikost písmen, Go 1.26 a clang++.
Jádro a jeho testy jdou i bez enginu (Linux, CI).

Vše se ovládá jedním nástrojem `Tools/bestia` (Go):

```
echo "engine: /cesta/k/UE_5.9" > Tools/bestia/local.yaml   # mimo git
go run ./Tools/bestia doctor                 # stroj, engine, Metal, běžící procesy enginu
go run ./Tools/bestia test                   # data, jádro (otisky), testy v enginu
go run ./Tools/bestia ue build               # editor
go run ./Tools/bestia ue assets              # import sítí, klipů, zvuků a textur
go run ./Tools/bestia ue levels              # mapy z kódu
go run ./Tools/bestia ue package --platform mac
go run ./Tools/bestia ue record --showcase --packaged   # záznam prohlídky hry
go run ./Tools/bestia release trailer        # trailer ze záznamu
go run ./Tools/bestia release package        # podpis ad hoc, smoke test, ZIP a sha256
```

Všechny příkazy vypíše `go run ./Tools/bestia`. Assety (sítě, klipy, zvuky, textury) leží mimo git.
V repu je jen jejich seznam s otisky (`Assets/MANIFEST.yaml`) a nástroje, které je vyrábějí (`Tools/pipeline`).
Soubory `.uasset` a `.umap` vznikají jen příkazem.

## Jak vznikla

Hru postavili agenti Claude (Opus 5.5) podle plánu `plans/BESTIARENA_PLAN.md` a rozhodnutí vlastníka
(`plans/ROZHODNUTI.md`). Pracovali po milnících od šedé hry z primitiv po prezentaci s kamerami a zvukem.
Role, předávky a soudci jsou popsané v `docs/WORKFLOW.md`. Všechno se generovalo na vlastních strojích, žádný
placený cloudový generátor ani obsah z Fabu:

- **Postavy:** koncept Qwen-Image, síť TRELLIS, rig UniRig, pak vlastní kostra a úprava v Blenderu bez okna.
- **Pohyb:** 83 klipů na postavu jako pózy psané textem (cesta C). Hlídá je měřicí brána a slepí soudci.
  Cesta A (herecké video Wan 2.2 → GVHMR) se změřila a prohrála (`docs/lab/pathA_vs_C.md`).
- **Arény:** textury z Qwen-Image. **Zvuk:** hudba ACE-Step, hlasatel Kokoro, efekty MOSS-SoundEffect.
- **Vyvážení:** turnaje tisíců zápasů v jádře bez enginu (`sim tourney`), meze v plánu, kap. 2.6.

Zdroje a licence každého modelu, nástroje, písma a zvuku: `docs/licence.md`.
Kontrola originality jmen a motivů vůči předloze: `docs/originalita.md`.

## Laboratorní deník

Projekt je zároveň laboratoř. Každý build, test, balíček, GPU úloha i běh agenta se zapíše jako řádek do
`docs/lab/runs.jsonl`: co, kdy, stroj, model a verze, doba, paměť, výsledek. Souhrn je v `docs/lab/summary.md`
(`go run ./Tools/bestia lab report`) a časy kroků v `docs/metrics.yaml`. Měření jsou v `docs/lab/`, například
srovnání dvou GPU strojů (`benchmark.md`) nebo cesty A a C. Výsledky ověřování jsou v `docs/overeni.md`.

## Licence

Kód je pod licencí MIT. Assety a hotová hra jsou pod CC BY-NC 4.0, tedy jen nekomerčně. Engine v balíčku má
licenci Epic Games (Unreal Engine EULA). Podrobnosti jsou v `LICENSE` a `docs/licence.md`.

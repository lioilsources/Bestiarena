# Rubrika: zpráva čerstvého hráče

`prompt_version: play-1`. Změna znění = nová verze. Vstup: balíček buildu, tabulka ovládání, doba hraní.
Výstup: jen JSON podle `playtest.schema.json`.

## Co hráč projde

1. Obrazovky: titul → výběr postavy → boj → výsledek → zpět; pauza.
2. Zápas proti počítači na každé obtížnosti, ukázka počítač proti počítači, trénink.
3. Každý řádek tabulky ovládání aspoň jednou.
4. Chování začátečníka: jedno tlačítko dokola, jen couvání, jen kryt. Vyhrává to? Zapiš.

## Kategorie chyb (`category`)

`crash` (pád, zatuhnutí) · `input` (vstup nereaguje nebo reaguje jinak než tabulka) · `rules` (zásah, kryt, hod,
kolo, KO se chová nelogicky) · `ai` (počítač jde porazit triviálně nebo je nehratelný) · `camera` · `animation`
(viditelná chyba pohybu) · `ui` (obrazovky, HUD, texty) · `perf` (trhání, dlouhé načítání) · `other`.

## Závažnost (`severity`)

- `blocker`: nejde dohrát zápas nebo projít obrazovky.
- `major`: hráč to uvidí v každém zápase nebo to kazí výsledek.
- `minor`: viditelné, ale hraní nekazí.

## Pravidla zprávy

- Jedna chyba = jedno pozorování, které jde zopakovat. Žádné domněnky o příčině.
- `repro_input` je cesta k uloženým vstupům, `shot` cesta ke snímku (obojí v `run/builds/<build>/playtest/`).
- Nejvýš 20 chyb, seřazeno blocker → major → minor.
- `fun` 1 až 5: jak moc chceš hrát další zápas, jedna věta proč.
- Při ověření opravy dostane nový hráč tytéž vstupy; výsledek každé chyby je `fixed`, `better` nebo `same`
  (pole `verify`, jen v ověřovací zprávě).

## Schéma výstupu

```json
{
  "rubric": "playtest",
  "prompt_version": "play-1",
  "judge": "claude-opus-5-5",
  "build": "b004",
  "minutes_played": 20,
  "matches": { "played": 6, "won": 2 },
  "fun": { "score": 3, "why": "Údery mají váhu, ale kamera při kroku do hloubky ztrácí soupeře." },
  "defects": [
    {
      "id": "b004-01",
      "category": "camera",
      "severity": "major",
      "title": "Kamera po kroku do hloubky ztratí soupeře",
      "steps": "Zápas proti lehké, dvakrát krok nahoru u hrany arény.",
      "expected": "Oba bojovníci v záběru.",
      "actual": "Soupeř mimo záběr asi 1 s.",
      "repro_input": "run/builds/b004/playtest/b004-01.input.json",
      "shot": "run/builds/b004/playtest/b004-01.png"
    }
  ],
  "verify": [ { "id": "b003-02", "result": "fixed" } ]
}
```

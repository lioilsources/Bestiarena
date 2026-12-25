# Rubrika: soudce animace

`prompt_version: anim-1`. Každá změna znění = nová verze a nová kalibrace (`docs/WORKFLOW.md`, kap. 5).
Platí pro model `vl` na SPARKu i pro soudce Claude. Vstup: arch 6 až 8 snímků jednoho klipu,
silueta zadání, jméno úderu, výška zásahu. Výstup: jen JSON podle `animation.schema.json`.

## Kritéria (0 až 10, celá čísla)

| Klíč | Otázka | 10 | 5 | 0 |
|---|---|---|---|---|
| `readability` | Pozná člověk přes místnost, co úder dělá a kam míří? | jasné z jednoho snímku | jasné až ze sledu | nečitelné |
| `silhouette_match` | Odpovídá snímek zásahu siluetě zadání? | tvar i úhly končetin | stejná myšlenka, jiný tvar | jiný úder |
| `anatomy` | Jsou klouby a proporce možné? | vše přirozené | drobné přetočení | zlomený loket, koleno, páteř |
| `contact` | Stojí chodidla (u bestie všechny nohy) na zemi a nesklouzávají? | pevný kontakt | lehký skluz | plave, propadá |
| `flow` | Je sled plynulý: nápřah, zásah, dojezd, návrat? | jasné fáze a váha | fáze splývají | trhá, skáče |
| `distinctness` | Liší se od běžných úderů téže postavy (podle jména a siluety)? | zcela jiný tvar | podobný jinému | kopie |

## Verdikt

- `overall` = zaokrouhlený průměr kritérií.
- `pass` = `overall >= 6` a žádné kritérium pod 4.
- Ke každému kritériu pod 6 patří `notes` s číslem snímku a jednou větou, co je vidět.
- `unsure: true`, když snímky nestačí k úsudku (zakrytá končetina, špatná kamera). Klip pak jde k druhému soudci.

## Schéma výstupu

```json
{
  "rubric": "animation",
  "prompt_version": "anim-1",
  "judge": "claude-opus-5-5 | qwen2.5-vl",
  "clip": "mia_st_lp",
  "build": "b004",
  "scores": { "readability": 7, "silhouette_match": 6, "anatomy": 8, "contact": 5, "flow": 7, "distinctness": 6 },
  "overall": 7,
  "pass": true,
  "unsure": false,
  "notes": [ { "criterion": "contact", "frame": 5, "text": "Pravé chodidlo sklouzne dopředu asi o délku chodidla." } ]
}
```

## Kalibrace

Sada 18 klipů se známou pravdou (`docs/rubric/calibration/`, každý s očekávaným `pass`). Soudce s verzí dotazu
je použitelný jako brána, když má aspoň 14 z 18 správně. Výsledek: řádek `judge calibrate` v `docs/lab/runs.jsonl`
s `model`, `prompt_version` a počtem správných.

# Výhrady Olina

Sem patří Olinovy výhrady k buildům, doslova a s časem. Stávají se zadáním příštího buildu
(`docs/WORKFLOW.md`, kap. 3, krok 6 a 7).

## Soubor a formát

Jeden soubor na den: `feedback/<RRRR-MM-DD>.md`. Zapisuje jen Integrátor, hned jak výhrada přijde.

```markdown
# 2026-12-28

## b004

- 14:32 „Mia kope moc pomalu, chci to svižnější.“
  → M4-7 (Jádro: startup mia.st_rk), handoff/M4-7-mia-rk-speed.md
- 14:35 „Kamera je moc blízko.“
  → M4-8 (Integrátor: vzdálenost kamery +15 %)
- 14:40 Pocit z hraní (STOP M2): 3 z 5.
```

## Pravidla

- **Doslova.** Olinova slova v uvozovkách, bez přeformulování a bez opravy. Výklad patří až za šipku.
- **S časem** (HH:MM, místní čas) a pod build, ke kterému se vztahuje.
- **Každá výhrada má šipku** na položku `plans/progress.yaml` a předávku, nebo `→ nic, protože …`.
- Hodnocení v bodech STOP (pocit 1 až 5, výběr vzhledu, výběr cesty pohybu) se zapisuje stejně.
- Rozhodnutí, které platí trvale, jde navíc do `plans/ROZHODNUTI.md`.
- Ověření opravy se zapíše do `docs/builds/b<NNN>.md` dalšího buildu, ne sem. Tento soubor se nepřepisuje.

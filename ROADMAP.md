# ROADMAP — Bestiarena

Původní 3D bojovka 1v1 v Unreal Engine 5.9 (C++), deterministické jádro `BestiaSim`, nástroje v Go (`bestia`)

Rozdíl mezi plánem a skutečným stavem k **1. 1. 2027**, ověřeno proti hlavní větvi repa. Co z repa ověřit nejde, je označené „neověřeno“.

## Stav

- Stav: aktivní (M0–M2, M4 hotové, M6 mimo podpis)
- Poslední commit 2027-01-01

## Zbývá

- [ ] M6-6: podpis Developer ID, notarizace a zveřejnění draftu vydání: čeká na Olina (`PROGRESS.md`, `docs/podpis.md`)
- [ ] M5a-4: soudce rubriky, bestie 6,86 místo 7 (mia 7,06 splněno) → další kolo ladění animací (`PROGRESS.md`)
- [ ] M5-1 plná šíře: zbývá jen M5a-4 (`PROGRESS.md`; M5 15 / 20 bodů)
- [ ] M3-1 linka assetů na jednom řezu (wip, M3 9 / 15 bodů) (`PROGRESS.md`)
- [ ] M3-5 cesta A: GVHMR na 6 videích, mesh bestie v klidové póze + UniRig, řádky do `runs.jsonl` (`handoff/M3-5-l40s-pathA.md`, `docs/pipeline.md`)
- [ ] Engine testy klipů a nových stavů (`FS_WALL`, `FS_CRUMPLE`, `FS_GUARDBREAK`), kamery `CI_POWER`/`CI_KO` (`handoff/M4-assets.md`, `handoff/M5-assets.md`; checkboxy neověřeny)
- [ ] Verze 1.1.0: nové postavy Ája (velký meč) a Quad (šest paží), etapy N0 až N7; N0 a N1 hotové, Ája je hratelná v šedém, další je N2 vzhled (`plans/NOVE_POSTAVY.md`)

## Údržba

Po milníku odškrtni hotové, doplň nové a oprav datum. Podrobnosti patří do plánů, tady je jen výtah.

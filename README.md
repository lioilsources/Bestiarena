# Bestiarena

Původní 3D bojovka jeden na jednoho v Unreal Engine 5.9. Boj počítá samostatné jádro v C++ (`Source/BestiaSim`)
s pevným krokem 60 Hz a celými čísly; Unreal kreslí, hraje zvuk a čte vstup. Plán: `plans/BESTIARENA_PLAN.md`.

Stav: milník M0 (kostra projektu). Postup: `PROGRESS.md`.

## Co je potřeba

- macOS na Apple Silicon, Xcode s Metal Toolchain (`xcodebuild -downloadComponent MetalToolchain`)
- Unreal Engine 5.9 z Launcheru na svazku, který nerozlišuje velikost písmen
- Go 1.26, clang++

Jádro a jeho testy jdou i bez enginu (Linux, CI).

## Jak spustit

```
echo "engine: /cesta/k/UE_5.9" > Tools/bestia/local.yaml   # mimo git
go run ./Tools/bestia doctor
go run ./Tools/bestia test                  # data, jádro, testy v enginu
go run ./Tools/bestia ue build              # editor
go run ./Tools/bestia ue levels             # mapy z kódu
go run ./Tools/bestia ue package --platform mac
```

Všechny příkazy: `go run ./Tools/bestia`.

## Licence a obsah

Kód, data i assety jsou vlastní. Nic od Epicu ani z Fabu se do repa necommituje.

# Podpis a notarizace balíčku pro Mac

Dnes má `Bestiarena.app` jen podpis ad hoc (`bestia release package`), takže ji macOS napoprvé zablokuje.
Aby šla otevřít dvojklikem po stažení, potřebuje podpis **Developer ID Application** a notarizaci u Applu.
Vše se dělá na MacBooku, kde se hra balí.

## 1. Certifikát Developer ID Application (vlastník účtu, jednou)

Vytvořit ho může jen Account Holder vývojářského účtu. Klíč vznikne v Klíčence MacBooku a z ní neodchází.

1. Xcode → Settings → Accounts → vybrat tým → **Manage Certificates…**
2. Tlačítko **+** → **Developer ID Application**.
3. Ověření, že je certifikát v Klíčence (vypíše řádek „Developer ID Application: …“):

```
security find-identity -v -p codesigning | grep "Developer ID Application"
```

Náhradní cesta bez Xcode: developer.apple.com → Certificates → + → Developer ID Application, CSR z Klíčenky
(Certificate Assistant → Request a Certificate From a Certificate Authority), stažený `.cer` otevřít dvojklikem.

## 2. Profil pro notarizaci (vlastník účtu, jednou)

Na account.apple.com → Sign-In and Security → **App-Specific Passwords** vytvořit heslo (např. „notary“).
Pak na MacBooku spustit a vyplnit dotazy (Apple ID, heslo pro aplikaci, Team ID):

```
xcrun notarytool store-credentials notary
```

Údaje se uloží do Klíčenky pod jménem profilu `notary`. Do repa ani do logů nic z toho nepatří.
Kontrola: `xcrun notarytool history --keychain-profile notary` vypíše (i prázdnou) historii místo chyby.

## 3. Podpis, notarizace a ZIP (Claude, po krocích 1 a 2)

Co udělá `bestia release package --sign` (rozšíření příkazu, dokud není, ručně v tomto pořadí):

1. Kopie aplikace do `Saved/Release`, bundle id `com.ol1n.bestiarena`, verze.
2. Podpis vnitřních knihoven a pak celé aplikace se zapnutým hardened runtime a časovým razítkem:
   `codesign --force --deep --options runtime --timestamp --entitlements <entitlements> --sign "Developer ID Application" Bestiarena.app`.
   Entitlements bez `get-task-allow`. Kdyby hra po podpisu nenaběhla, přidat
   `com.apple.security.cs.disable-library-validation` (Unreal načítá vlastní dylib) a zapsat výsledek do `docs/overeni.md`.
3. `codesign --verify --deep --strict` a smoke test balíčku.
4. ZIP přes `ditto -c -k --keepParent`, odeslání `xcrun notarytool submit <zip> --keychain-profile notary --wait`.
   Při stavu Invalid stáhnout důvod: `xcrun notarytool log <id> --keychain-profile notary`.
5. `xcrun stapler staple Bestiarena.app`, ZIP znovu (už s razítkem notarizace) a nový `.sha256`.
6. Kontrola Gatekeeperu: `spctl -a -vvv -t exec Bestiarena.app` hlásí `source=Notarized Developer ID`.
7. Výměna ZIPu a `.sha256` v draftu vydání (`gh release upload v1.0.0 … --clobber`), úprava README (oddíl o otevření nepodepsané aplikace).

## Kdo co dělá

| Krok | Kdo |
|---|---|
| Certifikát Developer ID Application | vlastník účtu (nový klíč) |
| Heslo pro aplikaci a `notarytool store-credentials` | vlastník účtu (přihlášení, 2FA) |
| Podpis, notarizace, staple, ZIP, výměna v draftu | Claude |
| Zveřejnění vydání | vlastník účtu rozhodne |

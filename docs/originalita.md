# Kontrola originality (M6, 27. 12. 2026)

Plán, kap. 0: z předlohy se bere jen žánrový seznam funkcí a výrobní metoda. Nepřebírá se název, postavy, arény,
motivy, názvy úderů, příběh, hudba ani vzhled. Předlohou je hra **Grinmoon** (Stefan 3D AI). Sloužila jen jako
zdroj metody. Její build se neotevíral ani nerozbaloval. Srovnání stojí jen na veřejných popisech.

## Co je o Grinmoonu veřejně známo

Zdroje: příspěvek autora na Patreonu („Grinmoon: a Fighting Game Made by Claude Opus …“), jeho profil a výsledky
vyhledávání z 27. 12. 2026. Stránka Patreonu vrací automatům 403, takže výčet je jen z úryvků ve vyhledávání.

| Oblast | Grinmoon |
|---|---|
| Název | Grinmoon |
| Postavy | Alice, Rabbit (králík), Hatter (kloboučník), Cat (kočka) |
| Motiv | Alenka v říši divů |
| Arény | tři, jména nejsou veřejně uvedená |
| Vzhled | 3D s tuší kreslenými obrysy (ink-line shader) |
| Ovládání | šipky pohyb, Q W E R útoky, mezerník kryt, F8 automat (dva boti) |
| Platforma | Windows, ZIP s `Grinmoon.exe` |
| Metoda | zadání a cílové obrázky od člověka, agenti Claude postaví zbytek, offline report u každého buildu |

## Seznam jmen a motivů Bestiareny

| Oblast | Naše jména (zdroj v repu) |
|---|---|
| Název hry | Bestiarena |
| Postavy | Mia, bojovnice v anime stylu, 1,70 m. Bestie, čtyřnohá bio-mimozemská bestie s krunýřem, rohy, chapadlovými pažemi a ocasem (`Data/fighters`, `plans/ROZHODNUTI.md` 2 a 8) |
| Arény | Quarantine Dome (karanténní hala pod žebrovanou skleněnou kopulí), Skyline Pad (přistávací plošina na střeše vymyšleného města za soumraku), Glowroot Court (zatopené nádvoří vymyšleného chrámu v džungli se svítícím mechem) (`Data/anim/arenas`) |
| Údery | jen kódy podle kontextu a končetiny: `st_lp`, `cr_rk`, `jp_lk`, `wu_rp`, `ch_lk`, `pw_rk`, `po_lp`, `throw`; Bestie navíc `maul`, `pounce`, `bite`, `headbutt` jako jména zvuků a úderu (`Data/moves`) |
| Hlasatel | Bestiarena!, Choose your fighter!, Versus!, Next challenger!, Final battle!, Get ready!, Round one/two/three!, Final round!, Fight!, K. O.!, Time!, Draw!, Perfect!, Mia wins!, Bestie wins!, Counter!, Launch!, Wall hit!, Clean hit!, Great!, Ladder complete! (`run/assets/audio/audio.json`) |
| Hlášky na obrazovce | COUNTER, LAUNCH, WALL HIT, CLEAN HIT, THROW BREAK, GUARD BREAK (`Data/anim/present.json`) |
| Hudba | skladby bez názvů, podle místa: title, dome, roof, grove, ending. Zadání: orchestr a elektronika, industriál, synthwave DnB, kmenové bubny, klavír (`gen_audio.py`) |
| Texty | konce žebříčku a hlášky vítězů (`Data/texts/endings.json`): karanténní hala, klec, strážci, město |
| Rozhraní | Ladder, Versus CPU, 2 Players, Training, Film, Demo (CPU vs CPU), Move list, Settings, Quit, PAUSE, SELECT ARENA, CLIP GALLERY, ENDING, ROUND n, n HITS, n WINS (`Source/BestiaGame/Private/Session/BestiaFlow.cpp`) |
| Vzhled | tři varianty arén (anime, PBR, low-poly), obrysové světlo (rim), vlečky končetin |
| Ovládání | W A S D, U I J K jako LR PR LN PN, L kryt nebo držet vzad, U+J hod; pad podle končetin |

## Srovnání

| Oblast | Shoda? | Poznámka |
|---|---|---|
| Název | ne | Bestiarena (bestie + aréna) proti Grinmoon. Žádný společný kořen. |
| Postavy | ne | Alenka, králík, kloboučník a kočka proti Mie a Bestii. Bestie není kočkovitá: krunýř, rohy, chapadlové paže, ocas. |
| Motiv | ne | Říše divů proti karanténě, laboratorní kleci a útěku bestie do města. Žádné motivy z Carrolla (čaj, hodinky, karty, úsměv, měsíc). |
| Arény | ne | Naše tři arény jsou původní. Grinmoon jména arén nezveřejnil. |
| Údery | ne | Máme jen technické kódy a obecná slovesa (maul, pounce, bite, headbutt). |
| Hlasatel a hlášky | ne | Round, Fight, K. O., Perfect, Counter a podobné jsou obecné hlášky žánru (Tekken, Street Fighter), ne prvek Grinmoonu. |
| Hudba | ne | Vlastní generované skladby bez názvů. |
| Vzhled | ne | Grinmoon má tuší kreslené obrysy, my anime, PBR a low-poly s obrysovým světlem. |
| Ovládání | ne | Q W E R a mezerník proti U I J K a L nebo držení vzad. Automat máme jako položku menu Demo, ne na F8. |
| Metoda | ano, záměrně | Agenti, zadání od člověka, report u buildu. Plán to výslovně dovoluje. |

## Výsledek

Kolize nenalezena, nic se neopravovalo. Jméno předlohy zůstává jen v plánu jako zdroj metody
(`plans/BESTIARENA_PLAN.md`, vstupy). V jménech, datech, hlasateli, hudbě ani rozhraní hry se nevyskytuje.
Kontrola v repu: `grep -i -E 'alice|rabbit|hatter|cheshire|wonderland|grin|moon'` nad soubory v gitu najde
plán a jedno slovo „moonlight“ v zadání noční textury arény Glowroot Court (`Tools/pipeline/gen_arena.py`).
Měsíční světlo v noční scéně je obecné osvětlení. Měsíc ve hře není motiv ani jméno, proto zůstává.

Zbytkové riziko: veřejný popis Grinmoonu je stručný (jména arén a úderů neznáme). Jestli autor zveřejní víc,
stačí doplnit tabulku výše a srovnat znovu.

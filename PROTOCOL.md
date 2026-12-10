# Kacsavadászat – Soros Kommunikációs Protokoll Specifikáció

Ez a dokumentum a **Beágyazott Linux és platformjai** házi feladat keretében megvalósított **EFM32 GiantGecko (STK3700)** mikrokontroller és a **Linux oldali C/C++ alkalmazás** közötti kétirányú soros kommunikációs protokollt rögzíti.

---

## 0. Architektúra és tervezési elvek

* **Szöveges (ASCII), sororientált protokoll:** Bináris keretezés helyett ember által is olvasható ASCII sorokat használunk. Ez kiküszöböli a bájtsorrend- (endianness) és struktúra-igazítási problémákat, valamint lehetővé teszi a firmware önálló, terminálprogrammal (pl. VS Code Serial Monitor, PuTTY, `picocom`) történő tesztelését.
* **Az EFM32 a játékállapot egyetlen hiteles forrása (*Single Source of Truth*):** A játékfizika, a 32 Hz-es időzítés, a kacsák véletlenszerű generálása és a találatvizsgálat a mikrokontrolleren fut. A Linux kliens kizárólag vezérlő- és konfigurációs parancsokat küld, illetve a kártyától kapott állapotot jeleníti meg.
* **Teljes állapot-pillanatkép (*snapshot*) küldése:** Minden lényeges változáskor egyetlen sorban elküldésre kerül a teljes játékállapot. Csomagvesztés vagy játék közbeni csatlakozás esetén a következő frissítés azonnal helyreállítja a konzisztens képernyőt.
* **Változásalapú (dirty-flag) küldés:** Az EFM32 csak akkor küld állapotfrissítést, ha a kijelző tartalma vagy a menüállapot ténylegesen megváltozott, így nyugalmi állapotban nem terheli feleslegesen a soros portot és a Linux oldali `poll()` eseményhurkot.

---

## 1. Fizikai réteg és soros port paraméterek

| Paraméter | Érték |
| :--- | :--- |
| **Interfész** | USB Virtual COM Port (Linux: jellemzően `/dev/ttyACM0` vagy `/dev/ttyUSB0`) |
| **Sebesség (Baud rate)** | `115200 bps` |
| **Keretformátum** | `8` adatbit, paritás nincs (`N`), `1` stopbit (`115200-8-N-1`) |
| **Folyamvezérlés** | Nincs (RTS/CTS és XON/XOFF kikapcsolva) |
| **Karakterkódolás** | 7 bites nyomtatható ASCII |
| **Sorlezáró karakter** | LF (`\n`, `0x0A`) – a fogadó oldal a CR (`\r`, `0x0D`) karaktereket csendben eldobja |
| **Maximális sorhossz** | `64 bájt` (a lezáró `\n` karakterrel együtt) |

**Megjegyzés a sebességhez:** 115200 bps sebességnél egy ~35 bájtos állapotüzenet átvitele kb. 3 ms-ot vesz igénybe, ami bőven belefér a 32 Hz-es (~31,25 ms-os) LCD képkockaidőbe. A fix 64 bájtos korlát lehetővé teszi a statikus RX puffer használatát a mikrokontrolleren dinamikus memóriafoglalás nélkül.

---

## 2. Üzenetformátum és szintaxis

* **Általános felépítés:** `<TÍPUS>[ <ARG1> <ARG2> ...]\n`
* **Elválasztó karakter:** Egyetlen szóköz (`0x20`).
* **Azonosítók:** Nagybetűs ASCII tokenek.
* **Hibavédelem:** Az USB CDC-ACM (VCOM) réteg hardveres CRC-16 hibavédelmet és újraküldést biztosít, ezért a protokoll nem alkalmaz külön ellenőrző összeget. Mindkét oldal szigorú szintaxis- és értéktartomány-ellenőrzést végez (pl. `sscanf` visszatérési értékének vizsgálata).

---

## 3. Parancsok: Linux → EFM32

| Parancs | Paraméterek | Jelentés |
| :--- | :--- | :--- |
| `L` | – | Vadász mozgatása 1 oszloppal balra (játékban), vagy nehézség léptetése (menüben) |
| `R` | – | Vadász mozgatása 1 oszloppal jobbra (játékban), vagy nehézség léptetése (menüben) |
| `P <col>` | `col`: `0..6` | Vadász közvetlen pozicionálása a megadott oszlopba |
| `F` | – | Lövés elsütése (`PB0` nyomógomb megfelelője; cooldown alatt villogtatja a lakat ikont) |
| `S` | – | Megerősítés / Indítás / Újraindítás (`PB1` nyomógomb megfelelője) |
| `C <diff> <max>` | `diff`: `1..5`<br>`max`: `1..99` | Nehézségi fokozat és a körben megjelenő kacsák maximális számának beállítása |
| `M` | – | Visszatérés a nehézségválasztó menübe (`MENU_SETDIFF`) |
| `Q` | – | Aktuális állapot azonnali lekérdezése (*Query*) |

### Nehézségi szintek kódolása (`Difficulty_t`)
Az EFM32 firmware-ben a nehézségi érték közvetlenül a kacsa élettartamának szorzójaként szerepel (`baseDuckLifetime * difficulty`), ezért a kódolás az alábbi:

| Érték (`diff`) | Fokozat neve | Relatív kacsa-élettartam |
| :---: | :--- | :--- |
| `1` | `EXTREME` | Legrövidebb (`1×`) |
| `2` | `HARD` | Rövid (`2×`) |
| `3` | `MEDIUM` | Közepes (`3×`) |
| `4` | `EASY` | Hosszú (`4×`) |
| `5` | `ROOKIE` | Leghosszabb (`5×`) |

*(A `max` paraméter felső korlátja azért `99`, mert az STK3700 felső numerikus kijelzője 2 számjegyen jeleníti meg a megjelent kacsák számát.)*

---

## 4. Állapotüzenetek és válaszok: EFM32 → Linux

### 4.1. Állapot-pillanatkép (`U` – Update)

Minden kijelzőfrissítéskor, menüváltáskor, illetve `Q` kérésre a mikrokontroller az alábbi sort küldi:

```text
U <menu> <diff> <hunter> <duckCol> <duckState> <duckVis> <shotCol> <shotPhase> <cooldown> <padlock> <spawned> <shot> <maxDucks>\n
```

| Mező | Tartomány | Jelentés / Megfeleltetés az EFM32 kódban |
| :--- | :---: | :--- |
| `menu` | `0..3` | `0` = `MENU_WELCOME`, `1` = `MENU_SETDIFF`, `2` = `MENU_INGAME`, `3` = `MENU_ENDGAME` |
| `diff` | `1..5` | Aktuális `Difficulty_t` (`1` = EXTREME … `5` = ROOKIE) |
| `hunter` | `0..6` | `hunterCol` – a vadász aktuális oszlopa |
| `duckCol` | `0..6` | `duckCol` – az aktuális kacsa oszlopa |
| `duckState` | `0..2` | `0` = `DUCK_HIDDEN`, `1` = `DUCK_ACTIVE`, `2` = `DUCK_BLINKING` |
| `duckVis` | `0..1` | `duckVisable` – a kacsa láthatósága (találat utáni villogáshoz) |
| `shotCol` | `0..6` | `shotCol` – a kilőtt lövedék oszlopa |
| `shotPhase` | `0..2` | `0` = `SHOT_IDLE`, `1` = `SHOT_LOWER`, `2` = `SHOT_UPPER` |
| `cooldown` | `0..8` | `cooldownSteps` – újratöltési kör állapota (`8` = lövésre kész) |
| `padlock` | `0..1` | `padlockVisable` – korai lövés figyelmeztető ikon állapota |
| `spawned` | `0..99` | `ducksSpawned` – eddig megjelent kacsák száma |
| `shot` | `0..99` | `ducksShot` – eltalált kacsák száma |
| `maxDucks` | `1..99` | A kör hossza (alapértelmezetten `25`) |

### 4.2. Nyugtázás és hibajelzés (`OK` / `ERR`)

A konfigurációs és állapotváltó parancsokra (`C`, `M`) a kártya explicit nyugtát, hibás parancs esetén pedig hibakódot küld:

* `OK <CMD>\n` – Sikeres feldolgozás (pl. `OK C\n`).
* `ERR UNKNOWN\n` – Ismeretlen parancstípus.
* `ERR BAD_ARG\n` – Hiányzó vagy tartományon kívüli paraméter.
* `ERR BAD_STATE\n` – A parancs az aktuális menüállapotban nem engedélyezett.
* `ERR OVERFLOW\n` – 64 bájtnál hosszabb sor érkezett `\n` nélkül.

*(A gyors játékvezérlő parancsokra – `L`, `R`, `P`, `F` – nem érkezik külön `OK`, mert a hatásuk azonnal megjelenik a következő `U ...` üzenetben.)*

---

## 5. Állapotgép-szabályok és bemeneti ütközések

### Állapotfüggő parancskezelés
* **`MENU_WELCOME (0)`:** `S` átléptet `MENU_SETDIFF`-be (leállítva a futószöveget és a banner villogást); `C` elmenti a beállításokat; `L`, `R`, `P`, `F` figyelmen kívül hagyva.
* **`MENU_SETDIFF (1)`:** `L` / `R` lépteti a nehézséget; `C` beállítja a nehézséget és a kacsaszámot; `S` elindítja a játékot (`MENU_INGAME`).
* **`MENU_INGAME (2)`:** `L`, `R`, `P`, `F` vezérli a vadászt és a lövést; `M` megszakítja a kört és visszatér `MENU_SETDIFF`-be; `C` hatására `ERR BAD_STATE` válasz érkezik.
* **`MENU_ENDGAME (3)`:** `S` vagy `M` visszatér `MENU_SETDIFF`-be; `C` beállítja a következő kör paramétereit. A Linux kliens a `menu == 2` → `menu == 3` átmenetkor menti el az eredményt a toplistafájlba.

### Bemeneti ütközések (STK3700 vs. Linux)
* **Utolsó esemény nyer (*Last-Write-Wins*):** Mivel az STK3700 érintőcsúszkája (`CAPLESENSE_getSliderPosition()`) elengedett állapotban `-1`-et ad vissza, a csúszka csak aktív érintéskor írja felül `hunterCol` értékét, így nem zavarja a Linuxos billentyűzetes irányítást.

---

## 6. Hibakezelés, szinkronizáció és peremesetek

1. **Töredezett és összetapadt csomagok (*Stream framing*):** A soros port adatfolyam jellegű, ezért a Linux oldali `read()` hívás visszaadhat fél sort vagy egyszerre több sort is. Mindkét oldal gyűjtőpufferben (*line buffer*) fűzi össze a beérkező bájtokat, és kizárólag `\n` érkezésekor dolgozza fel az összeállt sort.
2. **Indulási szinkronizáció:** A Linux kliens a port megnyitása után kiüríti a bemeneti puffert (`tcflush`), majd küld egy `Q\n` parancsot. Ha `1000 ms`-on belül nem érkezik érvényes `U ...` válasz, a program hibaüzenettel jelzi a kapcsolat hiányát.
3. **RX túlcsordulás:** Ha az EFM32 64 bájtnál hosszabb sort kap `\n` nélkül, a következő `\n`-ig eldobja a beérkező karaktereket, és `ERR OVERFLOW\n` üzenetet küld.
4. **Kapcsolat megszakadása:** A Linux oldali `poll()` ciklus figyeli a `POLLHUP` és `POLLERR` eseményeket is (pl. USB kábel kihúzása), és ezek bekövetkezésekor szabályosan lezárja a portot.

---

## 7. Példa kommunikációs forgatókönyv

```text
# 1. Linux kliens csatlakozik és lekérdezi az aktuális állapotot
Linux -> MCU: Q\n
MCU -> Linux: U 1 5 3 0 0 0 0 0 8 0 0 0 25\n

# 2. Linux beállítja a HARD (2) nehézséget és 15 kacsás kört, majd elindítja a játékot
Linux -> MCU: C 2 15\n
MCU -> Linux: OK C\n
MCU -> Linux: U 1 2 3 0 0 0 0 0 8 0 0 0 15\n
Linux -> MCU: S\n
MCU -> Linux: U 2 2 3 5 1 1 0 0 8 0 1 0 15\n

# 3. Játékos kétszer jobbra lép Linuxról (3 -> 4 -> 5), majd lő (találat az 5. oszlopban)
Linux -> MCU: R\n
MCU -> Linux: U 2 2 4 5 1 1 0 0 8 0 1 0 15\n
Linux -> MCU: R\n
MCU -> Linux: U 2 2 5 5 1 1 0 0 8 0 1 0 15\n
Linux -> MCU: F\n
MCU -> Linux: U 2 2 5 5 1 1 5 1 0 0 1 0 15\n
MCU -> Linux: U 2 2 5 5 1 1 5 2 1 0 1 0 15\n
MCU -> Linux: U 2 2 5 5 2 1 5 0 2 0 1 1 15\n
```
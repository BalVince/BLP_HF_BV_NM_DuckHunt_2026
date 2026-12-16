# Kacsavadászat (Duck Hunt) – STK3700 + Linux C kliens

A BME VIK **Beágyazottszoftver-fejlesztés (BSZF)** és **Beágyazott Linux és platformjai (BLP)** tárgyak keretében készült, kétirányú soros kommunikációval összekapcsolt **Kacsavadászat (Duck Hunt)** játék Silicon Labs STK3700 (EFM32 GiantGecko) fejlesztőkártyára és Linux terminál kliensre.

## Projekt áttekintése

Az STK3700 kártya 7 karakteres alsó alfanumerikus szegmens-LCD kijelzőjén véletlenszerű oszlopokban jelennek meg a kacsák (saját, SysTick-vezérelt `xorShift32` álvéletlen-generátorral), a felső numerikus kijelzőn látszik a megjelent és eltalált kacsák száma, a fegyver újratöltését pedig a 8 szegmenses körív és a korai lövésre figyelmeztető lakat ikon jelzi.

A játék **egyidejűleg és szabadon váltogatva irányítható** a fejlesztőkártyáról (kapacitív érintőcsúszka + hardveresen pergésmentesített, megszakításos `PB0`/`PB1` nyomógombok) és a Linux terminál kliensből is (*Last-Write-Wins* elv). A játéklogika egyetlen hiteles forrása (*Single Source of Truth*) az EFM32 mikrokontroller; a Linux alkalmazás külső UI-könyvtár (`ncurses`) nélkül, `poll()` eseményhurokkal, `termios2` soros port kezeléssel és ANSI terminálfelülettel valós időben tükrözi a játékteret, megjeleníti a statisztikákat, és automatikusan vezeti a rendezett eredménytáblát.

## Repozitórium felépítése

```text
.
├── PROTOCOL.md          # Kétirányú ASCII soros protokoll specifikáció (115200-8-N-1)
├── README.md            # Projekt áttekintés, fordítási és használati útmutató
├── docs/                # Feladatkiírás és dokumentációs anyagok
├── firmware/            # EFM32 GiantGecko (STK3700) Simplicity Studio projekt
│   ├── app.c / app.h            # Fő menü-állapotgép, csúszka, gomb IRQ, XORShift32
│   ├── display_engine.c / .h    # 32 Hz-es LCD renderelő (dirty-flag) és játékfizika
│   ├── serial_proto.c / .h      # 64 B statikus RX sorpuffer, parancsfeldolgozó, U/OK/ERR
│   └── vcom_uart.c / .h         # UART0 Loc1 (PE0/PE1, PF7 enable), 128 B RX IRQ gyűrűspuffer
├── software/            # Linux C kliens (GCC, GNU Make, POSIX/Linux API)
│   ├── Makefile                 # Fordítás (-std=gnu11 -Wall -Wextra -O2 -g) és takarítás
│   ├── game.h                   # Közös enumok, protokoll-konstansok, GameState_t, AppConfig_t
│   ├── config.c / .h            # Parancssori kapcsolók (getopt_long) és -h súgó
│   ├── serial.c / .h            # termios2/BOTHER, stream framing, Q -> U handshake
│   ├── scoreboard.c / .h        # scores.txt I/O, realloc tömb, qsort rendezés, statisztika
│   ├── ui.c / .h                # termios raw mód, ANSI képernyők, Esc/nyíl dekódolás
│   ├── main.c                   # poll() főciklus, sigaction(), syslog, állapot-szinkron
│   └── scores.txt               # Példa eredménytábla-fájl
└── img/                 # Működést bemutató képernyőképek
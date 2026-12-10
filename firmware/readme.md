# Beágyazottszoftver-fejlesztés házi felvadat 2026 - Kacsavadászat

Készítők:
- Balogh Vince
- Nagykáldi Marcell

# A játék leírása:

## Kacsa vadászat (érintőcsúszka + nyomógomb)

Írjátok meg az alábbi játékot az STK3700-as kártyára!

### A játék célja

A képernyőn véletlenszerűen megjelennek kacsák, amiket le kell tudni vadászni. A kacsák az alsó
(alfanumerikus) kijelzővalamelyik négy mezejének legfelsővízszintes szegmensében jelenhetnek meg
véletlenszerűen (lásd zöld jelölést), majd a nehézségi szinttől függőideig maradnak. A vadásznak (alsó
vízszintes szegmens) alájuk kell állnia és lelőni őket.
### A játék indítása

A játék elején lehessen állítani a nehézségi szintet (pl. a kapacitív csúszka segítségével pörgessetek egy
nehézségi szint számlálót, amit a program megjelenít a kijelzőn, majd PB1 megnyomására indul a játék).
### A játék menete

A vadász a kapacitív csúszka segítségévellegyen mozgatható és a PB0 megnyomására lő. A lövést (sárga
szegmens) jelenítsük meg. A találatot villogó kacsa szegmenssel jelezzétek. Összesen 25 kacsa levadászására
van lehetőség, utána vége van a játéknak. Az eddig megjelent illetve az eltalált kacsákat a felső(numerikus)
kijelzőn számoljátok (pl. az egyik oldali két digiten az egyik értéket, a másik oldali két digiten a másik
értéket jelenítsétek meg, középen a kettősponttal elválasztva).

# A program felépítése:

## A program alapja

A program alapja az LCD és touchslider mintaprojekt, amelyet tovább fejlesztettünk.

## Hozzáadott funkciók
- Futószöveget megjelenítő függvény, amely konfigurálható
- Alapvető gomb és led vezérlés
- - A gomb hardveresen pergésmentesített, így szoftverből nem kellett. Interrupt alapú lekezelés lett megvalósítva
- A játék logikához egy kijelző kijátszó függvény lett megírva, megkapja a játék logikája által küdött információkat és kijátsza az LCD-re
- Az alap elvárás mellet, más LCD szegmenseket is használtunk az interaktívabb élményért.
- Alap ciklikus menü rendszer. Mivel nincs túl sok funkció, ezért egy egyszerű switch-case szerkezettel lett megvalósítva
- Nehézség választása: 5 nehézségi fokozat közül lehet választani.
- A fegyverrel nem lehet egymás után sokszor lőni. Van egy kis várakozási idő.
- Saját random szám generátor implementálása, így nem kell terhelni a mikrovezérlőt a függvénykönyvtári túlméretezett random fügvényekkel. A kacsavadászatra egy egyszerű XORShift alapú számgenerátor is megfelelő, melyet a SysTick vezérel.
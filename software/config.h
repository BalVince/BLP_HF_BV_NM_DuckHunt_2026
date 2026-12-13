#ifndef CONFIG_H
#define CONFIG_H

#include "game.h"

/* Visszatérési értékek a parancssori feldolgozáshoz */
typedef enum {
    CONFIG_OK   = 0,  // Sikeres feldolgozás, indulhat a program 
    CONFIG_HELP = 1,  // -h kapcsoló miatt kiírtuk a súgót, tiszta kilépés 
    CONFIG_ERR  = -1  // Hibás paraméter, hibaüzenet kiírva 
} ConfigResult_t;

/* Kiírja a használati útmutatót a megadott programnévvel */
void Config_PrintUsage(const char *progName);

/* Alapértelmezések betöltése, majd argc/argv feldolgozása */
ConfigResult_t Config_ParseArgs(int argc, char *argv[], AppConfig_t *cfg);

#endif /* CONFIG_H */
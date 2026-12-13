#ifndef SCOREBOARD_H
#define SCOREBOARD_H

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SCORE_TIME_LEN  20U   /* "YYYY-MM-DD HH:MM:SS" + '\0' */

/* Egyetlen lejátszott kör rekordja */
typedef struct {
    char    timestamp[SCORE_TIME_LEN];
    char    player[MAX_USER_LEN];
    uint8_t difficulty;   /* 1 (EXTREME) .. 5 (ROOKIE) */
    uint8_t ducksShot;    /* Eltalált kacsák száma */
    uint8_t maxDucks;     /* Körben megjelent max kacsák száma */
    double  accuracy;     /* Találati arány százalékban (0.0 .. 100.0) */
} ScoreEntry_t;

/* Összesített játékstatisztikák a táblázat aljához */
typedef struct {
    size_t   totalGames;
    uint32_t totalShot;
    uint32_t totalMaxDucks;
    double   avgAccuracy;
    double   bestAccuracy;
} ScoreStats_t;

/* Dinamikusan bővülő eredménytábla konténer */
typedef struct {
    ScoreEntry_t *entries;
    size_t        count;
    size_t        capacity;
} ScoreBoard_t;

/* Inicializálás és memória felszabadítása */
void ScoreBoard_Init(ScoreBoard_t *sb);
void ScoreBoard_Free(ScoreBoard_t *sb);

/* Összes érvényes rekord betöltése szövegfájlból (nem létező fájl esetén üres marad) */
bool ScoreBoard_Load(ScoreBoard_t *sb, const char *filePath);

/* Új eredmény hozzáfűzése a fájlhoz ÉS hozzáadása a memóriabeli listához */
bool ScoreBoard_Append(ScoreBoard_t *sb,
                       const char *filePath,
                       const char *player,
                       uint8_t difficulty,
                       uint8_t ducksShot,
                       uint8_t maxDucks);

/* Rekordok rendezése: pontosság -> nehézség -> lelőtt kacsák -> dátum */
void ScoreBoard_Sort(ScoreBoard_t *sb);

/* Összesített statisztikák kiszámítása a betöltött rekordokból */
ScoreStats_t ScoreBoard_ComputeStats(const ScoreBoard_t *sb);

/* Strukturált, rendezett táblázat és statisztikák kiírása (maxRows = 0 -> összes) */
void ScoreBoard_PrintTable(const ScoreBoard_t *sb, size_t maxRows);

#endif /* SCOREBOARD_H */
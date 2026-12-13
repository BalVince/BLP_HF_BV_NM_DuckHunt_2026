/* A mikrokontrollerrel szinkronban lévő típusok */

#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>

/* Protokoll szerinti korlátok és alapértékek */
#define GAME_COLS          7U      /* Oszlopok száma: 0..6 */
#define GAME_MAX_COL       6U
#define GAME_DIFF_MIN      1U      /* 1 = EXTREME */
#define GAME_DIFF_MAX      5U      /* 5 = ROOKIE */
#define GAME_DUCKS_MIN     1U
#define GAME_DUCKS_MAX     99U
#define GAME_COOLDOWN_MAX  8U      /* 8 = lövésre kész */

#define DEFAULT_SERIAL_DEV "/dev/ttyACM0"
#define DEFAULT_BAUDRATE   115200U
#define DEFAULT_SCORE_FILE "scores.txt"
#define DEFAULT_MAX_DUCKS  25U

#define MAX_PATH_LEN       256U
#define MAX_USER_LEN       32U
#define MAX_STATUS_LEN     128U

/* Menüállapotok (EFM32 -> Linux 'U' üzenet 1. mezője) */
typedef enum {
    MENU_WELCOME = 0,
    MENU_SETDIFF = 1,
    MENU_INGAME  = 2,
    MENU_ENDGAME = 3
} MenuState_t;

/* Nehézségi szintek (a firmware-ben a kacsa élettartamának szorzója) */
typedef enum {
    DIFF_EXTREME = 1,
    DIFF_HARD    = 2,
    DIFF_MEDIUM  = 3,
    DIFF_EASY    = 4,
    DIFF_ROOKIE  = 5
} Difficulty_t;

/* Kacsa állapota */
typedef enum {
    DUCK_HIDDEN   = 0,
    DUCK_ACTIVE   = 1,
    DUCK_BLINKING = 2
} DuckState_t;

/* Lövedék animációs fázisa */
typedef enum {
    SHOT_IDLE  = 0,
    SHOT_LOWER = 1,
    SHOT_UPPER = 2
} ShotPhase_t;

/* A mikrokontrollertől kapott teljes játékállapot-pillanatkép */
typedef struct {
    MenuState_t  menuState;
    Difficulty_t difficulty;
    uint8_t      hunterCol;       /* 0..6 */
    uint8_t      duckCol;         /* 0..6 */
    DuckState_t  duckState;       /* 0..2 */
    bool         duckVisible;     /* 0..1 */
    uint8_t      shotCol;         /* 0..6 */
    ShotPhase_t  shotPhase;       /* 0..2 */
    uint8_t      cooldownSteps;   /* 0..8 */
    bool         padlockVisible;  /* 0..1 */
    uint8_t      ducksSpawned;    /* 0..99 */
    uint8_t      ducksShot;       /* 0..99 */
    uint8_t      maxDucks;        /* 1..99 */
    bool         valid;           /* Érkezett-e már érvényes U üzenet. */
} GameState_t;

/* Parancssorból / menüből konfigurálható futási beállítások */
typedef struct {
    char     serialDev[MAX_PATH_LEN];
    uint32_t baudRate;
    char     userName[MAX_USER_LEN];
    char     scoreFile[MAX_PATH_LEN];

    /* Opcionális induláskori játékbeállítások (-n és -m kapcsolók) Csak linux oldalon.*/
    bool     hasDifficulty;
    uint8_t  difficulty;
    bool     hasMaxDucks;
    uint8_t  maxDucks;
} AppConfig_t;

/* Segédfüggvény a nehézség szöveges nevéhez (UI-ban és toplistában is kell) */
static inline const char *difficulty_to_str(uint8_t diff)
{
    switch (diff) {
        case DIFF_EXTREME: return "EXTREME";
        case DIFF_HARD:    return "HARD";
        case DIFF_MEDIUM:  return "MEDIUM";
        case DIFF_EASY:    return "EASY";
        case DIFF_ROOKIE:  return "ROOKIE";
        default:           return "UNKNOWN";
    }
}

#endif /* GAME_H */
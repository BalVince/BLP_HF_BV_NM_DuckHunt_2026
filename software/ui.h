#ifndef UI_H
#define UI_H

#include "game.h"
#include "scoreboard.h"

#include <stdbool.h>
#include <stdint.h>

/* A Linux kliens aktuális képernyőnézete */
typedef enum {
    UI_VIEW_MENU = 0,     /* Főmenü */
    UI_VIEW_SETTINGS,     /* Interaktív játékparaméter-beállítás */
    UI_VIEW_SCOREBOARD,   /* Rendezett eredménytábla és statisztika */
    UI_VIEW_GAME,         /* Élő 7 oszlopos játékpálya */
    UI_VIEW_ENDGAME       /* Kör vége összegző képernyő */
} UiView_t;

/* Feldolgozott billentyűesemények típusa */
typedef enum {
    KEY_NONE = 0,         /* Nincs olvasásra kész billentyű */
    KEY_EOF,              /* STDIN lezárult */
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_ENTER,
    KEY_ESC,
    KEY_BACKSPACE,
    KEY_SPACE,
    KEY_CHAR              /* Nyomtatható ASCII karakter (értéke az UiInput_t.ch-ban) */
} UiKey_t;

typedef struct {
    UiKey_t key;
    char    ch;
} UiInput_t;

/* Ideiglenes szerkesztési állapot a Beállítások (Settings) menühöz */
typedef struct {
    uint8_t selectedRow;            /* 0 = Difficulty, 1 = Max Ducks, 2 = Player Name */
    uint8_t difficulty;             /* 1..5 */
    uint8_t maxDucks;               /* 1..99 */
    char    userName[MAX_USER_LEN];
} SettingsDraft_t;

/* Terminál átkapcsolása raw módba + alternatív képernyőpuffer, illetve visszaállítás */
bool UI_Init(void);
void UI_Cleanup(void);

/* Egy billentyűleütés (beleértve a nyíl-szekvenciákat) nem-blokkoló beolvasása */
UiInput_t UI_ReadKey(void);

/* Képernyők kirajzolása */
void UI_RenderMenu(const AppConfig_t *cfg,
                   const GameState_t *state,
                   const char *statusMsg);

void UI_RenderSettings(const SettingsDraft_t *draft,
                       const char *statusMsg);

void UI_RenderScoreboard(const ScoreBoard_t *sb,
                         const char *scoreFile);

void UI_RenderGame(const AppConfig_t *cfg,
                   const GameState_t *state,
                   const char *statusMsg);

void UI_RenderEndGame(const AppConfig_t *cfg,
                      const GameState_t *state,
                      bool scoreSaved,
                      const char *statusMsg);

#endif /* UI_H */
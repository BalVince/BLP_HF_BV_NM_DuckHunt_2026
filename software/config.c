#include "config.h"

#include <errno.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Biztonságos sztringmásolás garantált '\0' lezárással */
static void copy_str(char *dst, size_t dstSize, const char *src)
{
    if (dstSize == 0U) {
        return;
    }
    snprintf(dst, dstSize, "%s", (src != NULL) ? src : "");
}

/* Szigorú egész szám parszolás tartományellenőrzéssel (strtol) */
static bool parse_long_range(const char *str, long minVal, long maxVal, long *outVal)
{
    
    if (str == NULL || str[0] == '\0') {
        return false;
    }

    char *endPtr = NULL;
    errno = 0;
    long val = strtol(str, &endPtr, 10);

    if (errno != 0 || endPtr == str || *endPtr != '\0') {
        return false;
    }
    if (val < minVal || val > maxVal) {
        return false;
    }

    *outVal = val;
    return true;
}

/* Felhasználónév tisztítása: a toplista elválasztó karaktereit (';', '\n', '\r') kiszűrjük */
static void sanitize_username(char *name)
{
    for (size_t i = 0; name[i] != '\0'; i++) {
        if (name[i] == ';' || name[i] == '\n' || name[i] == '\r') {
            name[i] = '_';
        }
    }
}

void Config_PrintUsage(const char *progName)
{
    printf(
        "Duck Hunt - Linux Serial Client (EFM32 GiantGecko STK3700)\n"
        "\n"
        "Usage:\n"
        "  %s [options]\n"
        "\n"
        "Options:\n"
        "  -d, --device <path>      Serial port device (default: %s)\n"
        "  -s, --speed <bps>        Serial baud rate (default: %u)\n"
        "  -u, --user <name>        Player name for scoreboard (default: $USER)\n"
        "  -n, --diff <1..5>        Set initial difficulty level\n"
        "                           (1=EXTREME, 2=HARD, 3=MEDIUM, 4=EASY, 5=ROOKIE)\n"
        "  -m, --max-ducks <1..99>  Set maximum number of ducks per round\n"
        "  -f, --scores <file>      Scoreboard file path (default: %s)\n"
        "  -h, --help               Show this help message and exit\n"
        "\n"
        "Example:\n"
        "  %s -d /dev/ttyACM0 -u Vince -n 2 -m 20\n",
        progName,
        DEFAULT_SERIAL_DEV,
        DEFAULT_BAUDRATE,
        DEFAULT_SCORE_FILE,
        progName);
}

ConfigResult_t Config_ParseArgs(int argc, char *argv[], AppConfig_t *cfg)
{
    if (cfg == NULL) {
        return CONFIG_ERR;
    }

    /* 1. Alapértelmezett értékek beállítása */
    memset(cfg, 0, sizeof(*cfg));
    copy_str(cfg->serialDev, sizeof(cfg->serialDev), DEFAULT_SERIAL_DEV);
    cfg->baudRate = DEFAULT_BAUDRATE;
    copy_str(cfg->scoreFile, sizeof(cfg->scoreFile), DEFAULT_SCORE_FILE);

    /* Felhasználónév betöltése a Linux USER környezeti változójából */
    const char *envUser = getenv("USER");
    copy_str(cfg->userName, sizeof(cfg->userName),
             (envUser != NULL && envUser[0] != '\0') ? envUser : "Player");
    sanitize_username(cfg->userName);

    /* 2. Hosszú kapcsolók definíciója */
    static const struct option longOpts[] = {
        {"device",    required_argument, NULL, 'd'},
        {"speed",     required_argument, NULL, 's'},
        {"user",      required_argument, NULL, 'u'},
        {"diff",      required_argument, NULL, 'n'},
        {"max-ducks", required_argument, NULL, 'm'},
        {"scores",    required_argument, NULL, 'f'},
        {"help",      no_argument,       NULL, 'h'},
        {NULL,        0,                 NULL,  0 }
    };

    /* 3. Paraméterek feldolgozása */
    int opt;
    while ((opt = getopt_long(argc, argv, "d:s:u:n:m:f:h", longOpts, NULL)) != -1) {
        long parsedVal = 0;

        switch (opt) {
            case 'd':
                copy_str(cfg->serialDev, sizeof(cfg->serialDev), optarg);
                break;

            case 's':
                if (!parse_long_range(optarg, 300, 4000000, &parsedVal)) {
                    fprintf(stderr, "Error: invalid baud rate '%s'.\n", optarg);
                    return CONFIG_ERR;
                }
                cfg->baudRate = (uint32_t)parsedVal;
                break;

            case 'u':
                if (optarg[0] == '\0') {
                    fprintf(stderr, "Error: player name cannot be empty.\n");
                    return CONFIG_ERR;
                }
                copy_str(cfg->userName, sizeof(cfg->userName), optarg);
                sanitize_username(cfg->userName);
                break;

            case 'n':
                if (!parse_long_range(optarg, GAME_DIFF_MIN, GAME_DIFF_MAX, &parsedVal)) {
                    fprintf(stderr, "Error: difficulty must be between %u and %u (got '%s').\n",
                            GAME_DIFF_MIN, GAME_DIFF_MAX, optarg);
                    return CONFIG_ERR;
                }
                cfg->hasDifficulty = true;
                cfg->difficulty = (uint8_t)parsedVal;
                break;

            case 'm':
                if (!parse_long_range(optarg, GAME_DUCKS_MIN, GAME_DUCKS_MAX, &parsedVal)) {
                    fprintf(stderr, "Error: max ducks must be between %u and %u (got '%s').\n",
                            GAME_DUCKS_MIN, GAME_DUCKS_MAX, optarg);
                    return CONFIG_ERR;
                }
                cfg->hasMaxDucks = true;
                cfg->maxDucks = (uint8_t)parsedVal;
                break;

            case 'f':
                copy_str(cfg->scoreFile, sizeof(cfg->scoreFile), optarg);
                break;

            case 'h':
                Config_PrintUsage(argv[0]);
                return CONFIG_HELP;

            default: /* '?' ismeretlen kapcsoló vagy hiányzó argumentum */
                fprintf(stderr, "Use -h or --help for usage information.\n");
                return CONFIG_ERR;
        }
    }

    return CONFIG_OK;
}
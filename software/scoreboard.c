#include "scoreboard.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Dinamikus tömb bővítése és új elem beszúrása */
static bool sb_push(ScoreBoard_t *sb, const ScoreEntry_t *entry)
{
    if (sb->count >= sb->capacity) {
        size_t newCap = (sb->capacity == 0U) ? 16U : (sb->capacity * 2U);
        ScoreEntry_t *newMem = realloc(sb->entries, newCap * sizeof(*newMem));
        if (newMem == NULL) {
            return false;
        }
        sb->entries  = newMem;
        sb->capacity = newCap;
    }

    sb->entries[sb->count++] = *entry;
    return true;
}

/* Aktuális helyi idő formázása "YYYY-MM-DD HH:MM:SS" alakba */
static void format_current_time(char *buf, size_t bufSize)
{
    time_t now = time(NULL);
    struct tm localTm;

    if (localtime_r(&now, &localTm) != NULL) {
        strftime(buf, bufSize, "%Y-%m-%d %H:%M:%S", &localTm);
    } else {
        snprintf(buf, bufSize, "1970-01-01 00:00:00");
    }
}

/* Egyetlen CSV-szerű sor feldolgozása ScoreEntry_t struktúrába */
static bool parse_score_line(const char *line, ScoreEntry_t *out)
{
    if (line == NULL || out == NULL) {
        return false;
    }

    /* Üres sorok és '#' komment/fejléc sorok átugrása */
    if (line[0] == '\0' || line[0] == '\n' || line[0] == '\r' || line[0] == '#') {
        return false;
    }

    char ts[SCORE_TIME_LEN]  = {0};
    char name[MAX_USER_LEN]  = {0};
    unsigned int diff        = 0U;
    unsigned int shot        = 0U;
    unsigned int maxDucks    = 0U;

    /* %19[^;] és %31[^;] : maximum annyi nem-pontosvessző karakter, amennyi a pufferbe fér */
    int matched = sscanf(line,
                         "%19[^;];%31[^;];%u;%u;%u",
                         ts, name, &diff, &shot, &maxDucks);
    if (matched != 5) {
        return false;
    }

    /* Értéktartományok ellenőrzése (védi a táblázatot a sérült fájlbejegyzésektől) */
    if (diff < GAME_DIFF_MIN || diff > GAME_DIFF_MAX ||
        maxDucks < GAME_DUCKS_MIN || maxDucks > GAME_DUCKS_MAX ||
        shot > maxDucks) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    snprintf(out->timestamp, sizeof(out->timestamp), "%s", ts);
    snprintf(out->player, sizeof(out->player), "%s", name);
    out->difficulty = (uint8_t)diff;
    out->ducksShot  = (uint8_t)shot;
    out->maxDucks   = (uint8_t)maxDucks;
    out->accuracy   = (100.0 * (double)shot) / (double)maxDucks;
    return true;
}

/*
 * qsort összehasonlító függvény (csökkenő rangsorhoz):
 *   1. Magasabb találati arány (pontos egész keresztbeszorzással, kerekítési hiba nélkül)
 *   2. Nehezebb fokozat (kisebb diff szám, mert 1 = EXTREME, 5 = ROOKIE)
 *   3. Több eltalált kacsa
 *   4. Frissebb időbélyeg (lexikografikusan nagyobb ISO dátum)
 */
static int compare_entries(const void *lhs, const void *rhs)
{
    const ScoreEntry_t *a = (const ScoreEntry_t *)lhs;
    const ScoreEntry_t *b = (const ScoreEntry_t *)rhs;

    /* 1. Találati arány: a->shot / a->max vs b->shot / b->max */
    unsigned int accA = (unsigned int)a->ducksShot * (unsigned int)b->maxDucks;
    unsigned int accB = (unsigned int)b->ducksShot * (unsigned int)a->maxDucks;
    if (accA != accB) {
        return (accA > accB) ? -1 : 1;
    }

    /* 2. Nehézség: kisebb érték = nehezebb szint (EXTREME = 1 előrébb kerül) */
    if (a->difficulty != b->difficulty) {
        return (a->difficulty < b->difficulty) ? -1 : 1;
    }

    /* 3. Lelőtt kacsák száma (több kerül előre) */
    if (a->ducksShot != b->ducksShot) {
        return (a->ducksShot > b->ducksShot) ? -1 : 1;
    }

    /* 4. Legfrissebb kör előre */
    return strcmp(b->timestamp, a->timestamp);
}

void ScoreBoard_Init(ScoreBoard_t *sb)
{
    if (sb == NULL) {
        return;
    }
    sb->entries  = NULL;
    sb->count    = 0U;
    sb->capacity = 0U;
}

void ScoreBoard_Free(ScoreBoard_t *sb)
{
    if (sb == NULL) {
        return;
    }
    free(sb->entries);
    sb->entries  = NULL;
    sb->count    = 0U;
    sb->capacity = 0U;
}

bool ScoreBoard_Load(ScoreBoard_t *sb, const char *filePath)
{
    if (sb == NULL || filePath == NULL) {
        return false;
    }

    /* Korábbi betöltött adatok törlése, ha újratöltés történik */
    sb->count = 0U;

    FILE *fp = fopen(filePath, "r");
    if (fp == NULL) {
        /* Ha a fájl még nem létezik (első indítás), az nem hiba: üres táblával indulunk */
        if (errno == ENOENT) {
            return true;
        }
        return false;
    }

    char line[256];
    while (fgets(line, sizeof(line), fp) != NULL) {
        ScoreEntry_t entry;
        if (parse_score_line(line, &entry)) {
            if (!sb_push(sb, &entry)) {
                fclose(fp);
                return false;
            }
        }
    }

    fclose(fp);
    return true;
}

bool ScoreBoard_Append(ScoreBoard_t *sb,
                       const char *filePath,
                       const char *player,
                       uint8_t difficulty,
                       uint8_t ducksShot,
                       uint8_t maxDucks)
{
    if (sb == NULL || filePath == NULL || player == NULL || maxDucks == 0U) {
        return false;
    }

    /* Biztonsági korlát, ha a firmware valamiért többet jelentene a maxnál */
    if (ducksShot > maxDucks) {
        ducksShot = maxDucks;
    }

    ScoreEntry_t entry;
    memset(&entry, 0, sizeof(entry));
    format_current_time(entry.timestamp, sizeof(entry.timestamp));
    snprintf(entry.player, sizeof(entry.player), "%s", player);
    entry.difficulty = difficulty;
    entry.ducksShot  = ducksShot;
    entry.maxDucks   = maxDucks;
    entry.accuracy   = (100.0 * (double)ducksShot) / (double)maxDucks;

    /* Megnyitás hozzáfűzésre ("a"): ha nem létezik a fájl, automatikusan létrehozza */
    FILE *fp = fopen(filePath, "a");
    if (fp == NULL) {
        return false;
    }

    /* Ha teljesen új (0 bájtos) a fájl, írunk az elejére egy informatív fejlécet */
    if (ftell(fp) == 0L) {
        fprintf(fp, "# timestamp;player;difficulty;shot;max_ducks\n");
    }

    int written = fprintf(fp, "%s;%s;%u;%u;%u\n",
                          entry.timestamp,
                          entry.player,
                          (unsigned int)entry.difficulty,
                          (unsigned int)entry.ducksShot,
                          (unsigned int)entry.maxDucks);
    fflush(fp);
    fclose(fp);

    if (written < 0) {
        return false;
    }

    return sb_push(sb, &entry);
}

void ScoreBoard_Sort(ScoreBoard_t *sb)
{
    if (sb == NULL || sb->count < 2U) {
        return;
    }
    qsort(sb->entries, sb->count, sizeof(ScoreEntry_t), compare_entries);
}

ScoreStats_t ScoreBoard_ComputeStats(const ScoreBoard_t *sb)
{
    ScoreStats_t stats;
    memset(&stats, 0, sizeof(stats));

    if (sb == NULL || sb->count == 0U) {
        return stats;
    }

    double sumAcc = 0.0;
    for (size_t i = 0; i < sb->count; i++) {
        const ScoreEntry_t *e = &sb->entries[i];
        stats.totalShot     += e->ducksShot;
        stats.totalMaxDucks += e->maxDucks;
        sumAcc              += e->accuracy;
        if (e->accuracy > stats.bestAccuracy) {
            stats.bestAccuracy = e->accuracy;
        }
    }

    stats.totalGames  = sb->count;
    stats.avgAccuracy = sumAcc / (double)sb->count;
    return stats;
}

void ScoreBoard_PrintTable(const ScoreBoard_t *sb, size_t maxRows)
{
    if (sb == NULL || sb->count == 0U) {
        printf("  No scores recorded yet. Play a round to get on the board!\n");
        return;
    }

    size_t limit = (maxRows > 0U && maxRows < sb->count) ? maxRows : sb->count;

    printf("+------+------------------+----------+----------+----------+---------------------+\n");
    printf("| Rank | Player           | Diff     | Score    | Accuracy | Date                |\n");
    printf("+------+------------------+----------+----------+----------+---------------------+\n");

    for (size_t i = 0; i < limit; i++) {
        const ScoreEntry_t *e = &sb->entries[i];
        char scoreStr[16];
        snprintf(scoreStr, sizeof(scoreStr), "%2u / %-2u",
                 (unsigned int)e->ducksShot, (unsigned int)e->maxDucks);

        printf("| #%3zu | %-16.16s | %-8s | %-8s |  %5.1f%%  | %-19s |\n",
               i + 1U,
               e->player,
               difficulty_to_str(e->difficulty),
               scoreStr,
               e->accuracy,
               e->timestamp);
    }

    printf("+------+------------------+----------+----------+----------+---------------------+\n");

    if (limit < sb->count) {
        printf("  (Showing top %zu of %zu recorded rounds)\n", limit, sb->count);
    }

    ScoreStats_t st = ScoreBoard_ComputeStats(sb);
    printf("\n  Summary: %zu games | Total ducks hit: %u / %u | Avg accuracy: %.1f%% | Best: %.1f%%\n",
           st.totalGames,
           st.totalShot,
           st.totalMaxDucks,
           st.avgAccuracy,
           st.bestAccuracy);
}
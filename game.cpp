// ============================================================================
//  game.cpp  -  Rush Hour Game  (built on the Department of Computing template)
// ============================================================================
#include "util.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cctype>
#include <ctime>
#include <cmath>

const int GRID_N = 20, CELL = 40, BOARD_PX = GRID_N * CELL;
const int WIN_W = 1020, WIN_H = 840, OX = 10, OY = 10;
const int CELL_ROAD = 0, CELL_BUILDING = 1, CELL_TREE = 2, CELL_BOX = 3;
const int YELLOW_TAXI = 0, RED_TAXI = 1;
const int GAME_SECONDS = 180, WIN_SCORE = 100, HS_SIZE = 5;
const int MIN_WAITING = 3, MAX_WAITING = 5, NAME_MAX = 15;
const int TIMER_MS = 1000 / FPS, CAR_INTERVAL_MS = 350, AUTO_INTERVAL_MS = 140;

enum State { MENU, LEADERBOARD, TAXI_SELECT, NAME_ENTRY, PLAYING, GAME_OVER };
struct Car { int r, c, dr, dc; float cr, cg, cb; int lastOvertakeMs; };
struct Passenger { int r, c, destR, destC; };

State state = MENU;
int** grid = NULL; Car* cars = NULL; int carCount = 0, carCap = 0;
Passenger* waiting = NULL; int waitCount = 0; Passenger carried; bool hasPassenger = false;
int taxiR = 0, taxiC = 0, taxiColor = YELLOW_TAXI, score = 0, drops = 0, overtakes = 0;
bool autoMode = false, wonGame = false, madeLeaderboard = false;
char playerName[NAME_MAX + 2]; int nameLen = 0;
int gameStartMs = 0, lastCarMs = 0, lastAutoMs = 0;
char message[128] = ""; int messageUntilMs = 0;
char** hsNames = NULL; int* hsScores = NULL; int hsCount = 0;

int randInt(int lo, int hi) { return lo + rand() % (hi - lo + 1); }
int nowMs() { return glutGet(GLUT_ELAPSED_TIME); }
void setMessage(const char* fmt, ...) {
    va_list args; va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args); va_end(args);
    messageUntilMs = nowMs() + 2200;
}
void initHighScores() {
    hsNames = new char*[HS_SIZE]; hsScores = new int[HS_SIZE];
    for (int i = 0; i < HS_SIZE; i++) { hsNames[i] = new char[NAME_MAX + 2]; hsNames[i][0] = '\0'; hsScores[i] = 0; }
    hsCount = 0;
}
void freeHighScores() {
    if (hsNames) { for (int i = 0; i < HS_SIZE; i++) delete[] hsNames[i]; delete[] hsNames; hsNames = NULL; }
    delete[] hsScores; hsScores = NULL; hsCount = 0;
}
void sortHighScores() {
    for (int i = 0; i < hsCount - 1; i++)
        for (int j = 0; j < hsCount - 1 - i; j++)
            if (hsScores[j] < hsScores[j + 1]) {
                int ts = hsScores[j]; hsScores[j] = hsScores[j + 1]; hsScores[j + 1] = ts;
                char tmp[NAME_MAX + 2]; strcpy(tmp, hsNames[j]); strcpy(hsNames[j], hsNames[j + 1]); strcpy(hsNames[j + 1], tmp);
            }
}
void loadHighScores() {
    hsCount = 0; FILE* f = fopen("highscores.txt", "r"); if (!f) return;
    while (hsCount < HS_SIZE && fscanf(f, "%15s %d", hsNames[hsCount], &hsScores[hsCount]) == 2) hsCount++;
    fclose(f); sortHighScores();
}
void saveHighScores() {
    FILE* f = fopen("highscores.txt", "w"); if (!f) return;
    for (int i = 0; i < hsCount; i++) fprintf(f, "%s %d\n", hsNames[i], hsScores[i]);
    fclose(f);
}
bool updateHighScores(const char* name, int sc) {
    if (sc <= 0 || (hsCount == HS_SIZE && sc <= hsScores[HS_SIZE - 1])) return false;
    int pos = (hsCount < HS_SIZE) ? hsCount : HS_SIZE - 1;
    strcpy(hsNames[pos], name); hsScores[pos] = sc;
    if (hsCount < HS_SIZE) hsCount++;
    sortHighScores(); saveHighScores(); return true;
}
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
}void allocBoard() {
    if (grid) return;
    grid = new int*[GRID_N];
    for (int i = 0; i < GRID_N; i++) grid[i] = new int[GRID_N];
}
void freeAll() {
    if (grid) { for (int i = 0; i < GRID_N; i++) delete[] grid[i]; delete[] grid; grid = NULL; }
    delete[] cars; cars = NULL; carCount = carCap = 0;
    delete[] waiting; waiting = NULL; waitCount = 0;
}
int carAt(int r, int c) { for (int i = 0; i < carCount; i++) if (cars[i].r == r && cars[i].c == c) return i; return -1; }
int passengerAt(int r, int c) { for (int i = 0; i < waitCount; i++) if (waiting[i].r == r && waiting[i].c == c) return i; return -1; }
bool inBounds(int r, int c) { return r >= 0 && r < GRID_N && c >= 0 && c < GRID_N; }
bool roadsConnected() {
    int total = 0;
    for (int r = 0; r < GRID_N; r++) for (int c = 0; c < GRID_N; c++) if (grid[r][c] == CELL_ROAD) total++;
    bool* seen = new bool[GRID_N * GRID_N]; int* stack = new int[GRID_N * GRID_N];
    for (int i = 0; i < GRID_N * GRID_N; i++) seen[i] = false;
    int top = 0, reached = 0, start = taxiR * GRID_N + taxiC, DR[4] = {-1,1,0,0}, DC[4] = {0,0,-1,1};
    seen[start] = true; stack[top++] = start;
    while (top > 0) {
        int cur = stack[--top]; reached++;
        for (int d = 0; d < 4; d++) {
            int nr = cur / GRID_N + DR[d], nc = cur % GRID_N + DC[d], ni = nr * GRID_N + nc;
            if (inBounds(nr, nc) && grid[nr][nc] == CELL_ROAD && !seen[ni]) { seen[ni] = true; stack[top++] = ni; }
        }
    }
    delete[] seen; delete[] stack; return reached == total;
}
void generateBoard() {
    allocBoard(); taxiR = taxiC = 0;
    for (int r = 0; r < GRID_N; r++) for (int c = 0; c < GRID_N; c++) grid[r][c] = CELL_ROAD;
    int target = GRID_N * GRID_N * 35 / 100, placed = 0;
    for (int attempts = 0; placed < target && attempts < 6000; attempts++) {
        int r = randInt(0, GRID_N - 1), c = randInt(0, GRID_N - 1), len = randInt(2, 5), n = 0;
        bool h = rand() % 2 == 0;
        if (placed + len > target) len = target - placed;
        int* cr = new int[len]; int* cc = new int[len];
        for (int k = 0; k < len; k++) {
            int rr = r + (h ? 0 : k), cc2 = c + (h ? k : 0);
            if (!inBounds(rr, cc2) || grid[rr][cc2] != CELL_ROAD || (rr == 0 && cc2 == 0)) break;
            grid[rr][cc2] = CELL_BUILDING; cr[n] = rr; cc[n] = cc2; n++;
        }
        if (n > 0 && !roadsConnected()) { for (int k = 0; k < n; k++) grid[cr[k]][cc[k]] = CELL_ROAD; n = 0; }
        placed += n; delete[] cr; delete[] cc;
    }
    for (int tries = 0; placed < target && tries < 20000; tries++) {
        int r = randInt(0, GRID_N - 1), c = randInt(0, GRID_N - 1);
        if (grid[r][c] != CELL_ROAD || (r == 0 && c == 0)) continue;
        grid[r][c] = CELL_BUILDING;
        if (!roadsConnected()) grid[r][c] = CELL_ROAD; else placed++;
    }
}bool isCellFree(int r, int c) {
    if (!inBounds(r, c) || grid[r][c] != CELL_ROAD || (r == taxiR && c == taxiC)) return false;
    if (carAt(r, c) >= 0 || passengerAt(r, c) >= 0) return false;
    return !(hasPassenger && carried.destR == r && carried.destC == c);
}
bool placeObstacle() {
    for (int tries = 0; tries < 300; tries++) {
        int r = randInt(0, GRID_N - 1), c = randInt(0, GRID_N - 1);
        if (!isCellFree(r, c)) continue;
        grid[r][c] = (rand() % 2 == 0) ? CELL_TREE : CELL_BOX;
        if (roadsConnected()) return true;
        grid[r][c] = CELL_ROAD;
    }
    return false;
}
bool spawnPassenger() {
    if (waitCount >= MAX_WAITING) return false;
    for (int tries = 0; tries < 500; tries++) {
        int r = randInt(0, GRID_N - 1), c = randInt(0, GRID_N - 1);
        if (!isCellFree(r, c)) continue;
        waiting[waitCount++] = {r, c, -1, -1}; return true;
    }
    return false;
}
void addCar() {
    if (carCount == carCap) {
        int newCap = (carCap == 0) ? 8 : carCap * 2;
        Car* bigger = new Car[newCap];
        for (int i = 0; i < carCount; i++) bigger[i] = cars[i];
        delete[] cars; cars = bigger; carCap = newCap;
    }
    static const float palette[6][3] = {{0.2f,0.4f,0.9f},{0.4f,0.7f,0.2f},{0.4f,0.8f,0.8f},{0.6f,0.3f,0.8f},{0.5f,0.5f,0.55f},{0.1f,0.6f,0.45f}};
    int DR[4] = {-1,1,0,0}, DC[4] = {0,0,-1,1};
    for (int tries = 0; tries < 500; tries++) {
        int r = randInt(0, GRID_N - 1), c = randInt(0, GRID_N - 1);
        if (!isCellFree(r, c) || abs(r - taxiR) + abs(c - taxiC) < 5) continue;
        int d = rand() % 4, p = rand() % 6;
        cars[carCount++] = {r, c, DR[d], DC[d], palette[p][0], palette[p][1], palette[p][2], -100000};
        return;
    }
}
void pickDestination(const Passenger& p, int* outR, int* outC) {
    for (int tries = 0; tries < 1000; tries++) {
        int r = randInt(0, GRID_N - 1), c = randInt(0, GRID_N - 1);
        if (grid[r][c] == CELL_ROAD && (r != p.r || c != p.c) && (r != taxiR || c != taxiC) && passengerAt(r, c) < 0) {
            *outR = r; *outC = c; return;
        }
    }
    *outR = *outC = 0;
}
void startGame() {
    freeAll(); generateBoard();
    waiting = new Passenger[MAX_WAITING]; waitCount = 0; hasPassenger = false;
    score = drops = overtakes = 0; autoMode = wonGame = madeLeaderboard = false; message[0] = '\0';
    for (int i = 0; i < 9; i++) placeObstacle();
    for (int i = 0; i < 4; i++) addCar();
    int n = randInt(MIN_WAITING, MAX_WAITING);
    for (int i = 0; i < n; i++) spawnPassenger();
    gameStartMs = lastCarMs = lastAutoMs = nowMs(); state = PLAYING;
}
void endGame() { wonGame = (score >= WIN_SCORE); madeLeaderboard = updateHighScores(playerName, score); autoMode = false; state = GAME_OVER; }
int secondsLeft() { int left = GAME_SECONDS - (nowMs() - gameStartMs) / 1000; return left < 0 ? 0 : left; }
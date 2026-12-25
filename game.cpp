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
int obstaclePenalty() { return (taxiColor == RED_TAXI) ? 2 : 4; }
int carPenalty()      { return (taxiColor == RED_TAXI) ? 3 : 2; }
void tryMoveTaxi(int dr, int dc) {
    if (state != PLAYING) return;
    int nr = taxiR + dr, nc = taxiC + dc;
    if (!inBounds(nr, nc) || grid[nr][nc] == CELL_BUILDING) return;
    if (grid[nr][nc] == CELL_TREE || grid[nr][nc] == CELL_BOX) {
        int p = obstaclePenalty(); score -= p;
        setMessage("Crashed into %s!  -%d", grid[nr][nc] == CELL_TREE ? "a tree" : "a box", p); return;
    }
    if (carAt(nr, nc) >= 0) { int p = carPenalty(); score -= p; setMessage("Hit another car!  -%d", p); return; }
    if (passengerAt(nr, nc) >= 0) { score -= 5; setMessage("You hit a person!  -5"); return; }
    int now = nowMs();
    for (int i = 0; i < carCount; i++) {
        bool beside = (cars[i].r == taxiR + dc && cars[i].c == taxiC + dr) || (cars[i].r == taxiR - dc && cars[i].c == taxiC - dr);
        if (beside && now - cars[i].lastOvertakeMs > 2500) { cars[i].lastOvertakeMs = now; score += 1; overtakes++; setMessage("Overtake!  +1"); }
    }
    taxiR = nr; taxiC = nc;
}
void doPickDrop() {
    if (state != PLAYING) return;
    if (hasPassenger) {
        if (taxiR == carried.destR && taxiC == carried.destC) {
            hasPassenger = false; score += 10; drops++; setMessage("Passenger delivered!  +10");
            if (waitCount < MAX_WAITING && rand() % 2 == 0) spawnPassenger();
            while (waitCount < MIN_WAITING) spawnPassenger();
            if (drops % 2 == 0) { addCar(); placeObstacle(); setMessage("Delivered!  +10   (more traffic!)"); }
        } else setMessage("This is not the destination!");
        return;
    }
    int DR[4] = {-1,1,0,0}, DC[4] = {0,0,-1,1};
    for (int d = 0; d < 4; d++) {
        int idx = passengerAt(taxiR + DR[d], taxiC + DC[d]);
        if (idx >= 0) {
            carried = waiting[idx]; waiting[idx] = waiting[--waitCount];
            pickDestination(carried, &carried.destR, &carried.destC); hasPassenger = true;
            while (waitCount < MIN_WAITING) spawnPassenger();
            setMessage("Passenger picked up - follow the green square!"); return;
        }
    }
    setMessage("No passenger next to the taxi");
}
void moveCars() {
    int DR[4] = {-1,1,0,0}, DC[4] = {0,0,-1,1};
    for (int i = 0; i < carCount; i++) {
        bool keep = (cars[i].dr || cars[i].dc) && rand() % 10 < 7;
        for (int tries = 0; tries < 5; tries++) {
            int d = rand() % 4, dr = (keep && tries == 0) ? cars[i].dr : DR[d], dc = (keep && tries == 0) ? cars[i].dc : DC[d];
            int nr = cars[i].r + dr, nc = cars[i].c + dc;
            if (!inBounds(nr, nc) || grid[nr][nc] != CELL_ROAD || carAt(nr, nc) >= 0 || passengerAt(nr, nc) >= 0 || (nr == taxiR && nc == taxiC)) continue;
            cars[i].r = nr; cars[i].c = nc; cars[i].dr = dr; cars[i].dc = dc; break;
        }
    }
}bool cellPassable(int r, int c) { return inBounds(r, c) && grid[r][c] == CELL_ROAD && carAt(r, c) < 0 && passengerAt(r, c) < 0; }
bool goalNextToPassenger(int r, int c) {
    int DR[4] = {-1,1,0,0}, DC[4] = {0,0,-1,1};
    for (int d = 0; d < 4; d++) if (passengerAt(r + DR[d], c + DC[d]) >= 0) return true;
    return false;
}
bool goalDestination(int r, int c) { return hasPassenger && r == carried.destR && c == carried.destC; }
int bfsFirstStep(bool (*goal)(int, int), int* sdr, int* sdc) {
    if (goal(taxiR, taxiC)) return 1;
    int* parent = new int[GRID_N * GRID_N]; int* queue = new int[GRID_N * GRID_N];
    for (int i = 0; i < GRID_N * GRID_N; i++) parent[i] = -2;
    int head = 0, tail = 0, start = taxiR * GRID_N + taxiC, found = -1, DR[4] = {-1,1,0,0}, DC[4] = {0,0,-1,1};
    parent[start] = -1; queue[tail++] = start;
    while (head < tail && found < 0) {
        int cur = queue[head++];
        for (int d = 0; d < 4; d++) {
            int nr = cur / GRID_N + DR[d], nc = cur % GRID_N + DC[d], ni = nr * GRID_N + nc;
            if (!cellPassable(nr, nc) || parent[ni] != -2) continue;
            parent[ni] = cur;
            if (goal(nr, nc)) { found = ni; break; }
            queue[tail++] = ni;
        }
    }
    int result = 0;
    if (found >= 0) {
        int cur = found; while (parent[cur] != start) cur = parent[cur];
        *sdr = cur / GRID_N - taxiR; *sdc = cur % GRID_N - taxiC; result = 2;
    }
    delete[] parent; delete[] queue; return result;
}
void autoStep() {
    int dr = 0, dc = 0, res = hasPassenger ? bfsFirstStep(goalDestination, &dr, &dc) : bfsFirstStep(goalNextToPassenger, &dr, &dc);
    if (res == 1) doPickDrop(); else if (res == 2) tryMoveTaxi(dr, dc);
}float cellX(int c) { return OX + c * CELL; }
float cellY(int r) { return OY + (GRID_N - 1 - r) * CELL; }
void setColor(float r, float g, float b, float a = 1.0f) { glColor4f(r, g, b, a); }
void fillRect(float x, float y, float w, float h) { glBegin(GL_QUADS); glVertex2f(x,y); glVertex2f(x+w,y); glVertex2f(x+w,y+h); glVertex2f(x,y+h); glEnd(); }
void outlineRect(float x, float y, float w, float h) { glBegin(GL_LINE_LOOP); glVertex2f(x,y); glVertex2f(x+w,y); glVertex2f(x+w,y+h); glVertex2f(x,y+h); glEnd(); }
void fillCircle(float cx, float cy, float rad) {
    glBegin(GL_TRIANGLE_FAN); glVertex2f(cx, cy);
    for (int i = 0; i <= 24; i++) { float a = i * 2.0f * 3.14159265f / 24.0f; glVertex2f(cx + cosf(a) * rad, cy + sinf(a) * rad); }
    glEnd();
}
void drawLine(float x1, float y1, float x2, float y2) { glBegin(GL_LINES); glVertex2f(x1,y1); glVertex2f(x2,y2); glEnd(); }
void drawText(float x, float y, const char* s, void* font = GLUT_BITMAP_HELVETICA_18) { glRasterPos2f(x,y); for (const char* p = s; *p; p++) glutBitmapCharacter(font,*p); }
void drawTextCentered(float y, const char* s, void* font = GLUT_BITMAP_HELVETICA_18) { drawText((WIN_W - glutBitmapLength(font, (const unsigned char*)s)) / 2.0f, y, s, font); }
void drawCarAt(float x, float y, float r, float g, float b, bool taxiSign) {
    setColor(r,g,b); fillRect(x+4,y+10,32,17); setColor(r*0.8f,g*0.8f,b*0.8f); fillRect(x+10,y+27,20,8);
    setColor(0.75f,0.9f,1.0f); fillRect(x+12,y+28,7,5); fillRect(x+21,y+28,7,5);
    setColor(1.0f,1.0f,0.8f); fillRect(x+33,y+16,3,5);
    if (taxiSign) { setColor(1,1,1); fillRect(x+15,y+35,10,3); setColor(0,0,0); outlineRect(x+15,y+35,10,3); }
    setColor(0.05f,0.05f,0.05f); fillCircle(x+12,y+10,5); fillCircle(x+28,y+10,5);
    setColor(0.7f,0.7f,0.7f); fillCircle(x+12,y+10,2); fillCircle(x+28,y+10,2);
}
void drawPerson(float x, float y) {
    glLineWidth(2.5f); setColor(0.05f,0.05f,0.05f); fillCircle(x+20,y+31,5);
    drawLine(x+20,y+26,x+20,y+14); drawLine(x+11,y+22,x+29,y+22); drawLine(x+20,y+14,x+13,y+5); drawLine(x+20,y+14,x+27,y+5); glLineWidth(1.0f);
}
void drawTree(float x, float y) { setColor(0.45f,0.25f,0.1f); fillRect(x+17,y+4,6,15); setColor(0.1f,0.5f,0.15f); fillCircle(x+20,y+26,12); setColor(0.2f,0.65f,0.25f); fillCircle(x+16,y+29,6); }
void drawBox(float x, float y) { setColor(0.96f,0.72f,0.42f); fillRect(x+6,y+6,28,28); setColor(0.6f,0.38f,0.15f); outlineRect(x+6,y+6,28,28); drawLine(x+6,y+20,x+34,y+20); drawLine(x+20,y+6,x+20,y+34); }
void drawBoard() {
    for (int r = 0; r < GRID_N; r++) for (int c = 0; c < GRID_N; c++) {
        float x = cellX(c), y = cellY(r);
        if (grid[r][c] == CELL_BUILDING) {
            setColor(0.04f,0.04f,0.07f); fillRect(x,y,CELL,CELL); setColor(0.22f,0.26f,0.36f);
            for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) fillRect(x+6+i*16,y+6+j*16,9,9);
        } else { setColor(1,1,1); fillRect(x,y,CELL,CELL); setColor(0.78f,0.78f,0.78f); outlineRect(x,y,CELL,CELL); }
    }
    if (hasPassenger) {
        float x = cellX(carried.destC), y = cellY(carried.destR);
        setColor(0.2f,0.85f,0.3f); fillRect(x+1,y+1,CELL-2,CELL-2); setColor(0,0.45f,0.1f); glLineWidth(3.0f); outlineRect(x+3,y+3,CELL-6,CELL-6); glLineWidth(1.0f); drawText(x+14,y+13,"D");
    }
    for (int r = 0; r < GRID_N; r++) for (int c = 0; c < GRID_N; c++) {
        if (grid[r][c] == CELL_TREE) drawTree(cellX(c), cellY(r)); else if (grid[r][c] == CELL_BOX) drawBox(cellX(c), cellY(r));
    }
    for (int i = 0; i < waitCount; i++) drawPerson(cellX(waiting[i].c), cellY(waiting[i].r));
    for (int i = 0; i < carCount; i++) drawCarAt(cellX(cars[i].c), cellY(cars[i].r), cars[i].cr, cars[i].cg, cars[i].cb, false);
    float tx = cellX(taxiC), ty = cellY(taxiR);
    if (taxiColor == YELLOW_TAXI) drawCarAt(tx,ty,1.0f,0.85f,0.1f,true); else drawCarAt(tx,ty,0.9f,0.1f,0.1f,true);
    if (hasPassenger) { setColor(0.1f,0.8f,0.2f); fillCircle(tx+20,ty+33,4); }
}
void drawHUD() {
    setColor(0.09f,0.11f,0.2f); fillRect(OX+BOARD_PX+10,OY,WIN_W-(OX+BOARD_PX+10)-10,BOARD_PX);
    float px = OX + BOARD_PX + 25; char buf[160]; int secs = secondsLeft();
    setColor(1.0f,0.85f,0.1f); drawText(px,790,"RUSH HOUR",GLUT_BITMAP_TIMES_ROMAN_24);
    setColor(0.75f,0.75f,0.85f); drawText(px,735,"Player",GLUT_BITMAP_HELVETICA_12); setColor(1,1,1); drawText(px,713,playerName);
    setColor(0.75f,0.75f,0.85f); drawText(px,665,"Score",GLUT_BITMAP_HELVETICA_12); snprintf(buf,sizeof(buf),"%d",score); drawText(px,635,buf,GLUT_BITMAP_TIMES_ROMAN_24);
    setColor(0.75f,0.75f,0.85f); drawText(px,585,"Time left",GLUT_BITMAP_HELVETICA_12); setColor(secs<=20?1.0f:0.7f,secs<=20?0.4f:1.0f,secs<=20?0.4f:0.7f);
    snprintf(buf,sizeof(buf),"%d:%02d",secs/60,secs%60); drawText(px,555,buf,GLUT_BITMAP_TIMES_ROMAN_24);
    setColor(1,1,1);
    snprintf(buf,sizeof(buf),"Delivered: %d",drops); drawText(px,500,buf);
    snprintf(buf,sizeof(buf),"Taxi: %s",taxiColor==YELLOW_TAXI?"Yellow":"Red"); drawText(px,465,buf);
    snprintf(buf,sizeof(buf),"Cars: %d",carCount); drawText(px,430,buf);
    snprintf(buf,sizeof(buf),"Waiting: %d",waitCount); drawText(px,395,buf);
    setColor(autoMode?0.5f:0.7f,autoMode?1.0f:0.7f,autoMode?0.5f:0.7f); snprintf(buf,sizeof(buf),"AUTO: %s",autoMode?"ON":"OFF"); drawText(px,345,buf);
    setColor(0.75f,0.75f,0.85f);
    drawText(px,150,"Arrows : drive",GLUT_BITMAP_HELVETICA_12); drawText(px,130,"Space  : pick / drop",GLUT_BITMAP_HELVETICA_12);
    drawText(px,110,"A      : auto mode",GLUT_BITMAP_HELVETICA_12); drawText(px,90,"Esc    : end game",GLUT_BITMAP_HELVETICA_12);
    if (nowMs() < messageUntilMs) { setColor(1.0f,0.9f,0.4f); drawText(OX,816,message); }
    else if (score >= WIN_SCORE) { setColor(0.5f,1.0f,0.5f); drawText(OX,816,"Target reached! Keep scoring for the leaderboard."); }
}void drawMenuBackdrop() {
    setColor(0.12f,0.13f,0.2f); fillRect(0,120,WIN_W,90); setColor(1,1,1);
    for (int x = 10; x < WIN_W; x += 60) fillRect(x,163,30,4);
    drawCarAt(220,135,1.0f,0.85f,0.1f,true); drawCarAt(760,135,0.9f,0.1f,0.1f,true);
}
void drawMenu() {
    drawMenuBackdrop(); setColor(1.0f,0.85f,0.1f); drawTextCentered(740,"R U S H   H O U R",GLUT_BITMAP_TIMES_ROMAN_24);
    setColor(0.8f,0.8f,0.9f); drawTextCentered(700,"Drop passengers fast - 100 points in 3 minutes wins!");
    setColor(1,1,1); drawTextCentered(570,"1  -  Start New Game"); drawTextCentered(520,"2  -  View Leader-board"); drawTextCentered(470,"3  -  Quit");
}
void drawLeaderboard() {
    setColor(1.0f,0.85f,0.1f); drawTextCentered(740,"L E A D E R - B O A R D",GLUT_BITMAP_TIMES_ROMAN_24); char buf[100];
    if (hsCount == 0) { setColor(0.8f,0.8f,0.9f); drawTextCentered(520,"No scores yet - be the first!"); }
    for (int i = 0; i < hsCount; i++) { snprintf(buf,sizeof(buf),"%d.   %-15s   %d",i+1,hsNames[i],hsScores[i]); setColor(1.0f,i==0?0.85f:1.0f,i==0?0.1f:1.0f); drawTextCentered(620-i*50,buf); }
    setColor(0.7f,0.7f,0.8f); drawTextCentered(150,"Press any key to go back");
}
void drawTaxiSelect() {
    setColor(1.0f,0.85f,0.1f); drawTextCentered(740,"CHOOSE YOUR TAXI",GLUT_BITMAP_TIMES_ROMAN_24);
    drawCarAt(330,520,1.0f,0.85f,0.1f,true); drawCarAt(650,520,0.9f,0.1f,0.1f,true);
    setColor(1,1,1); drawText(290,480,"1 - Yellow taxi"); drawText(610,480,"2 - Red taxi"); drawTextCentered(380,"3 - Random colour");
    setColor(0.7f,0.7f,0.8f); drawTextCentered(300,"Red: obstacle -2, car -3     Yellow: obstacle -4, car -2",GLUT_BITMAP_HELVETICA_12); drawTextCentered(150,"Esc - back");
}
void drawNameEntry() {
    setColor(1.0f,0.85f,0.1f); drawTextCentered(740,"ENTER YOUR NAME",GLUT_BITMAP_TIMES_ROMAN_24);
    if (taxiColor == YELLOW_TAXI) drawCarAt(490,560,1.0f,0.85f,0.1f,true); else drawCarAt(490,560,0.9f,0.1f,0.1f,true);
    setColor(0.15f,0.17f,0.28f); fillRect(360,430,300,50); setColor(1,1,1); outlineRect(360,430,300,50);
    char buf[40]; snprintf(buf,sizeof(buf),"%s%s",playerName,(nowMs()/400)%2?"_":" "); drawText(372,447,buf);
    setColor(0.7f,0.7f,0.8f); drawTextCentered(370,"Press Enter to start");
}
void drawGameOver() {
    drawBoard(); drawHUD(); glEnable(GL_BLEND); setColor(0,0,0,0.7f); fillRect(0,0,WIN_W,WIN_H); char buf[100];
    if (wonGame) { setColor(0.4f,1.0f,0.4f); drawTextCentered(600,"YOU WIN!",GLUT_BITMAP_TIMES_ROMAN_24); }
    else { setColor(1.0f,0.4f,0.4f); drawTextCentered(600,"TIME'S UP - YOU LOSE",GLUT_BITMAP_TIMES_ROMAN_24); }
    setColor(1,1,1); snprintf(buf,sizeof(buf),"%s scored %d points (%d passengers delivered)",playerName,score,drops); drawTextCentered(540,buf);
    if (madeLeaderboard) { setColor(1.0f,0.85f,0.1f); drawTextCentered(490,"You made it onto the leader-board!"); }
    setColor(0.8f,0.8f,0.9f); drawTextCentered(420,"Press Enter to return to the menu");
}void GameDisplay() {
    glClearColor(0.06f,0.07f,0.12f,1.0f); glClear(GL_COLOR_BUFFER_BIT);
    switch (state) {
        case MENU: drawMenu(); break; case LEADERBOARD: drawLeaderboard(); break; case TAXI_SELECT: drawTaxiSelect(); break;
        case NAME_ENTRY: drawNameEntry(); break; case PLAYING: drawBoard(); drawHUD(); break; case GAME_OVER: drawGameOver(); break;
    }
    glutSwapBuffers();
}
void SetCanvasSize(int width, int height) {
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,width,0,height,-1,1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
}
void PrintableKeys(unsigned char key, int x, int y) {
    (void)x; (void)y;
    switch (state) {
        case MENU:
            if (key=='1') state=TAXI_SELECT; else if (key=='2') { loadHighScores(); state=LEADERBOARD; }
            else if (key=='3'||key==27) { freeAll(); freeHighScores(); exit(0); } break;
        case LEADERBOARD: state=MENU; break;
        case TAXI_SELECT:
            if (key=='1'||key=='2'||key=='3') { taxiColor=(key=='1')?YELLOW_TAXI:(key=='2')?RED_TAXI:rand()%2; nameLen=0; playerName[0]='\0'; state=NAME_ENTRY; }
            else if (key==27) state=MENU; break;
        case NAME_ENTRY:
            if (key==13||key==10) { if (nameLen>0) startGame(); } else if (key==8||key==127) { if (nameLen>0) playerName[--nameLen]='\0'; }
            else if (key==27) state=MENU; else if (key>=32&&key<=126&&nameLen<NAME_MAX) { playerName[nameLen++]=(key==' ')?'_':(char)key; playerName[nameLen]='\0'; } break;
        case PLAYING:
            if (key==' ') doPickDrop(); else if (key=='a'||key=='A') { autoMode=!autoMode; setMessage(autoMode?"AUTO mode ON":"AUTO mode OFF"); }
            else if (key==27) endGame(); break;
        case GAME_OVER: if (key==13||key==10||key==27) state=MENU; break;
    }
    glutPostRedisplay();
}
void NonPrintableKeys(int key, int x, int y) {
    (void)x; (void)y; if (state != PLAYING) return;
    if (autoMode) { autoMode = false; setMessage("AUTO mode OFF (manual control)"); }
    if (key==GLUT_KEY_UP) tryMoveTaxi(1,0); else if (key==GLUT_KEY_DOWN) tryMoveTaxi(-1,0);
    else if (key==GLUT_KEY_LEFT) tryMoveTaxi(0,-1); else if (key==GLUT_KEY_RIGHT) tryMoveTaxi(0,1);
    glutPostRedisplay();
}
void Timer(int m) {
    (void)m; int t = nowMs();
    if (state == PLAYING) {
        if (secondsLeft() <= 0) endGame();
        else {
            if (t - lastCarMs >= CAR_INTERVAL_MS) { moveCars(); lastCarMs = t; }
            if (autoMode && t - lastAutoMs >= AUTO_INTERVAL_MS) { autoStep(); lastAutoMs = t; }
        }
    }
    glutPostRedisplay(); glutTimerFunc(TIMER_MS, Timer, 0);
}int main(int argc, char** argv) {
    srand((unsigned)time(nullptr));
    initHighScores(); loadHighScores();
    InitRandomizer();
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowPosition(50, 50); glutInitWindowSize(WIN_W, WIN_H);
    glutCreateWindow("Rush Hour");
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    SetCanvasSize(WIN_W, WIN_H);
    glutDisplayFunc(GameDisplay); glutReshapeFunc(SetCanvasSize);
    glutKeyboardFunc(PrintableKeys); glutSpecialFunc(NonPrintableKeys);
    glutTimerFunc(TIMER_MS, Timer, 0);
    glutMainLoop();
    freeAll(); freeHighScores();
    return 0;
}
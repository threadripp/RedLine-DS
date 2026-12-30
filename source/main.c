#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define COL(r,g,b) (RGB15(r,g,b) | BIT(15))
#define METER 55296   // distance units per meter
#define CARS 20
#define PARTS 12
#define SLOT_PRICE 200
#define SAVE_FILE "/car-saves/save.dat"
#define TEMP_FILE "/car-saves/save.tmp"
#define MAGIC 0x52444C31

typedef struct {
    int speed, dist, gear, gears, rpm, launch, boost, nitro, time;
    int pwr, top;    // acceleration % and gearing %
} Car;

typedef struct { const char *name; int price, pwr, top; u16 color; } Model;

static const Model model[CARS] = {
    {"Starter Coupe",     0, 100, 100, COL(28,4,4)},
    {"Rusty Hatch",     250, 104, 100, COL(18,10,4)},
    {"City Sprint",     500, 108, 104, COL(4,22,22)},
    {"Boxy Sedan",      800, 112, 108, COL(20,20,20)},
    {"Street Fox",     1200, 117, 112, COL(31,16,0)},
    {"Drift Kid",      1700, 122, 116, COL(31,31,31)},
    {"Turbo Wagon",    2300, 127, 120, COL(6,18,6)},
    {"Canyon GT",      3000, 132, 125, COL(16,4,24)},
    {"Old Muscle",     4000, 140, 128, COL(4,4,4)},
    {"Neon RS",        5200, 145, 134, COL(8,31,8)},
    {"Kaze Turbo",     6500, 150, 140, COL(31,8,18)},
    {"Bulldog V8",     8000, 158, 144, COL(31,26,0)},
    {"Apex R",        10000, 163, 152, COL(4,10,31)},
    {"Night Ronin",   12500, 170, 158, COL(8,2,12)},
    {"Falcon SS",     15500, 176, 166, COL(31,4,4)},
    {"Vector GTR",    19000, 183, 174, COL(16,18,22)},
    {"Phantom X",     24000, 190, 182, COL(2,8,14)},
    {"Comet V10",     30000, 197, 192, COL(0,24,31)},
    {"Tempest V12",   39000, 205, 205, COL(31,12,0)},
    {"Redline Zero",  50000, 215, 220, COL(31,28,8)},
};

enum { ENGINE, TURBO, EXHAUST, INTAKE, ECU, CAMS, COOLER, WEIGHT,
       TIRES, NITRO, GEARBOX, CLUTCH };
static const char *partName[PARTS] = {"Engine", "Turbo", "Exhaust", "Intake", "ECU tune",
    "Camshafts", "Intercooler", "Weight cut", "Tires", "Nitro tank", "Gearbox", "Clutch"};
static const char *partInfo[PARTS] = {"+8% pull per stage", "+7% pull per stage",
    "+2% pull per stage", "+2% pull per stage", "+3% pull per stage", "+4% pull per stage",
    "+2% pull per stage", "+4% pull per stage", "longer launch boost",
    "longer nitro", "6 gears, 3rd stage 7", "longer shift boost"};
static const int partCost[PARTS] = {120, 100, 40, 40, 60, 80, 50, 70, 40, 60, 110, 50};
static const int partPull[PARTS] = {8, 7, 2, 2, 3, 4, 2, 4, 0, 0, 0, 0};
static const int stageMult[3] = {1, 3, 8};

static const char *distName[3] = {"1/4 mile", "1/2 mile", "1 mile"};
static const int meters[3] = {402, 805, 1609};
static const char *diffName[4] = {"Easy", "Medium", "Hard", "Insane"};
static const int reward[4]  = {10, 20, 30, 40};
static const int aiPull[4]  = {-25, 0, 25, 50};
static const int aiDelay[4] = {30, 15, 8, 2};

static const int ratio[7] = {150, 100, 72, 56, 46, 39, 34};
static const int power[7] = {150, 110, 80, 60, 45, 34, 27};

static u16 *fb;
static int money = 50, car = 0, slots = 5, raceDist = 0, diff = 1, best[3];
static bool hasCar[CARS] = {true};
static u8 owned[CARS][PARTS], fitted[CARS][PARTS];  // stage 0-3, per car
static bool canSave = false;
static const char *popup = "";
static int popTime = 0;

typedef struct {
    u32 magic;
    int money, car, slots, best[3];
    bool hasCar[CARS];
    u8 owned[CARS][PARTS], fitted[CARS][PARTS];
} Save;

static void showPopup(const char *text) {
    popup = text;
    popTime = 120;  // 2 seconds
}

static void saveGame(void) {
    if (!canSave) return;
    Save s = {0};
    s.magic = MAGIC;
    s.money = money;
    s.car = car;
    s.slots = slots;
    memcpy(s.best, best, sizeof best);
    memcpy(s.hasCar, hasCar, sizeof hasCar);
    memcpy(s.owned, owned, sizeof owned);
    memcpy(s.fitted, fitted, sizeof fitted);

    // write a temporary file first so a bad write keeps the old save
    FILE *f = fopen(TEMP_FILE, "wb");
    if (!f) { showPopup("Save failed!"); return; }
    bool ok = fwrite(&s, sizeof s, 1, f) == 1;
    if (fclose(f) != 0) ok = false;
    if (!ok) { showPopup("Save failed!"); return; }
    remove(SAVE_FILE);
    if (rename(TEMP_FILE, SAVE_FILE) != 0) showPopup("Save failed!");
}

static void loadGame(void) {
    canSave = fatInitDefault();
    if (!canSave) return;
    mkdir("/car-saves", 0777);  // does nothing if it already exists

    FILE *f = fopen(SAVE_FILE, "rb");
    if (!f) f = fopen(TEMP_FILE, "rb");
    if (!f) return;  // new player
    Save s;
    bool ok = fread(&s, sizeof s, 1, f) == 1;
    fclose(f);
    if (!ok || s.magic != MAGIC || s.car < 0 || s.car >= CARS ||
        s.slots < 5 || s.slots > CARS) return;

    money = s.money;
    car = s.car;
    slots = s.slots;
    memcpy(best, s.best, sizeof best);
    memcpy(hasCar, s.hasCar, sizeof hasCar);
    memcpy(owned, s.owned, sizeof owned);
    memcpy(fitted, s.fitted, sizeof fitted);
}

static int carCount(void) {
    int n = 0;
    for (int i = 0; i < CARS; i++) n += hasCar[i];
    return n;
}

static int pullBonus(void) {
    int total = 0;
    for (int i = 0; i < PARTS; i++) total += fitted[car][i] * partPull[i];
    return total;
}

static int gearCount(void) {
    int s = fitted[car][GEARBOX];
    return s == 0 ? 5 : s < 3 ? 6 : 7;
}

static int gearing(void) {
    return model[car].top + (fitted[car][GEARBOX] >= 2 ? 5 : 0);
}

static void rect(int x, int y, int w, int h, u16 c) {
    if (x < 0) { w += x; x = 0; }
    if (x + w > 256) w = 256 - x;
    if (w <= 0) return;
    for (int j = y; j < y + h && j < 192; j++)
        dmaFillHalfWords(c, fb + j * 256 + x, w * 2);
}

static void drawCar(int x, int y, int s, u16 body) {
    rect(x, y + 8*s, 48*s, 10*s, body);
    rect(x + 12*s, y, 22*s, 8*s, body);
    rect(x + 16*s, y + 2*s, 14*s, 6*s, COL(18,26,31));
    rect(x + 46*s, y + 9*s, 2*s, 3*s, COL(31,31,20));
    rect(x + 5*s, y + 14*s, 10*s, 8*s, COL(2,2,2));
    rect(x + 33*s, y + 14*s, 10*s, 8*s, COL(2,2,2));
    rect(x + 8*s, y + 16*s, 4*s, 4*s, COL(20,20,20));
    rect(x + 36*s, y + 16*s, 4*s, 4*s, COL(20,20,20));
}

static void bigText(int x, int y, int s, const char *text, u16 c) {
    static const char letters[] = "ACDEGILNPRST";
    static const u8 font[12][7] = {
        {14,17,17,31,17,17,17}, {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31}, {14,17,16,23,17,17,14}, {31,4,4,4,4,4,31},
        {16,16,16,16,16,16,31}, {17,25,21,19,17,17,17}, {30,17,17,30,16,16,16},
        {30,17,17,30,20,18,17}, {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
    };
    for (; *text; text++, x += 6*s) {
        const char *p = strchr(letters, *text);
        if (!p) continue;
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (font[p - letters][row] & (16 >> col))
                    rect(x + col*s, y + row*s, s, s, c);
    }
}

static void titleArt(void) {
    rect(0, 0, 256, 120, COL(3,2,9));
    rect(0, 100, 256, 20, COL(12,4,12));
    rect(0, 120, 256, 72, COL(6,6,7));
    for (int x = 0; x < 256; x += 48) rect(x, 170, 24, 3, COL(31,28,0));
    bigText(24, 16, 5, "REDLINE", COL(31,4,4));
    bigText(108, 62, 4, "DS", COL(31,31,31));
    drawCar(80, 124, 2, model[car].color);
}

static void roomArt(const char *name, int x, int shown) {
    rect(0, 0, 256, 140, COL(9,9,11));
    rect(0, 140, 256, 52, COL(5,5,5));
    bigText(x, 16, 4, name, COL(31,24,0));
    drawCar(56, 82, 3, model[shown].color);
}

static void titleText(int choice) {
    static const char *item[4] = {"RACE", "GARAGE", "PARTS SHOP", "CAR SHOP"};
    consoleClear();
    for (int i = 0; i < 4; i++)
        iprintf("\x1b[%d;9H%s %s", 3 + i * 5, choice == i ? ">>" : "  ", item[i]);
    iprintf("\x1b[22;2HMoney: $%d", money);
    if (!canSave) iprintf("\x1b[23;2HSaving unavailable!");
}

static void setupText(int row) {
    consoleClear();
    iprintf("\x1b[1;1HRACE SETUP");
    iprintf("\x1b[5;1H%c Distance:   < %s >", row == 0 ? '>' : ' ', distName[raceDist]);
    iprintf("\x1b[10;1H%c Difficulty: < %s >", row == 1 ? '>' : ' ', diffName[diff]);
    iprintf("\x1b[15;11H%s GO!", row == 2 ? ">>" : "  ");
    iprintf("\x1b[18;1HWin prize: $%d", reward[diff]);
    if (best[raceDist])
        iprintf("\x1b[19;1HBest: %d.%02d s", best[raceDist] / 60,
                (best[raceDist] % 60) * 100 / 60);
    iprintf("\x1b[22;1HB or tap bottom: back");
}

static void partText(bool shop, int sel) {
    consoleClear();
    iprintf("\x1b[0;1H%s", model[car].name);
    iprintf("\x1b[1;1HMoney: $%d", money);
    for (int i = 0; i < PARTS; i++) {
        int y = 3 + i, s = owned[car][i];
        iprintf("\x1b[%d;0H%c %s", y, sel == i ? '>' : ' ', partName[i]);
        if (!shop) iprintf("\x1b[%d;18HStage %d/%d", y, fitted[car][i], s);
        else if (s == 3) iprintf("\x1b[%d;18HMAXED", y);
        else iprintf("\x1b[%d;18HS%d $%d", y, s + 1, partCost[i] * stageMult[s]);
    }
    iprintf("\x1b[16;1H%s", partInfo[sel]);
    if (shop) {
        iprintf("\x1b[18;1HA / tap twice: buy");
    } else {
        iprintf("\x1b[18;1HPull: %d  Gears: %d",
                model[car].pwr * (100 + pullBonus()) / 100, gearCount());
        iprintf("\x1b[19;1HTop speed: %d km/h",
                8000 * gearing() / 100 / ratio[gearCount() - 1]);
        iprintf("\x1b[20;1HA/tap twice: change stage");
        iprintf("\x1b[21;1HL/R: switch car");
        if (car != 0)
            iprintf("\x1b[22;1HSELECT+X: sell for $%d", model[car].price / 2);
    }
    iprintf("\x1b[23;1HB or tap bottom: back");
}

static void carText(int sel) {
    consoleClear();
    iprintf("\x1b[0;1HCAR SHOP   Money: $%d", money);
    int first = sel / 10 * 10;
    for (int i = first; i < first + 10; i++) {
        int y = 3 + i - first;
        iprintf("\x1b[%d;0H%c %s", y, sel == i ? '>' : ' ', model[i].name);
        if (i == car) iprintf("\x1b[%d;20HDRIVING", y);
        else if (hasCar[i]) iprintf("\x1b[%d;20HOWNED", y);
        else iprintf("\x1b[%d;20H$%d", y, model[i].price);
    }
    iprintf("\x1b[15;1HPage %d/2  (Left/Right)", sel / 10 + 1);
    iprintf("\x1b[16;1HSlots used: %d/%d", carCount(), slots);
    iprintf("\x1b[17;1HPull: %d", model[sel].pwr);
    iprintf("\x1b[18;1HTop speed: %d km/h", 8000 * model[sel].top / 100 / ratio[4]);
    if (slots < CARS) iprintf("\x1b[19;1HY / tap here: +1 slot $%d", SLOT_PRICE);
    iprintf("\x1b[20;1HA / tap twice: buy or drive");
    iprintf("\x1b[23;1HB or tap bottom: back");
}

// screens: 0 title, 1 garage, 2 parts shop, 3 race setup, 4 car shop
static void menu(int bg) {
    int choice = 0, sel = 0, row = 2, screen = 0;
    bool redraw = true;

    while (1) {
        swiWaitForVBlank();
        if (popTime > 0 && --popTime == 0) redraw = true;
        if (redraw) {
            bgSetMapBase(bg, 0);
            fb = (u16*)BG_BMP_RAM(0);
            if (screen == 0) { titleArt(); titleText(choice); }
            else if (screen == 1) { roomArt("GARAGE", 58, car); partText(false, sel); }
            else if (screen == 2) { roomArt("PARTS", 70, car); partText(true, sel); }
            else if (screen == 3) { roomArt("RACE", 82, car); setupText(row); }
            else { roomArt("CARS", 82, sel); carText(sel); }
            if (popTime > 0) iprintf("\x1b[2;1H%s", popup);
            redraw = false;
        }

        scanKeys();
        int down = keysDown();
        if (!down) continue;
        touchPosition t = {0};
        if (down & KEY_TOUCH) touchRead(&t);
        redraw = true;

        if (screen == 0) {
            if (down & KEY_UP) choice = (choice + 3) % 4;
            if (down & KEY_DOWN) choice = (choice + 1) % 4;
            int pick = -1;
            if (down & (KEY_A | KEY_START)) pick = choice;
            if ((down & KEY_TOUCH) && t.py >= 8 && t.py < 168) pick = (t.py - 8) / 40;
            if (pick == 0) { screen = 3; row = 2; popTime = 0; }
            else if (pick > 0) {
                screen = pick == 3 ? 4 : pick;
                sel = pick == 3 ? car : 0;
                popTime = 0;
            }
            continue;
        }

        if ((down & KEY_B) || ((down & KEY_TOUCH) && t.py >= 176)) {
            screen = 0;
            popTime = 0;
            continue;
        }

        if (screen == 3) {
            if (down & KEY_UP) row = (row + 2) % 3;
            if (down & KEY_DOWN) row = (row + 1) % 3;
            int step = (down & KEY_RIGHT) ? 1 : (down & KEY_LEFT) ? -1 : 0;
            bool go = (down & KEY_START) || ((down & KEY_A) && row == 2);
            if ((down & KEY_A) && row < 2) step = 1;
            if ((down & KEY_TOUCH) && t.py >= 24 && t.py < 152) {
                if (t.py < 64) { row = 0; step = 1; }
                else if (t.py < 104) { row = 1; step = 1; }
                else go = true;
            }
            if (go) break;
            if (row == 0) raceDist = (raceDist + step + 3) % 3;
            if (row == 1) diff = (diff + step + 4) % 4;
            continue;
        }

        int count = screen == 4 ? CARS : PARTS;
        bool use = down & KEY_A, changed = false;
        if (down & KEY_UP) sel = (sel + count - 1) % count;
        if (down & KEY_DOWN) sel = (sel + 1) % count;
        if (down & KEY_TOUCH) {
            int line = t.py / 8 - 3;
            int tapped = screen == 4 ? sel / 10 * 10 + line : line;
            if (line >= 0 && line < (screen == 4 ? 10 : PARTS)) {
                if (tapped == sel) use = true;
                sel = tapped;
            }
        }

        if (screen == 4) {
            if (down & (KEY_LEFT | KEY_RIGHT)) sel = (sel + 10) % CARS;
            bool wantSlot = (down & KEY_Y) || ((down & KEY_TOUCH) && t.py >= 152 && t.py < 160);
            if (wantSlot && slots < CARS) {
                if (money < SLOT_PRICE) showPopup("You don't have enough money!");
                else {
                    money -= SLOT_PRICE;
                    slots++;
                    changed = true;
                }
            }
            if (use) {
                if (hasCar[sel]) {
                    car = sel;
                    changed = true;
                } else if (carCount() >= slots) {
                    showPopup("You don't have enough slots!");
                } else if (money < model[sel].price) {
                    showPopup("You don't have enough money!");
                } else {
                    money -= model[sel].price;
                    hasCar[sel] = true;
                    car = sel;
                    changed = true;
                }
            }
        } else if (screen == 2) {
            int s = owned[car][sel];
            if (use && s < 3) {
                int cost = partCost[sel] * stageMult[s];
                if (money < cost) showPopup("You don't have enough money!");
                else {
                    money -= cost;
                    owned[car][sel] = s + 1;
                    fitted[car][sel] = s + 1;
                    changed = true;
                }
            }
        } else {
            if (use && owned[car][sel]) {
                fitted[car][sel] = (fitted[car][sel] + 1) % (owned[car][sel] + 1);
                changed = true;
            }
            int step = (down & KEY_R) ? 1 : (down & KEY_L) ? CARS - 1 : 0;
            if (step) {
                do car = (car + step) % CARS; while (!hasCar[car]);
                changed = true;
            }
            if ((down & KEY_X) && (keysHeld() & KEY_SELECT) && car != 0) {
                money += model[car].price / 2;
                hasCar[car] = false;
                memset(owned[car], 0, sizeof owned[car]);
                memset(fitted[car], 0, sizeof fitted[car]);
                car = 0;
                showPopup("Car sold!");
                changed = true;
            }
        }
        if (changed) saveGame();
    }
    popTime = 0;
    consoleClear();
}

static void resetCar(Car *c, int gears, int top) {
    *c = (Car){0};
    c->rpm = 1000;
    c->nitro = 90;
    c->gears = gears;
    c->pwr = model[car].pwr;
    c->top = top;
}

static void stepCar(Car *c, bool gas, bool nos, int bonus, int finish, int frame) {
    int rpm = (c->speed >> 8) * ratio[c->gear] * 100 / c->top;
    if (c->gear == 0 && rpm < c->launch) rpm = c->launch;
    if (rpm < 1000) rpm = 1000;
    c->rpm = rpm;
    if (c->launch > 0) c->launch -= 40;

    if (gas && rpm < 8000) {
        int torque = rpm < 3000 ? 60 : rpm < 5000 ? 85 : rpm < 7500 ? 100 : 80;
        int a = power[c->gear] * torque / 100;
        a = a * c->pwr / 100 * (100 + bonus) / 100;
        if (c->boost > 0) a += 30;
        if (nos && c->nitro > 0) { a += 50; c->nitro--; }
        c->speed += a;
    } else if (!gas && c->speed > 0) {
        c->speed -= 40;
        if (c->speed < 0) c->speed = 0;
    }
    if (c->boost > 0) c->boost--;

    c->dist += c->speed;
    if (!c->time && c->dist >= finish) c->time = frame;
}

int main(void) {
    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
    int bg = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    consoleDemoInit();
    loadGame();

    Car me, ai;
    int count = 0, frame = 0, page = 0, finish = 0;
    bool inMenu = true, restart = false;
    const char *msg = "";

    while (1) {
        if (inMenu) {
            menu(bg);
            inMenu = false;
            restart = true;
            page = 0;
        }

        scanKeys();
        int down = keysDown(), held = keysHeld();
        if (down & KEY_SELECT) { inMenu = true; continue; }

        if (restart || (down & KEY_START)) {
            resetCar(&me, gearCount(), gearing());
            resetCar(&ai, diff < 2 ? 5 : 6, model[car].top);
            me.nitro = 90 + 45 * fitted[car][NITRO];
            finish = meters[raceDist] * METER;
            count = 180;
            frame = 0;
            msg = "Hold A to rev!";
            restart = false;
            consoleClear();
        }

        if (count > 0) {
            me.rpm += (held & KEY_A) ? 150 : -150;
            if (me.rpm > 8000) me.rpm = 7600;
            if (me.rpm < 1000) me.rpm = 1000;
            if (--count == 0) {
                bool good = me.rpm >= 4000 && me.rpm <= 5500;
                me.launch = good ? me.rpm : 2000;
                if (good) me.boost = 45 + 20 * fitted[car][TIRES];
                msg = good ? "GREAT LAUNCH!" : "GO!";
            }
        } else {
            frame++;
            if ((down & KEY_R) && me.gear < me.gears - 1) {
                if (me.rpm >= 6800 && me.rpm <= 7600) {
                    me.boost = 30 + 10 * fitted[car][CLUTCH];
                    msg = "PERFECT SHIFT!";
                } else {
                    msg = me.rpm < 6800 ? "Early shift" : "Late shift";
                }
                me.gear++;
            }
            bool racing = !me.time;
            stepCar(&me, held & KEY_A, held & KEY_Y, pullBonus(), finish, frame);
            if (racing && me.time) {
                if (!best[raceDist] || me.time < best[raceDist]) best[raceDist] = me.time;
                if (!ai.time) money += reward[diff];
                saveGame();
            }
            if (ai.rpm > 6500 && ai.gear < ai.gears - 1) ai.gear++;
            stepCar(&ai, frame > aiDelay[diff], diff == 3 && ai.gear > 0,
                    aiPull[diff], finish, frame);
        }

        swiWaitForVBlank();
        bgSetMapBase(bg, page ? 8 : 0);
        page ^= 1;
        fb = (u16*)BG_BMP_RAM(page ? 8 : 0);
        rect(0, 0, 256, 110, COL(12,20,31));
        rect(0, 110, 256, 82, COL(8,8,9));
        int scroll = (me.dist / 7000) % 64;
        for (int x = -scroll; x < 256; x += 64) {
            rect(x, 148, 32, 3, COL(31,31,31));
            rect(x + 20, 80, 8, 30, COL(5,14,5));
        }
        int finishX = 88 + (finish - me.dist) / 6912;
        if (finishX < 256) rect(finishX, 110, 6, 82, COL(31,31,31));
        drawCar(40 + (ai.dist - me.dist) / 6912, 120, 1, COL(4,8,28));
        drawCar(40, 160, 1, model[car].color);

        rect(8, 8, 160, 8, COL(3,3,3));
        rect(8 + 136, 6, 16, 12, COL(0,28,0));
        rect(8, 8, me.rpm / 50, 8, COL(31,24,0));
        if (count > 0)
            for (int i = 0; i < 3 - (count - 1) / 60; i++)
                rect(100 + i * 22, 40, 16, 16, COL(31,8,0));

        iprintf("\x1b[1;1HA: gas  R: shift  Y: nitro");
        iprintf("\x1b[2;1HSTART: restart  SELECT: menu");
        iprintf("\x1b[3;1H%s - %s", distName[raceDist], diffName[diff]);
        iprintf("\x1b[5;1HRPM:   %5d", me.rpm);
        iprintf("\x1b[6;1HSPEED: %5d km/h", me.speed >> 8);
        iprintf("\x1b[7;1HGEAR:  %5d", me.gear + 1);
        iprintf("\x1b[8;1HNITRO: %5d", me.nitro);
        iprintf("\x1b[10;1H%-28s", msg);
        int left = (finish - me.dist) / METER;
        iprintf("\x1b[14;1HTO GO: %5d m", left > 0 ? left : 0);
        iprintf("\x1b[15;1HMONEY: $%d", money);
        if (me.time) {
            iprintf("\x1b[12;1HTime: %d.%02d s", me.time / 60, (me.time % 60) * 100 / 60);
            if (!ai.time || me.time <= ai.time) iprintf("  YOU WIN +$%d", reward[diff]);
            else iprintf("  YOU LOSE");
        }
    }
}

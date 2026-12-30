#include <nds.h>
#include <stdio.h>
#include <string.h>

#define COL(r,g,b) (RGB15(r,g,b) | BIT(15))
#define METER 55296   // distance units per meter
#define PARTS 8

typedef struct {
    int speed;   // km/h * 256
    int dist;
    int gear;    // 0-5
    int gears;   // 5 or 6
    int rpm;
    int launch;
    int boost;
    int nitro;
    int time;    // finish time in frames, 0 = still racing
} Car;

enum { TIRES, EXHAUST, INTAKE, NITRO, LIGHT, TURBO, GEARBOX, ENGINE };
static const char *partName[PARTS] = {"Sport tires", "Exhaust", "Air intake", "Big nitro",
    "Light body", "Turbo", "6-speed box", "Race engine"};
static const char *partInfo[PARTS] = {"longer launch boost", "+5% pull", "+5% pull",
    "double nitro", "+10% pull", "+20% pull", "higher top speed", "+25% pull"};
static const int price[PARTS] = {50, 60, 60, 90, 130, 180, 200, 250};
static const int pull[PARTS]  = { 0,  5,  5,  0,  10,  20,   0,  25};

static const char *distName[3] = {"1/4 mile", "1/2 mile", "1 mile"};
static const int meters[3] = {402, 805, 1609};

static const char *diffName[4] = {"Easy", "Medium", "Hard", "Insane"};
static const int reward[4]  = {10, 20, 30, 40};
static const int aiPull[4]  = {-25, 0, 25, 50};
static const int aiDelay[4] = {30, 15, 8, 2};    // reaction time in frames
static const int aiGears[4] = {5, 5, 6, 6};

static const int ratio[6] = {150, 100, 72, 56, 46, 39};  // rpm per km/h
static const int power[6] = {150, 110, 80, 60, 45, 34};
static u16 *fb;
static int money = 0, raceDist = 0, diff = 1, best[3];
static bool owned[PARTS], fitted[PARTS];

static int pullBonus(void) {
    int total = 0;
    for (int i = 0; i < PARTS; i++)
        if (fitted[i]) total += pull[i];
    return total;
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
    rect(x + 16*s, y + 2*s, 14*s, 6*s, COL(18,26,31));     // window
    rect(x + 46*s, y + 9*s, 2*s, 3*s, COL(31,31,20));      // headlight
    rect(x + 5*s, y + 14*s, 10*s, 8*s, COL(2,2,2));        // wheels
    rect(x + 33*s, y + 14*s, 10*s, 8*s, COL(2,2,2));
    rect(x + 8*s, y + 16*s, 4*s, 4*s, COL(20,20,20));      // rims
    rect(x + 36*s, y + 16*s, 4*s, 4*s, COL(20,20,20));
}

static void bigText(int x, int y, int s, const char *text, u16 c) {
    static const char letters[] = "ACDEGHILNOPRS";
    static const u8 font[13][7] = {
        {14,17,17,31,17,17,17},  // A
        {14,17,16,16,16,17,14},  // C
        {30,17,17,17,17,17,30},  // D
        {31,16,16,30,16,16,31},  // E
        {14,17,16,23,17,17,14},  // G
        {17,17,17,31,17,17,17},  // H
        {31, 4, 4, 4, 4, 4,31},  // I
        {16,16,16,16,16,16,31},  // L
        {17,25,21,19,17,17,17},  // N
        {14,17,17,17,17,17,14},  // O
        {30,17,17,30,16,16,16},  // P
        {30,17,17,30,20,18,17},  // R
        {15,16,16,14, 1, 1,30},  // S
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
    for (int i = 0; i < 30; i++)
        rect((i * 73) % 256, (i * 37) % 90, 1, 1, COL(31,31,31));
    rect(0, 120, 256, 72, COL(6,6,7));
    for (int x = 0; x < 256; x += 48)
        rect(x, 170, 24, 3, COL(31,28,0));
    bigText(27, 19, 5, "REDLINE", COL(0,0,0));
    bigText(24, 16, 5, "REDLINE", COL(31,4,4));
    bigText(108, 62, 4, "DS", COL(31,31,31));
    drawCar(80, 124, 2, COL(28,4,4));
}

static void roomArt(const char *name, int x) {
    rect(0, 0, 256, 140, COL(9,9,11));
    rect(0, 140, 256, 52, COL(5,5,5));
    bigText(x, 16, 4, name, COL(31,24,0));
    drawCar(56, 82, 3, COL(28,4,4));
}

static void titleText(int choice) {
    static const char *item[3] = {"RACE", "GARAGE", "SHOP"};
    consoleClear();
    for (int i = 0; i < 3; i++)
        iprintf("\x1b[%d;11H%s %s", 4 + i * 6, choice == i ? ">>" : "  ", item[i]);
    iprintf("\x1b[22;2HTouch, or Up/Down and A");
}

static void setupText(int row) {
    consoleClear();
    iprintf("\x1b[1;1HRACE SETUP     Money: $%d", money);
    iprintf("\x1b[5;1H%c Distance:   < %s >", row == 0 ? '>' : ' ', distName[raceDist]);
    iprintf("\x1b[10;1H%c Difficulty: < %s >", row == 1 ? '>' : ' ', diffName[diff]);
    iprintf("\x1b[15;11H%s GO!", row == 2 ? ">>" : "  ");
    iprintf("\x1b[18;1HWin prize: $%d", reward[diff]);
    if (best[raceDist])
        iprintf("\x1b[19;1HBest time: %d.%02d s", best[raceDist] / 60,
                (best[raceDist] % 60) * 100 / 60);
    iprintf("\x1b[22;1HB or tap here: back");
}

static void listText(bool shop, int sel) {
    consoleClear();
    iprintf("\x1b[0;1H%s        Money: $%d", shop ? "SHOP  " : "GARAGE", money);
    if (!shop)
        iprintf("\x1b[1;1HPull +%d%%  Nitro %ss  %d gears", pullBonus(),
                fitted[NITRO] ? "3" : "1.5", fitted[GEARBOX] ? 6 : 5);
    for (int i = 0; i < PARTS; i++) {
        int y = 3 + i * 2;
        iprintf("\x1b[%d;0H%c %s", y, sel == i ? '>' : ' ', partName[i]);
        if (shop) {
            if (owned[i]) iprintf("\x1b[%d;24HOWNED", y);
            else iprintf("\x1b[%d;24H$%d", y, price[i]);
        } else {
            iprintf("\x1b[%d;20H%s", y, fitted[i] ? "[FITTED]" : owned[i] ? "[OFF]" : "--");
        }
    }
    iprintf("\x1b[19;1H%s", partInfo[sel]);
    iprintf("\x1b[20;1HA/tap: %s", shop ? "buy" : "fit or remove");
    iprintf("\x1b[22;1HB or tap here: back");
}

// returns when the player starts a race
static void menu(int bg) {
    int choice = 0, sel = 0, row = 2, screen = 0;  // 0 title, 1 garage, 2 shop, 3 setup
    bool redraw = true;

    while (1) {
        swiWaitForVBlank();
        if (redraw) {
            bgSetMapBase(bg, 0);
            fb = (u16*)BG_BMP_RAM(0);
            if (screen == 0) { titleArt(); titleText(choice); }
            else if (screen == 1) { roomArt("GARAGE", 58); listText(false, sel); }
            else if (screen == 2) { roomArt("SHOP", 82); listText(true, sel); }
            else { roomArt("RACE", 82); setupText(row); }
            redraw = false;
        }

        scanKeys();
        int down = keysDown();
        if (!down) continue;
        touchPosition t = {0};
        if (down & KEY_TOUCH) touchRead(&t);

        if (screen == 0) {
            if (down & KEY_UP) choice = (choice + 2) % 3;
            if (down & KEY_DOWN) choice = (choice + 1) % 3;
            int pick = -1;
            if (down & (KEY_A | KEY_START)) pick = choice;
            if ((down & KEY_TOUCH) && t.py < 160)
                pick = t.py < 64 ? 0 : t.py < 112 ? 1 : 2;
            if (pick == 0) { screen = 3; row = 2; }
            else if (pick > 0) { screen = pick; sel = 0; }
            redraw = true;
            continue;
        }

        if ((down & KEY_B) || ((down & KEY_TOUCH) && t.py >= 168)) {
            screen = 0;
            redraw = true;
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
        } else {
            int use = -1;
            if (down & KEY_UP) sel = (sel + PARTS - 1) % PARTS;
            if (down & KEY_DOWN) sel = (sel + 1) % PARTS;
            if (down & KEY_A) use = sel;
            if ((down & KEY_TOUCH) && t.py >= 24 && t.py < 152)
                use = sel = (t.py - 24) / 16;

            if (use >= 0) {
                if (screen == 2) {
                    if (!owned[use] && money >= price[use]) {
                        money -= price[use];
                        owned[use] = true;
                    }
                } else if (owned[use]) {
                    fitted[use] = !fitted[use];
                }
            }
        }
        redraw = true;
    }
    consoleClear();
}

static void resetCar(Car *c, int gears) {
    *c = (Car){0};
    c->rpm = 1000;
    c->nitro = 90;
    c->gears = gears;
}

static void stepCar(Car *c, bool gas, bool nos, int bonus, int finish, int frame) {
    int rpm = (c->speed >> 8) * ratio[c->gear];
    if (c->gear == 0 && rpm < c->launch) rpm = c->launch;
    if (rpm < 1000) rpm = 1000;
    c->rpm = rpm;
    if (c->launch > 0) c->launch -= 40;

    if (gas && rpm < 8000) {
        int torque = rpm < 3000 ? 60 : rpm < 5000 ? 85 : rpm < 7500 ? 100 : 80;
        int a = power[c->gear] * torque / 100;
        a = a * (100 + bonus) / 100;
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
            resetCar(&me, fitted[GEARBOX] ? 6 : 5);
            resetCar(&ai, aiGears[diff]);
            if (fitted[NITRO]) me.nitro = 180;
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
                if (good) me.boost = fitted[TIRES] ? 90 : 45;
                msg = good ? "GREAT LAUNCH!" : "GO!";
            }
        } else {
            frame++;
            if ((down & KEY_R) && me.gear < me.gears - 1) {
                if (me.rpm >= 6800 && me.rpm <= 7600) {
                    me.boost = 30;
                    msg = "PERFECT SHIFT!";
                } else {
                    msg = me.rpm < 6800 ? "Early shift" : "Late shift";
                }
                me.gear++;
            }
            bool racing = !me.time;
            stepCar(&me, held & KEY_A, held & KEY_Y, pullBonus(), finish, frame);
            if (racing && me.time) {  // runs once per race
                if (!best[raceDist] || me.time < best[raceDist]) best[raceDist] = me.time;
                if (!ai.time) money += reward[diff];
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
        drawCar(40, 160, 1, COL(28,4,4));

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
            if (!ai.time || me.time <= ai.time)
                iprintf("  YOU WIN +$%d", reward[diff]);
            else
                iprintf("  YOU LOSE");
        }
    }
}

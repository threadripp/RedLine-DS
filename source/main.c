#include <nds.h>
#include <stdio.h>
#include <string.h>

#define COL(r,g,b) (RGB15(r,g,b) | BIT(15))
#define FINISH (402 * 55296)   // quarter mile in distance units

typedef struct {
    int speed;   // km/h * 256
    int dist;
    int gear;    // 0-4
    int rpm;
    int launch;  // rpm held by the clutch at the start
    int boost;   // frames of perfect-shift boost
    int nitro;   // frames of nitrous left
    int time;    // finish time in frames, 0 = still racing
} Car;

static const int ratio[5] = {150, 100, 72, 56, 46};  // rpm per km/h
static const int power[5] = {150, 110, 80, 60, 45};
static u16 *fb;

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

// big pixel letters, only the ones we need
static void bigText(int x, int y, int s, const char *text, u16 c) {
    static const char letters[] = "ADEGILNRS";
    static const u8 font[9][7] = {
        {14,17,17,31,17,17,17},  // A
        {30,17,17,17,17,17,30},  // D
        {31,16,16,30,16,16,31},  // E
        {14,17,16,23,17,17,14},  // G
        {31, 4, 4, 4, 4, 4,31},  // I
        {16,16,16,16,16,16,31},  // L
        {17,25,21,19,17,17,17},  // N
        {30,17,17,30,20,18,17},  // R
        {15,16,16,14, 1, 1,30},  // S
    };
    for (; *text; text++, x += 6*s) {
        const char *p = strchr(letters, *text);
        if (!p) continue;  // spaces
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (font[p - letters][row] & (16 >> col))
                    rect(x + col*s, y + row*s, s, s, c);
    }
}

static void background(void) {
    rect(0, 0, 256, 110, COL(12,20,31));
    rect(0, 110, 256, 82, COL(8,8,9));
}

static void titleArt(void) {
    rect(0, 0, 256, 120, COL(3,2,9));       // night sky
    rect(0, 100, 256, 20, COL(12,4,12));    // sunset glow
    for (int i = 0; i < 30; i++)            // stars
        rect((i * 73) % 256, (i * 37) % 90, 1, 1, COL(31,31,31));
    rect(0, 120, 256, 72, COL(6,6,7));      // road
    for (int x = 0; x < 256; x += 48)
        rect(x, 170, 24, 3, COL(31,28,0));
    bigText(27, 19, 5, "REDLINE", COL(0,0,0));
    bigText(24, 16, 5, "REDLINE", COL(31,4,4));
    bigText(108, 62, 4, "DS", COL(31,31,31));
    drawCar(80, 124, 2, COL(28,4,4));
}

static void garageArt(void) {
    rect(0, 0, 256, 140, COL(9,9,11));      // wall
    rect(0, 140, 256, 52, COL(5,5,5));      // floor
    bigText(58, 16, 4, "GARAGE", COL(31,24,0));
    drawCar(56, 82, 3, COL(28,4,4));
}

static void titleText(int choice) {
    consoleClear();
    iprintf("\x1b[5;10H%s RACE %s", choice == 0 ? ">>" : "  ", choice == 0 ? "<<" : "");
    iprintf("\x1b[13;9H%s GARAGE %s", choice == 1 ? ">>" : "  ", choice == 1 ? "<<" : "");
    iprintf("\x1b[21;2HTouch, or Up/Down and A");
}

static void garageText(int best) {
    consoleClear();
    iprintf("\x1b[1;1HCAR: Starter Coupe");
    iprintf("\x1b[3;1HRedline:     8000 RPM");
    iprintf("\x1b[4;1HShift zone:  6800-7600");
    iprintf("\x1b[5;1HLaunch zone: 4000-5500");
    iprintf("\x1b[6;1HNitro:       1.5 seconds");
    iprintf("\x1b[8;1HGEAR   PULL   MAX KM/H");
    for (int i = 0; i < 5; i++)
        iprintf("\x1b[%d;1H %d     %3d     %3d", 9 + i, i + 1,
                power[i], 8000 / ratio[i]);
    if (best)
        iprintf("\x1b[16;1HBest time: %d.%02d s", best / 60, (best % 60) * 100 / 60);
    else
        iprintf("\x1b[16;1HBest time: --");
    iprintf("\x1b[21;6HB or tap here: back");
}

// returns when the player picks RACE
static void menu(int bg, int best) {
    int choice = 0;
    bool garage = false, redraw = true;

    while (1) {
        swiWaitForVBlank();
        if (redraw) {
            bgSetMapBase(bg, 0);
            fb = (u16*)BG_BMP_RAM(0);
            if (garage) { garageArt(); garageText(best); }
            else { titleArt(); titleText(choice); }
            redraw = false;
        }

        scanKeys();
        int down = keysDown();
        touchPosition t = {0};
        if (down & KEY_TOUCH) touchRead(&t);

        if (garage) {
            if ((down & KEY_B) || ((down & KEY_TOUCH) && t.py >= 152)) {
                garage = false;
                redraw = true;
            }
        } else {
            if (down & (KEY_UP | KEY_DOWN)) { choice ^= 1; redraw = true; }
            int pick = -1;
            if (down & (KEY_A | KEY_START)) pick = choice;
            if (down & KEY_TOUCH) pick = t.py < 96 ? 0 : 1;
            if (pick == 0) break;
            if (pick == 1) { garage = true; redraw = true; }
        }
    }
    consoleClear();
}

static void resetCar(Car *c) {
    *c = (Car){0};
    c->rpm = 1000;
    c->nitro = 90;
}

static void stepCar(Car *c, bool gas, bool nos, int frame) {
    int rpm = (c->speed >> 8) * ratio[c->gear];
    if (c->gear == 0 && rpm < c->launch) rpm = c->launch;
    if (rpm < 1000) rpm = 1000;
    c->rpm = rpm;
    if (c->launch > 0) c->launch -= 40;

    if (gas && rpm < 8000) {
        int torque = rpm < 3000 ? 60 : rpm < 5000 ? 85 : rpm < 7500 ? 100 : 80;
        int a = power[c->gear] * torque / 100;
        if (c->boost > 0) a += 30;
        if (nos && c->nitro > 0) { a += 50; c->nitro--; }
        c->speed += a;
    } else if (!gas && c->speed > 0) {
        c->speed -= 40;
        if (c->speed < 0) c->speed = 0;
    }
    if (c->boost > 0) c->boost--;

    c->dist += c->speed;
    if (!c->time && c->dist >= FINISH) c->time = frame;
}

int main(void) {
    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
    int bg = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    consoleDemoInit();  // text on the bottom screen

    Car me, ai;
    int count = 0, frame = 0, page = 0, best = 0;
    bool inMenu = true, restart = false;
    const char *msg = "";

    while (1) {
        if (inMenu) {
            menu(bg, best);
            inMenu = false;
            restart = true;
            page = 0;
        }

        scanKeys();
        int down = keysDown(), held = keysHeld();
        if (down & KEY_SELECT) { inMenu = true; continue; }

        if (restart || (down & KEY_START)) {
            resetCar(&me);
            resetCar(&ai);
            count = 180;
            frame = 0;
            msg = "Hold A to rev!";
            restart = false;
            consoleClear();
        }

        if (count > 0) {
            // rev on the line
            me.rpm += (held & KEY_A) ? 150 : -150;
            if (me.rpm > 8000) me.rpm = 7600;
            if (me.rpm < 1000) me.rpm = 1000;
            if (--count == 0) {
                bool good = me.rpm >= 4000 && me.rpm <= 5500;
                me.launch = good ? me.rpm : 2000;
                if (good) me.boost = 45;
                msg = good ? "GREAT LAUNCH!" : "GO!";
            }
        } else {
            frame++;
            if ((down & KEY_R) && me.gear < 4) {
                if (me.rpm >= 6800 && me.rpm <= 7600) {
                    me.boost = 30;
                    msg = "PERFECT SHIFT!";
                } else {
                    msg = me.rpm < 6800 ? "Early shift" : "Late shift";
                }
                me.gear++;
            }
            bool racing = !me.time;
            stepCar(&me, held & KEY_A, held & KEY_Y, frame);
            if (racing && me.time && (!best || me.time < best)) best = me.time;
            if (ai.rpm > 6500 && ai.gear < 4) ai.gear++;
            stepCar(&ai, frame > 15, false, frame);
        }

        // show the finished page, draw on the other one
        swiWaitForVBlank();
        bgSetMapBase(bg, page ? 8 : 0);
        page ^= 1;
        fb = (u16*)BG_BMP_RAM(page ? 8 : 0);
        background();
        int scroll = (me.dist / 7000) % 64;
        for (int x = -scroll; x < 256; x += 64) {
            rect(x, 148, 32, 3, COL(31,31,31));
            rect(x + 20, 80, 8, 30, COL(5,14,5));  // posts
        }
        int finishX = 88 + (FINISH - me.dist) / 6912;
        if (finishX < 256) rect(finishX, 110, 6, 82, COL(31,31,31));
        drawCar(40 + (ai.dist - me.dist) / 6912, 120, 1, COL(4,8,28));
        drawCar(40, 160, 1, COL(28,4,4));

        // tachometer, green = shift zone
        rect(8, 8, 160, 8, COL(3,3,3));
        rect(8 + 136, 6, 16, 12, COL(0,28,0));
        rect(8, 8, me.rpm / 50, 8, COL(31,24,0));

        // countdown lights
        if (count > 0)
            for (int i = 0; i < 3 - (count - 1) / 60; i++)
                rect(100 + i * 22, 40, 16, 16, COL(31,8,0));

        iprintf("\x1b[1;1HA: gas  R: shift  Y: nitro");
        iprintf("\x1b[2;1HSTART: restart  SELECT: menu");
        iprintf("\x1b[5;1HRPM:   %5d", me.rpm);
        iprintf("\x1b[6;1HSPEED: %5d km/h", me.speed >> 8);
        iprintf("\x1b[7;1HGEAR:  %5d", me.gear + 1);
        iprintf("\x1b[8;1HNITRO: %5d", me.nitro);
        iprintf("\x1b[10;1H%-28s", msg);
        if (me.time)
            iprintf("\x1b[12;1HTime: %d.%02d s  %s", me.time / 60,
                    (me.time % 60) * 100 / 60,
                    (!ai.time || me.time <= ai.time) ? "YOU WIN" : "YOU LOSE");
    }
}

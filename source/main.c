#include <nds.h>
#include <stdio.h>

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

static void drawCar(int x, int y, u16 body) {
    rect(x, y + 8, 48, 10, body);
    rect(x + 12, y, 22, 8, body);
    rect(x + 16, y + 2, 14, 6, COL(18,26,31));  // window
    rect(x + 5, y + 14, 10, 8, COL(2,2,2));     // wheels
    rect(x + 33, y + 14, 10, 8, COL(2,2,2));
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

static void menu(int bg) {
    // top screen: title art
    bgSetMapBase(bg, 0);
    fb = bgGetGfxPtr(bg);
    rect(0, 0, 256, 110, COL(12,20,31));
    rect(0, 110, 256, 82, COL(8,8,9));
    rect(0, 148, 256, 3, COL(31,31,31));
    drawCar(104, 126, COL(28,4,4));

    // bottom screen: title and button
    consoleClear();
    iprintf("\x1b[4;11HREDLINE DS");
    iprintf("\x1b[10;10H+----------+");
    iprintf("\x1b[11;10H|  START   |");
    iprintf("\x1b[12;10H+----------+");

    while (1) {
        swiWaitForVBlank();
        scanKeys();
        int down = keysDown();
        if (down & KEY_START) break;
        if (down & KEY_TOUCH) {
            touchPosition t;
            touchRead(&t);
            if (t.px >= 80 && t.px < 176 && t.py >= 80 && t.py < 104) break;
        }
    }
    consoleClear();
}

int main(void) {
    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
    int bg = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    consoleDemoInit();  // text on the bottom screen

    Car me, ai;
    resetCar(&me);
    resetCar(&ai);
    int count = 180, frame = 0, page = 0;
    const char *msg = "Hold A to rev!";

    menu(bg);

    while (1) {
        scanKeys();
        int down = keysDown(), held = keysHeld();

        if (down & KEY_START) {
            resetCar(&me);
            resetCar(&ai);
            count = 180;
            frame = 0;
            msg = "Hold A to rev!";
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
            stepCar(&me, held & KEY_A, held & KEY_Y, frame);
            if (ai.rpm > 6500 && ai.gear < 4) ai.gear++;
            stepCar(&ai, frame > 15, false, frame);
        }

        // draw into the hidden page
        swiWaitForVBlank();
        bgSetMapBase(bg, page ? 8 : 0);  // show the finished page
        page ^= 1;
        fb = (u16*)BG_BMP_RAM(page ? 8 : 0);  // draw on the other one
        rect(0, 0, 256, 110, COL(12,20,31));
        rect(0, 110, 256, 82, COL(8,8,9));
        int scroll = (me.dist / 7000) % 64;
        for (int x = -scroll; x < 256; x += 64) {
            rect(x, 148, 32, 3, COL(31,31,31));
            rect(x + 20, 80, 8, 30, COL(5,14,5));  // posts
        }
        int finishX = 88 + (FINISH - me.dist) / 6912;
        if (finishX < 256) rect(finishX, 110, 6, 82, COL(31,31,31));
        drawCar(40 + (ai.dist - me.dist) / 6912, 120, COL(4,8,28));
        drawCar(40, 160, COL(28,4,4));

        // tachometer, green = shift zone
        rect(8, 8, 160, 8, COL(3,3,3));
        rect(8 + 136, 6, 16, 12, COL(0,28,0));
        rect(8, 8, me.rpm / 50, 8, COL(31,24,0));

        // countdown lights
        if (count > 0)
            for (int i = 0; i < 3 - (count - 1) / 60; i++)
                rect(100 + i * 22, 40, 16, 16, COL(31,8,0));

        iprintf("\x1b[1;1HA: gas  R: shift  Y: nitro");
        iprintf("\x1b[2;1HSTART: restart");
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

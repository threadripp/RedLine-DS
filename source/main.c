#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define COL(r,g,b) (RGB15(r,g,b) | BIT(15))
#define METER 55296
#define CARS 20
#define PARTS 12
#define GEARS 7
#define SLOT_PRICE 200
#define SAVE_FILE "/car-saves/save.dat"
#define TEMP_FILE "/car-saves/save.tmp"
#define MAGIC 0x52444C31

typedef struct { int speed, dist, gear, rpm, launch, boost, nitro, time, pwr, top; } Car;
typedef struct { const char *name; int price, pwr, top; u16 color; } Model;
// roof x, width, height, rear slope, front slope, nose drop, wing, scoop
typedef struct { u8 rx, rw, rh, rs, fs, nose, wing, scoop; } Shape;

static const Model model[CARS] = {
    {"Starter Coupe",     0,100,100,COL(28,4,4)},   {"Rusty Hatch",     250,104,100,COL(18,10,4)},
    {"City Sprint",     500,108,104,COL(4,22,22)},  {"Boxy Sedan",      800,112,108,COL(20,20,20)},
    {"Street Fox",     1200,117,112,COL(31,16,0)},  {"Drift Kid",      1700,122,116,COL(31,31,31)},
    {"Turbo Wagon",    2300,127,120,COL(6,18,6)},   {"Canyon GT",      3000,132,125,COL(16,4,24)},
    {"Old Muscle",     4000,140,128,COL(14,2,2)},   {"Neon RS",        5200,145,134,COL(8,31,8)},
    {"Kaze Turbo",     6500,150,140,COL(31,8,18)},  {"Bulldog V8",     8000,158,144,COL(31,26,0)},
    {"Apex R",        10000,163,152,COL(4,10,31)},  {"Night Ronin",   12500,170,158,COL(10,4,16)},
    {"Falcon SS",     15500,176,166,COL(31,4,4)},   {"Vector GTR",    19000,183,174,COL(16,18,22)},
    {"Phantom X",     24000,190,182,COL(4,12,18)},  {"Comet V10",     30000,197,192,COL(0,24,31)},
    {"Tempest V12",   39000,205,205,COL(31,12,0)},  {"Redline Zero",  50000,215,220,COL(31,28,8)},
};

static const Shape shape[CARS] = {
    {12,22,8, 5, 6,2,0,0}, { 2,28,8, 1, 7,2,0,0}, { 6,26,8, 3, 8,3,0,0}, {11,24,8, 1, 2,0,0,0},
    {12,22,7, 7, 8,3,1,0}, {10,23,7, 6, 6,2,2,0}, { 2,33,8, 1, 6,1,0,0}, {11,23,6, 8, 8,3,1,0},
    {10,19,7, 4, 3,0,0,1}, { 9,27,7, 6,10,4,1,0}, {11,23,7, 6, 7,3,2,1}, { 8,21,6, 5, 4,1,1,1},
    { 9,27,6, 9,10,4,2,0}, { 7,29,6,11, 8,3,2,0}, {12,23,5, 8,10,4,1,1}, { 8,28,6,10, 9,3,2,1},
    { 7,31,5,13,12,5,0,0}, {10,27,5,10,13,5,1,0}, { 8,29,5,12,13,6,2,0}, { 6,34,4,14,15,6,2,1},
};

enum { ENGINE, TURBO, EXHAUST, INTAKE, ECU, CAMS, COOLER, WEIGHT, TIRES, NITRO, GEARBOX, CLUTCH };
static const char *partName[PARTS] = {"Engine","Turbo","Exhaust","Intake","ECU tune",
    "Camshafts","Intercooler","Weight cut","Tires","Nitro tank","Gearbox","Clutch"};
static const char *partInfo[PARTS] = {"+8% pull per stage","+7% pull per stage",
    "+2% pull per stage","+2% pull per stage","+3% pull per stage","+4% pull per stage",
    "+2% pull per stage","+4% pull per stage","longer launch boost",
    "longer nitro","+4% top speed per stage","longer shift boost"};
static const int partCost[PARTS] = {120,100,40,40,60,80,50,70,40,60,110,50};
static const int partPull[PARTS] = {8,7,2,2,3,4,2,4,0,0,0,0};
static const int stageMult[3] = {1,3,8};

static const char *distName[3] = {"1/4 mile","1/2 mile","1 mile"};
static const int meters[3] = {402,805,1609};
static const char *diffName[4] = {"Easy","Medium","Hard","Insane"};
static const int reward[4]  = {10,20,30,40};
static const int aiPull[4]  = {-25,0,25,50};
static const int aiDelay[4] = {30,15,8,2};
static const int ratio[GEARS] = {150,105,80,64,53,45,39};
static const int power[GEARS] = {150,115,90,72,58,47,38};

static u16 *fb, *subfb;
static int money = 50, car = 0, slots = 5, raceDist = 0, diff = 1, best[3];
static bool hasCar[CARS] = {true};
static u8 owned[CARS][PARTS], fitted[CARS][PARTS];
static bool canSave = false;
static const char *popup = "";
static int popTime = 0, sfx = -1, sfxTime = 0;

typedef struct {
    u32 magic;
    int money, car, slots, best[3];
    bool hasCar[CARS];
    u8 owned[CARS][PARTS], fitted[CARS][PARTS];
} Save;

/* ---------- sound ---------- */
static void sfxStop(void) {
    if (sfx >= 0) soundKill(sfx);
    sfx = -1;
    sfxTime = 0;
}
static void beep(int hz, int frames) {
    sfxStop();
    sfx = soundPlayPSG(DutyCycle_50, hz * 8, 70, 64);
    sfxTime = frames;
}
static void hiss(int frames) {
    sfxStop();
    sfx = soundPlayNoise(8000, 60, 64);
    sfxTime = frames;
}
static void sfxTick(void) {
    if (sfxTime > 0 && --sfxTime == 0) sfxStop();
}
static void showPopup(const char *text) {
    popup = text;
    popTime = 120;
    beep(150, 20);
}

/* ---------- saving ---------- */
static void saveGame(void) {
    if (!canSave) return;
    Save s = {0};
    s.magic = MAGIC;
    s.money = money; s.car = car; s.slots = slots;
    memcpy(s.best, best, sizeof best);
    memcpy(s.hasCar, hasCar, sizeof hasCar);
    memcpy(s.owned, owned, sizeof owned);
    memcpy(s.fitted, fitted, sizeof fitted);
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
    mkdir("/car-saves", 0777);
    FILE *f = fopen(SAVE_FILE, "rb");
    if (!f) f = fopen(TEMP_FILE, "rb");
    if (!f) return;
    Save s;
    bool ok = fread(&s, sizeof s, 1, f) == 1;
    fclose(f);
    if (!ok || s.magic != MAGIC || s.car < 0 || s.car >= CARS ||
        s.slots < 5 || s.slots > CARS) return;
    money = s.money; car = s.car; slots = s.slots;
    memcpy(best, s.best, sizeof best);
    memcpy(hasCar, s.hasCar, sizeof hasCar);
    memcpy(owned, s.owned, sizeof owned);
    memcpy(fitted, s.fitted, sizeof fitted);
}

/* ---------- stats ---------- */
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
static int baseGearing(int m) { return 100 + (model[m].top - 100) / 3; }
static int gearing(void) { return baseGearing(car) + 4 * fitted[car][GEARBOX]; }

/* ---------- drawing ---------- */
static void rect(int x, int y, int w, int h, u16 c) {
    if (x < 0) { w += x; x = 0; }
    if (x + w > 256) w = 256 - x;
    if (w <= 0) return;
    for (int j = y; j < y + h && j < 192; j++)
        dmaFillHalfWords(c, fb + j * 256 + x, w * 2);
}

static void panel(int x, int y, int w, int h, u16 fill, u16 edge) {
    rect(x, y, w, h, edge);
    rect(x + 2, y + 2, w - 4, h - 4, fill);
}

static void wheel(int cx, int cy, int r, u16 c) {
    for (int dy = -r; dy <= r; dy++) {
        int w = 0;
        while ((w + 1) * (w + 1) + dy * dy <= r * r + r) w++;
        rect(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
}

/* ---------- car sprites ---------- */
enum { P_NONE, P_OUT, P_BODY, P_LIGHT, P_DARK, P_GLASS, P_SHINE,
       P_TIRE, P_RIM, P_HUB, P_LAMP, P_TAIL };
static u8 pix[25][50];

static void box(int x, int y, int w, int h, int c) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (i >= -1 && i < 49 && j >= -1 && j < 24) pix[j+1][i+1] = c;
}

static void disc(int cx, int cy, int r, int c, int maxY) {
    for (int dy = -r; dy <= r && cy + dy <= maxY; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx*dx + dy*dy <= r*r + r) box(cx + dx, cy + dy, 1, 1, c);
}

static void drawCar(int x, int y, int s, int m, u16 body) {
    Shape p = shape[m];
    int h = p.rh;
    memset(pix, P_NONE, sizeof pix);

    for (int i = 0; i < h; i++) {                 // cabin and windows
        int t = h - 1 - i;
        int left = p.rx + p.rs*t/h, right = p.rx + p.rw - p.fs*t/h;
        box(left, 8 - h + i, right - left, 1, i == 0 ? P_LIGHT : P_BODY);
        if (i >= 1 && i < h - 1)
            for (int gx = left + 2; gx < right - 2; gx++)
                box(gx, 8 - h + i, 1, 1, (gx + i) % 11 < 2 ? P_SHINE : P_GLASS);
    }
    box(p.rx + p.rw/2, 8 - h, 2, h, P_BODY);      // door pillar

    for (int i = 0; i < 10; i++) {                // shaded lower body
        int cut = i < p.nose ? (p.nose - i)*2 : 0;
        box(0, 8 + i, 48 - cut, 1, i < 2 ? P_LIGHT : i < 6 ? P_BODY : P_DARK);
    }
    box(p.rx + 3, 9, 1, 7, P_DARK);               // door lines
    box(p.rx + p.rw/2 + 2, 9, 1, 7, P_DARK);
    box(p.rx + p.rw/2 - 2, 11, 3, 1, P_OUT);      // handle
    box(44, 9 + p.nose, 4, 2, P_LAMP);
    box(0, 10, 2, 3, P_TAIL);
    box(0, 15, 3, 2, P_OUT);                      // bumpers
    box(44, 15, 4, 2, P_OUT);

    if (p.wing) {
        int up = p.wing == 2 ? 4 : 2;
        box(1, 8 - up, 2, up, P_OUT);
        box(0, 8 - up, 8, 1, P_LIGHT);
    }
    if (p.scoop) box(36, 6, 6, 2, P_DARK);

    for (int i = 0; i < 2; i++) {                 // wheels
        int cx = i ? 37 : 10;
        disc(cx, 17, 6, P_OUT, 17);               // arch
        disc(cx, 17, 5, P_TIRE, 23);
        disc(cx, 17, 3, P_RIM, 23);
        for (int d = -2; d <= 2; d += 4) {        // spoke gaps
            box(cx + d, 17 + d, 1, 1, P_TIRE);
            box(cx + d, 17 - d, 1, 1, P_TIRE);
        }
        box(cx, 17, 1, 1, P_HUB);
    }

    for (int j = 0; j < 25; j++)                  // black outline
        for (int i = 0; i < 50; i++)
            if (pix[j][i] == P_NONE &&
                ((i > 0 && pix[j][i-1] > P_OUT) || (i < 49 && pix[j][i+1] > P_OUT) ||
                 (j > 0 && pix[j-1][i] > P_OUT) || (j < 24 && pix[j+1][i] > P_OUT)))
                pix[j][i] = P_OUT;

    int r = body & 31, g = (body >> 5) & 31, b = (body >> 10) & 31;
    u16 colors[] = {
        0, COL(1,1,2), body,
        COL((r+31)/2, (g+31)/2, (b+31)/2),
        COL(r*3/5, g*3/5, b*3/5),
        COL(6,12,20), COL(20,28,31), COL(4,4,5),
        COL(23,23,25), COL(31,24,0), COL(31,31,20), COL(31,2,2),
    };

    for (int j = 0; j < 25; j++)                  // draw runs of one color
        for (int i = 0; i < 50; ) {
            int c = pix[j][i], n = 1;
            while (i + n < 50 && pix[j][i+n] == c) n++;
            if (c) rect(x + (i-1)*s, y + (j-1)*s, n*s, s, colors[c]);
            i += n;
        }
}

static void bigText(int x, int y, int s, const char *text, u16 c) {
    static const char letters[] = "ACDEGILNOPRSTU0123456789";
    static const u8 font[24][7] = {
        {14,17,17,31,17,17,17},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31},{14,17,16,23,17,17,14},{31,4,4,4,4,4,31},
        {16,16,16,16,16,16,31},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},
        {31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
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
    for (int i = 0; i < 30; i++) rect((i*73) % 256, (i*37) % 90, 1, 1, COL(31,31,31));
    rect(0, 120, 256, 72, COL(6,6,7));
    for (int x = 0; x < 256; x += 48) rect(x, 174, 24, 3, COL(31,28,0));
    bigText(27, 19, 5, "REDLINE", COL(0,0,0));
    bigText(24, 16, 5, "REDLINE", COL(31,4,4));
    bigText(108, 62, 4, "DS", COL(31,31,31));
    drawCar(80, 124, 2, car, model[car].color);
}

static void roomArt(const char *name, int x, int m, int pull, int top) {
    rect(0, 0, 256, 140, COL(9,9,11));
    for (int i = 0; i < 256; i += 32) rect(i, 0, 2, 140, COL(7,7,9));
    rect(0, 140, 256, 52, COL(4,4,5));
    bigText(x, 12, 4, name, COL(31,24,0));
    drawCar(56, 70, 3, m, model[m].color);
    int a = pull * 170 / 430, b = top * 170 / 320;
    bigText(8, 147, 2, "PULL", COL(31,31,31));
    rect(76, 148, 170, 12, COL(2,2,2));
    rect(76, 148, a > 170 ? 170 : a, 12, COL(31,8,0));
    bigText(8, 170, 2, "SPEED", COL(31,31,31));
    rect(76, 171, 170, 12, COL(2,2,2));
    rect(76, 171, b > 170 ? 170 : b, 12, COL(0,24,31));
}

/* ---------- bottom screen menus ---------- */
static void subClear(void) {
    fb = subfb;
    consoleClear();
    rect(0, 0, 256, 192, COL(2,3,7));
    rect(0, 0, 256, 16, COL(8,2,2));
}
static void button(int row, bool on) {
    panel(40, row*8 - 8, 176, 24, on ? COL(24,4,4) : COL(6,7,12),
          on ? COL(31,28,0) : COL(14,15,20));
}
static void backBar(void) {
    rect(0, 176, 256, 16, COL(8,8,12));
    iprintf("\x1b[23;6HB or tap here: back");
}

static void titleText(int choice) {
    static const char *item[4] = {"RACE","GARAGE","PARTS SHOP","CAR SHOP"};
    subClear();
    for (int i = 0; i < 4; i++) {
        button(3 + i*5, choice == i);
        iprintf("\x1b[%d;11H%s", 3 + i*5, item[i]);
    }
    iprintf("\x1b[0;1HMoney: $%d", money);
    if (!canSave) iprintf("\x1b[23;2HSaving unavailable!");
}

static void setupText(int row) {
    subClear();
    iprintf("\x1b[0;1HRACE SETUP");
    for (int i = 0; i < 3; i++) button(5 + i*5, row == i);
    iprintf("\x1b[5;9H< %s >", distName[raceDist]);
    iprintf("\x1b[10;9H< %s >", diffName[diff]);
    iprintf("\x1b[15;14HGO!");
    iprintf("\x1b[19;1HWin prize: $%d", reward[diff]);
    if (best[raceDist])
        iprintf("\x1b[20;1HBest: %d.%02d s", best[raceDist]/60, (best[raceDist]%60)*100/60);
    backBar();
}

static void partText(bool shop, int sel) {
    subClear();
    rect(0, (3 + sel)*8, 256, 8, COL(20,4,4));
    iprintf("\x1b[0;1H%s", model[car].name);
    iprintf("\x1b[1;1HMoney: $%d", money);
    for (int i = 0; i < PARTS; i++) {
        int y = 3 + i, s = owned[car][i];
        iprintf("\x1b[%d;1H%s", y, partName[i]);
        if (shop) {
            if (s == 3) iprintf("\x1b[%d;19HMAXED", y);
            else iprintf("\x1b[%d;19HS%d $%d", y, s + 1, partCost[i]*stageMult[s]);
        }
        for (int k = 0; k < 3 && !shop; k++)   // stage lights
            rect(160 + k*20, y*8 + 1, 16, 6, k < fitted[car][i] ? COL(0,30,6) :
                 k < s ? COL(16,16,16) : COL(5,5,8));
    }
    iprintf("\x1b[16;1H%s", partInfo[sel]);
    if (shop) iprintf("\x1b[18;1HA / tap twice: buy");
    else {
        iprintf("\x1b[18;1HA / tap twice: change stage");
        iprintf("\x1b[19;1HL/R: switch car   Gears: %d", GEARS);
        if (car) iprintf("\x1b[21;1HSELECT+X: sell for $%d", model[car].price/2);
    }
    backBar();
}

static void carText(int sel) {
    subClear();
    int first = sel / 10 * 10;
    rect(0, (3 + sel - first)*8, 256, 8, COL(20,4,4));
    iprintf("\x1b[0;1HCAR SHOP   Money: $%d", money);
    for (int i = first; i < first + 10; i++) {
        int y = 3 + i - first;
        iprintf("\x1b[%d;1H%s", y, model[i].name);
        if (i == car) iprintf("\x1b[%d;20HDRIVING", y);
        else if (hasCar[i]) iprintf("\x1b[%d;20HOWNED", y);
        else iprintf("\x1b[%d;20H$%d", y, model[i].price);
    }
    iprintf("\x1b[14;1HPage %d/2  (Left/Right)", sel/10 + 1);
    iprintf("\x1b[16;1HSlots used: %d/%d", carCount(), slots);
    if (slots < CARS) {
        rect(0, 152, 256, 8, COL(4,12,6));
        iprintf("\x1b[19;1HY / tap here: +1 slot $%d", SLOT_PRICE);
    }
    iprintf("\x1b[21;1HA / tap twice: buy or drive");
    backBar();
}

// screens: 0 title, 1 garage, 2 parts shop, 3 race setup, 4 car shop
static void menu(int bg) {
    int choice = 0, sel = 0, row = 2, screen = 0;
    bool redraw = true;

    while (1) {
        swiWaitForVBlank();
        sfxTick();
        if (popTime > 0 && --popTime == 0) redraw = true;
        if (redraw) {
            bgSetMapBase(bg, 0);
            fb = (u16*)BG_BMP_RAM(0);
            int pull = model[car].pwr * (100 + pullBonus()) / 100;
            int top = 8000 * gearing() / 100 / ratio[GEARS - 1];
            if (screen == 0) { titleArt(); titleText(choice); }
            else if (screen == 1) { roomArt("GARAGE", 58, car, pull, top); partText(false, sel); }
            else if (screen == 2) { roomArt("PARTS", 70, car, pull, top); partText(true, sel); }
            else if (screen == 3) { roomArt("RACE", 82, car, pull, top); setupText(row); }
            else {
                roomArt("CARS", 82, sel, model[sel].pwr,
                        8000 * baseGearing(sel) / 100 / ratio[GEARS - 1]);
                carText(sel);
            }
            if (popTime > 0) {
                fb = subfb;
                rect(0, 16, 256, 8, COL(31,0,0));
                iprintf("\x1b[2;1H%s", popup);
            }
            redraw = false;
        }

        scanKeys();
        int down = keysDown();
        if (!down) continue;
        touchPosition t = {0};
        if (down & KEY_TOUCH) touchRead(&t);
        redraw = true;
        beep(700, 3);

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
            int tapped = screen == 4 ? sel/10*10 + line : line;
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
                else { money -= SLOT_PRICE; slots++; changed = true; beep(1200, 12); }
            }
            if (use) {
                if (hasCar[sel]) { car = sel; changed = true; }
                else if (carCount() >= slots) showPopup("You don't have enough slots!");
                else if (money < model[sel].price) showPopup("You don't have enough money!");
                else {
                    money -= model[sel].price;
                    hasCar[sel] = true;
                    car = sel;
                    changed = true;
                    beep(1200, 12);
                }
            }
        } else if (screen == 2) {
            int s = owned[car][sel];
            if (use && s < 3) {
                int cost = partCost[sel] * stageMult[s];
                if (money < cost) showPopup("You don't have enough money!");
                else {
                    money -= cost;
                    owned[car][sel] = fitted[car][sel] = s + 1;
                    changed = true;
                    beep(1200, 12);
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
    sfxStop();
}

/* ---------- race ---------- */
static void resetCar(Car *c, int top) {
    *c = (Car){0};
    c->rpm = 1000;
    c->nitro = 90;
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

static void dashStatic(void) {
    subClear();
    iprintf("\x1b[0;1H%s - %s", distName[raceDist], diffName[diff]);
    iprintf("\x1b[5;25HGEAR");
    iprintf("\x1b[9;1HNITRO");
    panel(196, 48, 48, 50, COL(1,1,3), COL(14,15,20));
    iprintf("\x1b[22;1HA gas   R shift   Y nitro");
    iprintf("\x1b[23;1HSTART retry   SELECT menu");
}

static void dashUpdate(const Car *me, const Car *ai, int finish) {
    fb = subfb;
    int lit = me->rpm / 400;                     // 20 rev lights
    for (int i = 0; i < 20; i++) {
        u16 on = i >= 19 ? COL(31,0,0) : i >= 17 ? COL(0,31,0) : COL(31,24,0);
        u16 off = i >= 17 && i < 19 ? COL(0,9,0) : COL(5,5,8);
        rect(8 + i*12, 24, 10, 16, i < lit ? on : off);
    }
    static int lastGear = -1;
    char g[2] = {'1' + me->gear, 0};
    if (me->gear != lastGear || me->speed == 0) {
        rect(200, 52, 40, 42, COL(1,1,3));
        bigText(205, 52, 6, g, COL(31,31,31));
        lastGear = me->gear;
    }
    int n = me->nitro * 140 / 225;
    rect(56, 72, n, 8, COL(0,20,31));
    rect(56 + n, 72, 140 - n, 8, COL(5,5,8));

    rect(0, 108, 256, 24, COL(2,3,7));           // progress to finish
    rect(12, 119, 224, 3, COL(14,14,16));
    for (int i = 0; i < 12; i++)
        rect(236 + (i % 2)*4, 108 + i*2, 4, 2, COL(31,31,31));
    int a = me->dist / (finish / 216), b = ai->dist / (finish / 216);
    if (a > 216) a = 216;
    if (b > 216) b = 216;
    wheel(12 + a, 113, 5, model[car].color);
    wheel(12 + b, 127, 5, COL(4,8,28));

    int left = (finish - me->dist) / METER;
    iprintf("\x1b[2;1HRPM %5d", me->rpm);
    iprintf("\x1b[7;1HSPEED %4d km/h", me->speed >> 8);
    iprintf("\x1b[12;1HFINISH IN %5d m", left > 0 ? left : 0);
}

int main(void) {
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankB(VRAM_B_MAIN_BG_0x06020000);
    vramSetBankC(VRAM_C_SUB_BG_0x06200000);
    int bg = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    consoleInit(NULL, 0, BgType_Text4bpp, BgSize_T_256x256, 8, 0, false, true);
    int sub = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 2, 0);
    bgSetPriority(sub, 3);
    subfb = bgGetGfxPtr(sub);
    soundEnable();
    loadGame();

    Car me, ai;
    int count = 0, frame = 0, page = 0, finish = 0, engine = -1;
    bool inMenu = true, restart = false;
    const char *msg = "";

    while (1) {
        if (inMenu) {
            if (engine >= 0) soundKill(engine);
            engine = -1;
            sfxStop();
            menu(bg);
            inMenu = false;
            restart = true;
            page = 0;
        }

        scanKeys();
        int down = keysDown(), held = keysHeld();
        if (down & KEY_SELECT) { inMenu = true; continue; }

        if (restart || (down & KEY_START)) {
            resetCar(&me, gearing());
            resetCar(&ai, baseGearing(car));
            me.nitro = 90 + 45 * fitted[car][NITRO];
            finish = meters[raceDist] * METER;
            count = 180;
            frame = 0;
            msg = "Hold A to rev!";
            restart = false;
            dashStatic();
            if (engine < 0) engine = soundPlayPSG(DutyCycle_25, 160, 50, 64);
        }

        if (count > 0) {
            me.rpm += (held & KEY_A) ? 150 : -150;
            if (me.rpm > 8000) me.rpm = 7600;
            if (me.rpm < 1000) me.rpm = 1000;
            if (count % 60 == 0) beep(440, 10);
            if (--count == 0) {
                bool good = me.rpm >= 4000 && me.rpm <= 5500;
                me.launch = good ? me.rpm : 2000;
                if (good) me.boost = 45 + 20 * fitted[car][TIRES];
                msg = good ? "GREAT LAUNCH!" : "GO!";
                beep(880, 25);
            }
        } else {
            frame++;
            if ((down & KEY_R) && me.gear < GEARS - 1) {
                if (me.rpm >= 6800 && me.rpm <= 7600) {
                    me.boost = 30 + 10 * fitted[car][CLUTCH];
                    msg = "PERFECT SHIFT!";
                    beep(1500, 6);
                } else {
                    msg = me.rpm < 6800 ? "Early shift" : "Late shift";
                    hiss(6);
                }
                me.gear++;
            }
            if ((down & KEY_Y) && me.nitro > 0) hiss(30);
            bool racing = !me.time;
            stepCar(&me, held & KEY_A, held & KEY_Y, pullBonus(), finish, frame);
            if (racing && me.time) {
                if (!best[raceDist] || me.time < best[raceDist]) best[raceDist] = me.time;
                if (!ai.time) { money += reward[diff]; beep(1320, 45); }
                else beep(200, 45);
                saveGame();
            }
            if (ai.rpm > 7000 && ai.gear < GEARS - 1) ai.gear++;
            stepCar(&ai, frame > aiDelay[diff], diff == 3 && ai.gear > 0,
                    aiPull[diff], finish, frame);
        }
        sfxTick();
        soundSetFreq(engine, me.rpm * 8 / 45);
        soundSetVolume(engine, (held & KEY_A) ? 55 : 25);

        swiWaitForVBlank();
        bgSetMapBase(bg, page ? 8 : 0);
        page ^= 1;
        fb = (u16*)BG_BMP_RAM(page ? 8 : 0);
        rect(0, 0, 256, 110, COL(12,20,31));
        int far = (me.dist / 40000) % 64;
        for (int x = -far; x < 256; x += 64) {   // skyline
            rect(x, 60, 28, 50, COL(9,12,20));
            rect(x + 32, 80, 24, 30, COL(7,10,17));
        }
        rect(0, 110, 256, 82, COL(8,8,9));
        int scroll = (me.dist / 7000) % 64;
        for (int x = -scroll; x < 256; x += 64) {
            rect(x, 148, 32, 3, COL(31,31,31));
            rect(x + 20, 92, 4, 18, COL(4,4,4));
        }
        int finishX = 88 + (finish - me.dist) / 6912;
        if (finishX < 256)
            for (int i = 0; i < 20; i++)
                rect(finishX + (i % 2)*4, 110 + i*4, 4, 4, COL(31,31,31));
        drawCar(40 + (ai.dist - me.dist) / 6912, 122, 1, car, COL(4,8,28));
        drawCar(40, 160, 1, car, model[car].color);
        if (count > 0)
            for (int i = 0; i < 3 - (count - 1) / 60; i++)
                wheel(104 + i*24, 36, 8, COL(31,8,0));

        dashUpdate(&me, &ai, finish);
        iprintf("\x1b[18;1H%-28s", msg);
        if (me.time) {
            iprintf("\x1b[20;1HTime: %d.%02d s ", me.time/60, (me.time%60)*100/60);
            if (!ai.time || me.time <= ai.time) iprintf("WIN +$%d", reward[diff]);
            else iprintf("YOU LOSE");
        }
    }
}

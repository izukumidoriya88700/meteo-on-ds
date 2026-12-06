#include "common.h"
#include "lang.h"
#include "font_custom.h"
#include "colors.h"
#include <wfc.h>
#include <math.h>

// exported by libnds but missing from the public header
bool consolePrintChar(PrintConsole* console, char c);

static const u16 palData[32] = {
	RGB15(0, 0, 0),        // 0 black
	RGB15(31, 31, 31),     // 1 white
	RGB15(26, 28, 31),     // 2 light gray
	RGB15(17, 19, 24),     // 3 mid gray
	RGB15(8, 10, 15),      // 4 dark gray
	RGB15(1, 2, 6),        // 5 navy (night)
	RGB15(3, 5, 11),       // 6 night blue
	RGB15(7, 14, 26),      // 7 sky blue
	RGB15(17, 24, 38),     // 8 light blue
	RGB15(28, 30, 31),     // 9 pale
	RGB15(31, 26, 6),      // 10 sun yellow
	RGB15(31, 18, 3),      // 11 orange
	RGB15(9, 11, 17),      // 12 slate (rain)
	RGB15(16, 18, 23),     // 13 steel
	RGB15(30, 30, 31),     // 14 cloud white
	RGB15(21, 23, 26),     // 15 cloud gray
	RGB15(9, 5, 21),       // 16 purple (storm)
	RGB15(14, 10, 28),     // 17 light purple
	RGB15(8, 24, 14),      // 18 green
	RGB15(30, 8, 8),       // 19 red
	RGB15(12, 26, 30),     // 20 cyan
	RGB15(4, 8, 20),       // 21 deep blue
};

// ============================================================
// top screen bitmap layer
// ============================================================
static u8* fb = NULL;

static inline void px(int x, int y, u8 c) {
	if (x >= 0 && x < 256 && y >= 0 && y < 192) fb[y * 256 + x] = c;
}

void tClear(void) {
	if (!fb) return;
	memset(fb, 0, 256 * 192);
}

void tPixel(int x, int y, u8 color) {
	px(x, y, color);
}

void tRect(int x, int y, int w, int h, u8 color) {
	for (int j = y; j < y + h; j++)
		for (int i = x; i < x + w; i++)
			px(i, j, color);
}

void tGrad(int y0, int y1, u8 c0, u8 c1) {
	for (int y = y0; y < y1; y++) {
		int t = (y1 > y0) ? (y - y0) * 256 / (y1 - y0) : 0;
		// blend palette colors in RGB space
		u16 a = palData[c0], b = palData[c1];
		int r0 = a & 31, g0 = (a >> 5) & 31, b0 = (a >> 10) & 31;
		int r1 = b & 31, g1 = (b >> 5) & 31, b1 = (b >> 10) & 31;
		u8 c = RGB15(r0 + (r1 - r0) * t / 256, g0 + (g1 - g0) * t / 256, b0 + (b1 - b0) * t / 256);
		for (int x = 0; x < 256; x++) px(x, y, c);
	}
}

void tHLine(int x0, int x1, int y, u8 color) {
	for (int x = x0; x <= x1; x++) px(x, y, color);
}

void tVLine(int x, int y0, int y1, u8 color) {
	for (int y = y0; y <= y1; y++) px(x, y, color);
}

void tCircle(int cx, int cy, int r, u8 color) {
	for (int y = -r; y <= r; y++) {
		int w = (int)(0.5f + sqrtf((float)(r * r - y * y)));
		for (int x = -w; x <= w; x++) px(cx + x, cy + y, color);
	}
}

static void thickLine(int x0, int y0, int x1, int y1, int w, u8 color) {
	int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
	int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	int hw = w / 2;
	while (1) {
		tRect(x0 - hw, y0 - hw, w, w, color);
		if (x0 == x1 && y0 == y1) break;
		int e2 = 2 * err;
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
	}
}

// ---------- utf8 -> font codepage ----------
int utf8ToFont(const unsigned char* in, unsigned char* out, int outMax) {
	static const struct { unsigned short cp; unsigned char glyph; } map[] = {
		{0xE0, 0x81}, {0xE1, 0x80}, {0xE2, 0x82}, {0xE3, 0x96}, {0xE4, 0x83},
		{0xE5, 0x99}, {0xE8, 0x85}, {0xE9, 0x84}, {0xEA, 0x86}, {0xEB, 0x87},
		{0xEC, 0x89}, {0xED, 0x88}, {0xEE, 0x8A}, {0xEF, 0x8B},
		{0xF2, 0x8D}, {0xF3, 0x8C}, {0xF4, 0x8E}, {0xF5, 0x97}, {0xF6, 0x8F},
		{0xF9, 0x91}, {0xFA, 0x90}, {0xFB, 0x92}, {0xFC, 0x93}, {0xFD, 0x80},
		{0xE7, 0x94}, {0xF1, 0x95}, {0xDF, 0x9B}, {0xE6, 0x98}, {0xF8, 0x9A},
		{0xB0, 0xF8}, {0xB7, 0xFA},
		{0xC0, 0xA1}, {0xC1, 0xA0}, {0xC2, 0xA2}, {0xC4, 0xA3},
		{0xC8, 0xA5}, {0xC9, 0xA4}, {0xCA, 0xA6}, {0xCB, 0xA7},
		{0xCC, 0x88}, {0xCF, 0xA9},
		{0xD2, 0xAA}, {0xD3, 0xA8}, {0xD4, 0xAB}, {0xD6, 0xAC},
		{0xD9, 0xAD}, {0xDA, 0x80}, {0xDB, 0xAE}, {0xDC, 0x93},
		{0xC7, 0xAF}, {0xD1, 0xB5}, {0xC5, 0xB6}, {0xC6, 0xB7}, {0xD8, 0xB8},
		{0xAB, '<'}, {0xBB, '>'}, {0xD7, 'x'}, {0xF7, '/'},
		{0x2600, 0xCC}, {0x2601, 0xCD}, {0x2602, 0xCE}, {0x2603, 0xCF},
		{0x26A1, 0xD0}, {0x2248, 0xD1}, {0x263E, 0xD2}, {0x263D, 0xD2},
		{0x2500, 0xC4}, {0x2502, 0xB3}, {0x250C, 0xDA}, {0x2510, 0xBF},
		{0x2514, 0xC0}, {0x2518, 0xD9}, {0x251C, 0xC3}, {0x2524, 0xB4},
		{0x252C, 0xC2}, {0x2534, 0xC1}, {0x253C, 0xC5},
		{0x2588, 0xDB}, {0x2584, 0xDC}, {0x2580, 0xDF},
		{0x25B2, 0x1E}, {0x25BC, 0x1F}, {0x2191, 0x18}, {0x2193, 0x19},
		{0x2192, 0x1A}, {0x2190, 0x1B},
		{0x2019, '\''}, {0x2018, '\''}, {0x201C, '"'}, {0x201D, '"'},
		{0x2026, '.'}, {0x2013, '-'}, {0x2014, '-'}, {0xA0, ' '},
	};
	int o = 0;
	while (*in && o < outMax - 1) {
		unsigned cp = *in;
		int len = 1;
		if (cp >= 0xF0) { cp = (cp & 7) << 18; len = 4; }
		else if (cp >= 0xE0) { cp = (cp & 15) << 12; len = 3; }
		else if (cp >= 0xC0) { cp = (cp & 31) << 6; len = 2; }
		for (int i = 1; i < len; i++) {
			if ((in[i] & 0xC0) != 0x80) { len = 0; break; }
			cp |= (unsigned)(in[i] & 0x3F) << (6 * (len - 1 - i));
		}
		if (!len) { out[o++] = '?'; in++; continue; }
		in += len;

		unsigned char g = '?';
		if (cp < 128) g = (unsigned char)cp;
		else {
			for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
				if (map[i].cp == cp) { g = map[i].glyph; break; }
			}
		}
		out[o++] = g;
	}
	out[o] = 0;
	return o;
}

void tText(int x, int y, const char* utf8, u8 color, int scale) {
	unsigned char buf[256];
	utf8ToFont((const unsigned char*)utf8, buf, sizeof(buf));
	for (int ci = 0; buf[ci]; ci++) {
		const unsigned char* g = &font_custom_bin[buf[ci] * 8];
		for (int r = 0; r < 8; r++) {
			unsigned char bits = g[r];
			if (!bits) continue;
			for (int c = 0; c < 8; c++) {
				if (bits & (0x80 >> c)) {
					if (scale == 1) px(x + c, y + r, color);
					else tRect(x + c * scale, y + r * scale, scale, scale, color);
				}
			}
		}
		x += 8 * scale;
	}
}

int tTextW(const char* utf8, int scale) {
	unsigned char buf[256];
	int n = utf8ToFont((const unsigned char*)utf8, buf, sizeof(buf));
	return n * 8 * scale;
}

void tTextC(int y, const char* utf8, u8 color, int scale) {
	tText((256 - tTextW(utf8, scale)) / 2, y, utf8, color, scale);
}

void drawWifiBars(int x, int y, int level, u8 color) {
	static const int h[4] = { 0, 5, 9, 13 };
	for (int i = 0; i < 3; i++) {
		int bh = (level > i) ? h[i + 1] : 3;
		tRect(x + i * 5, y + 13 - bh, 3, bh, color);
	}
}

// ---------- weather icons ----------
static void iconCloud(int x, int y, int s, u8 color) {
	int u = s;
	tCircle(x + 5 * u / 2, y + 9 * u / 2, 3 * u / 2, color);
	tCircle(x + 8 * u / 2, y + 7 * u / 2, 4 * u / 2, color);
	tCircle(x + 11 * u / 2, y + 9 * u / 2, 3 * u / 2, color);
	tRect(x + 2 * u, y + 8 * u, 10 * u, 3 * u, color);
}

static void iconSun(int cx, int cy, int s, u8 color) {
	int r = 4 * s;
	tCircle(cx, cy, r, color);
	for (int i = 0; i < 8; i++) {
		float a = i * 3.14159f / 4.0f;
		int x0 = cx + (int)(cosf(a) * (r + s));
		int y0 = cy + (int)(sinf(a) * (r + s));
		int x1 = cx + (int)(cosf(a) * (r + 3 * s));
		int y1 = cy + (int)(sinf(a) * (r + 3 * s));
		thickLine(x0, y0, x1, y1, s + 1, color);
	}
}

void drawWeatherIcon(int cond, int isDay, int x, int y, int s, u8 bgColor) {
	switch (cond) {
		case C_CLEAR:
			if (isDay) {
				iconSun(x + 24, y + 24, s, P_SUN);
			} else {
				tCircle(x + 24, y + 22, 7 * s, P_WHITE);
				tCircle(x + 24 + 4 * s, y + 22 - 3 * s, 7 * s, bgColor);
			}
			break;
		case C_PARTLY:
			iconSun(x + 30, y + 14, s - 1 > 0 ? s - 1 : 1, P_SUN);
			iconCloud(x, y + 16, s, P_WHITE);
			break;
		case C_CLOUDY:
			iconCloud(x, y + 8, s, P_CGRAY);
			iconCloud(x + 6 * s, y + 14, s, P_WHITE);
			break;
		case C_OVERCAST:
			iconCloud(x + 2 * s, y + 4, s, P_CGRAY);
			iconCloud(x, y + 14, s, P_MGRAY);
			break;
		case C_FOG:
			iconCloud(x, y + 4, s, P_STEEL);
			for (int i = 0; i < 3; i++)
				tRect(x + 2 * s, y + (13 + i * 3) * s, 12 * s, s, P_MGRAY);
			break;
		case C_DRIZZLE:
			iconCloud(x, y, s, P_STEEL);
			for (int i = 0; i < 4; i++)
				tRect(x + (3 + i * 3) * s, y + (13 + (i & 1) * 2) * s, s, 2 * s, P_CYAN);
			break;
		case C_RAIN:
		case C_FREEZE:
			iconCloud(x, y, s, P_STEEL);
			for (int i = 0; i < 4; i++)
				thickLine(x + (3 + i * 3) * s, y + 13 * s, x + (2 + i * 3) * s, y + 17 * s, s, P_LBLUE);
			if (cond == C_FREEZE) tRect(x + 4 * s, y + 18 * s, 10 * s, s, P_WHITE);
			break;
		case C_SHOWERS:
			iconCloud(x, y, s, P_MGRAY);
			for (int i = 0; i < 4; i++)
				thickLine(x + (3 + i * 3) * s, y + 13 * s, x + (2 + i * 3) * s, y + 16 * s, s, P_CYAN);
			break;
		case C_SNOW:
			iconCloud(x, y, s, P_STEEL);
			for (int i = 0; i < 5; i++) {
				int dx = (3 + i * 3) * s, dy = (14 + (i & 1) * 3) * s;
				tRect(x + dx, y + dy, s, 3 * s, P_WHITE);
				tRect(x + dx - s, y + dy + s, 3 * s, s, P_WHITE);
			}
			break;
		case C_STORM:
			iconCloud(x, y, s, P_DGRAY);
			thickLine(x + 9 * s, y + 11 * s, x + 6 * s, y + 15 * s, s + 1, P_SUN);
			thickLine(x + 6 * s, y + 15 * s, x + 9 * s, y + 15 * s, s + 1, P_SUN);
			thickLine(x + 9 * s, y + 15 * s, x + 6 * s, y + 19 * s, s + 1, P_SUN);
			break;
		case C_HAIL:
			iconCloud(x, y, s, P_MGRAY);
			for (int i = 0; i < 4; i++)
				tCircle(x + (3 + i * 3) * s, y + (15 + (i & 1) * 2) * s, s, P_WHITE);
			break;
	}
}

// ============================================================
// bottom screen console
// ============================================================
static PrintConsole bottomConsole;

static void loadConsoleFont(void) {
	// build 4bpp tiles from the 1bpp custom font, directly in VRAM
	u8* tileMem = (u8*)bgGetGfxPtr(bottomConsole.bgId);
	if (!tileMem) return;
	for (int g = 0; g < 256; g++) {
		u8* dst = tileMem + g * 32;
		const unsigned char* src = &font_custom_bin[g * 8];
		memset(dst, 0, 32);
		for (int r = 0; r < 8; r++) {
			unsigned char bits = src[r];
			for (int c = 0; c < 8; c++) {
				if (bits & (0x80 >> c)) {
					dst[r * 4 + (c >> 1)] |= (c & 1) ? 0x10 : 0x01;
				}
			}
		}
	}
	ConsoleFont font;
	font.gfx = (u16*)tileMem;
	font.pal = NULL;
	font.numColors = 16;
	font.bpp = 4;
	font.asciiOffset = 0;
	font.numChars = 256;
	font.convertSingleColor = false;
	consoleSetFont(&bottomConsole, &font);
}

void uiInit(void) {
	// top screen: 8bpp bitmap
	videoSetMode(MODE_0_2D | DISPLAY_BG3_ACTIVE);
	vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
	int bgTop = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
	bgSetPriority(bgTop, 3);
	fb = (u8*)bgGetGfxPtr(bgTop);
	for (int i = 0; i < 32; i++) BG_PALETTE[i] = palData[i];
	tClear();

	// bottom screen: console
	videoSetModeSub(MODE_0_2D | DISPLAY_BG0_ACTIVE);
	vramSetBankC(VRAM_C_SUB_BG_0x06200000);
	consoleInit(&bottomConsole, 0, BgType_Text4bpp, BgSize_T_256x256, 22, 0, false, false);
	loadConsoleFont();
	BG_PALETTE_SUB[0] = RGB15(2, 3, 7);
	BG_PALETTE_SUB[1] = RGB15(30, 30, 31);
	BG_PALETTE_SUB[15] = RGB15(16, 18, 23);
	consoleSelect(&bottomConsole);
}

void conClear(void) {
	printf("\x1b[2J");
}

void conText(int x, int y, const char* utf8) {
	unsigned char buf[128];
	utf8ToFont((const unsigned char*)utf8, buf, sizeof(buf));
	printf("\x1b[%d;%dH%s", y + 1, x + 1, buf);
}

void conTextC(int x, int y, const char* utf8, u8 color) {
	(void)color;
	conText(x, y, utf8);
}

void conBox(int x, int y, int w, int h) {
	printf("\x1b[%d;%dH", y + 1, x + 1);
	consolePrintChar(&bottomConsole, 0xDA);
	for (int i = 0; i < w - 2; i++) consolePrintChar(&bottomConsole, 0xC4);
	consolePrintChar(&bottomConsole, 0xBF);
	for (int j = 1; j < h - 1; j++) {
		printf("\x1b[%d;%dH", y + j + 1, x + 1);
		consolePrintChar(&bottomConsole, 0xB3);
		printf("\x1b[%d;%dH", y + j + 1, x + w);
		consolePrintChar(&bottomConsole, 0xB4);
	}
	printf("\x1b[%d;%dH", y + h, x + 1);
	consolePrintChar(&bottomConsole, 0xC0);
	for (int i = 0; i < w - 2; i++) consolePrintChar(&bottomConsole, 0xC4);
	consolePrintChar(&bottomConsole, 0xD9);
}

// ============================================================
// touch buttons
// ============================================================
#define MAX_BTNS 24
static struct { int x, y, w, h; } btns[MAX_BTNS];
static int nBtns = 0;
static bool lastTouch = false;
static touchPosition lastTp;

int conButton(int x, int y, int w, const char* label) {
	if (nBtns >= MAX_BTNS) return -1;
	int id = nBtns++;
	btns[id].x = x; btns[id].y = y; btns[id].w = w; btns[id].h = 3;

	conBox(x, y, w, 3);
	char center[40];
	snprintf(center, sizeof(center), "%s", label);
	int len = strlen(label);
	int cx = x + (w - len) / 2;
	if (cx < x + 1) cx = x + 1;
	conText(cx, y + 1, center);
	return id;
}

void uiFrameStart(void) {
	nBtns = 0;
}

int uiButtonTouch(void) {
	if (nBtns == 0) return -1;
	if (!(keysHeld() & KEY_TOUCH)) { lastTouch = false; return -1; }
	// edge: require new press or move onto a button
	int cx = lastTp.px / 8, cy = lastTp.py / 8;
	for (int i = 0; i < nBtns; i++) {
		if (cx >= btns[i].x && cx < btns[i].x + btns[i].w &&
			cy >= btns[i].y && cy < btns[i].y + btns[i].h) {
			if (!lastTouch) {
				lastTouch = true;
				return i;
			}
			return -1;
		}
	}
	lastTouch = false;
	return -1;
}

void uiFrameEnd(void) {
	// touch state bookkeeping happens in uiPollTouch
}

void uiPollTouch(touchPosition tp) {
	if (!(keysHeld() & KEY_TOUCH)) lastTouch = false;
	lastTp = tp;
}

// generic region tap check (for lists etc.)
bool uiTapIn(int x, int y, int w, int h) {
	if (!(keysHeld() & KEY_TOUCH)) return false;
	if (lastTouch) return false; // only new taps; caller must acknowledge
	int cx = lastTp.px / 8, cy = lastTp.py / 8;
	return cx >= x && cx < x + w && cy >= y && cy < y + h;
}

void uiAckTap(void) {
	lastTouch = true;
}

// ============================================================
// on-screen keyboard (blocking)
// ============================================================
static const char* kbRowsLower[3] = { "1234567890", "qwertyuiop", "asdfghjkl" };
static const char* kbRowsSym[3] = { "!\"#$%&'()", "*+,-./:;<", "=>?@[\\]^" };

static void kbDrawKey(int x, int y, int w, const char* label, bool inv) {
	conBox(x, y, w, 3);
	int len = strlen(label);
	int cx = x + (w - len) / 2;
	if (cx < x + 1) cx = x + 1;
	conText(cx, y + 1, label);
	(void)inv;
}

int uiKeyboard(char* out, int maxLen, const char* title) {
	int len = 0;
	out[0] = 0;
	bool sym = false;
	bool upper = false;

	int res = -1;
	while (res == -1) {
		swiWaitForVBlank();
		scanKeys();
		touchPosition tp;
		touchRead(&tp);
		u32 pressed = keysDown();
		if (pressed & KEY_B) { res = 0; break; }

		conClear();
		conText(0, 0, title);
		// input line with cursor
		char line[80];
		snprintf(line, sizeof(line), "%s%s", out, "_");
		if (len > 28) snprintf(line, sizeof(line), "...%s%s", out + len - 24, "_");
		conText(0, 2, line);
		conText(0, 3, "\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4");

		const char** rows = sym ? kbRowsSym : kbRowsLower;
		int baseY = 5;
		// rows 0-2 : 10 keys
		for (int r = 0; r < 3; r++) {
			int n = strlen(rows[r]);
			int x0 = (32 - n * 3) / 2;
			for (int k = 0; k < n; k++) {
				char lbl[4] = { 0, 0, 0, 0 };
				char ch = rows[r][k];
				if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
				if (sym && upper && ch >= '2' && ch <= '9') { /* keep */ }
				lbl[0] = ch;
				kbDrawKey(x0 + k * 3, baseY + r * 3, 3, lbl, false);
			}
		}
		// row 3: shift + 7 letters + del
		int r3y = baseY + 9;
		kbDrawKey(1, r3y, 4, sym ? "abc" : "#+", false);
		const char* low3 = sym ? "_`{|}~" : "zxcvbnm";
		for (int k = 0; k < 6; k++) {
			char lbl[4] = { 0, 0, 0, 0 };
			char ch = low3[k];
			if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
			lbl[0] = ch;
			kbDrawKey(6 + k * 3, r3y, 3, lbl, false);
		}
		kbDrawKey(25, r3y, 6, "<--", false);
		// row 4: space / ok
		int r4y = r3y + 3;
		kbDrawKey(1, r4y, 8, upper ? "abc" : "ABC", false);
		kbDrawKey(10, r4y, 12, "___", false);
		kbDrawKey(23, r4y, 8, "OK", false);

		// input handling
		int cx = tp.px / 8, cy = tp.py / 8;
		bool touched = (keysHeld() & KEY_TOUCH) != 0;
		if (touched) {
			// digits/letters rows
			for (int r = 0; r < 3 && res == -1; r++) {
				int n = strlen(rows[r]);
				int x0 = (32 - n * 3) / 2;
				int ky = baseY + r * 3;
				if (cy >= ky && cy < ky + 3) {
					for (int k = 0; k < n; k++) {
						if (cx >= x0 + k * 3 && cx < x0 + k * 3 + 3) {
							if (len < maxLen - 1) {
								char ch = rows[r][k];
								if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
								out[len++] = ch;
								out[len] = 0;
							}
							res = -2; // redraw
							break;
						}
					}
				}
			}
			// row 3
			if (res == -1 && cy >= r3y && cy < r3y + 3) {
				if (cx >= 1 && cx < 5) { sym = !sym; res = -2; }
				else if (cx >= 25) { if (len > 0) out[--len] = 0; res = -2; }
				else if (cx >= 6 && cx < 24) {
					int k = (cx - 6) / 3;
					if (k >= 0 && k < 6 && len < maxLen - 1) {
						char ch = low3[k];
						if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
						out[len++] = ch;
						out[len] = 0;
					}
					res = -2;
				}
			}
			// row 4
			if (res == -1 && cy >= r4y && cy < r4y + 3) {
				if (cx >= 1 && cx < 9) { upper = !upper; res = -2; }
				else if (cx >= 10 && cx < 22) { if (len < maxLen - 1) { out[len++] = ' '; out[len] = 0; } res = -2; }
				else if (cx >= 23) { res = 1; }
			}
			if (res == -2) { res = -1; }
			// wait for finger release (no key repeat)
			while ((keysHeld() & KEY_TOUCH) && pmMainLoop()) {
				swiWaitForVBlank();
				scanKeys();
			}
			scanKeys();
			touchRead(&tp);
		}
	}
	conClear();
	if (res == 0) out[0] = 0;
	return res;
}

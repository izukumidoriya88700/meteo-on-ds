#include "common.h"
#include "lang.h"
#include "font_custom.h"
#include "colors.h"
#include <wfc.h>
#include <math.h>

// Frutiger Aero palette: light glass blues, glossy whites, vivid accents
static const u16 palData[32] = {
	RGB15(0, 0, 0),        // 0 black
	RGB15(31, 31, 31),     // 1 white
	RGB15(23, 26, 30),     // 2 light silver
	RGB15(14, 17, 22),     // 3 mid gray (secondary text)
	RGB15(6, 9, 14),       // 4 dark gray (main text on glass)
	RGB15(2, 6, 17),       // 5 navy (night sky top)
	RGB15(4, 10, 25),      // 6 night blue
	RGB15(13, 23, 31),     // 7 sky blue (day top)
	RGB15(20, 27, 31),     // 8 light blue (day bottom)
	RGB15(29, 31, 31),     // 9 pale horizon
	RGB15(31, 29, 10),     // 10 sun yellow
	RGB15(31, 20, 5),      // 11 orange
	RGB15(11, 14, 21),     // 12 slate (rain)
	RGB15(17, 20, 27),     // 13 steel
	RGB15(31, 31, 31),     // 14 cloud white
	RGB15(22, 25, 29),     // 15 cloud shadow gray
	RGB15(14, 8, 27),      // 16 purple (storm)
	RGB15(22, 15, 31),     // 17 light purple
	RGB15(11, 26, 14),     // 18 green (hills)
	RGB15(30, 9, 8),       // 19 red
	RGB15(4, 15, 19),      // 20 dark teal (glyphs on glass)
	RGB15(6, 13, 30),      // 21 deep Vista blue
	RGB15(22, 26, 31),     // 22 light glass panel
	RGB15(25, 28, 31),     // 23 glass button fill
	RGB15(14, 18, 26),     // 24 glass border
	RGB15(31, 31, 31),     // 25 gloss white
	RGB15(7, 14, 29),      // 26 accent Vista blue
	RGB15(16, 24, 31),     // 27 accent light
	RGB15(31, 22, 7),      // 28 amber
	RGB15(14, 29, 12),     // 29 lime
	RGB15(27, 30, 31),     // 30 snow light
	RGB15(5, 13, 17),      // 31 dark teal
};

// ============================================================
// dynamic 256-color palette (gradients and glass get real colors,
// not truncated RGB15 indices)
// ============================================================
static u16 dynPal[256];
static int dynCount = 32;
static bool palHwReady = false;

static void palCommit(int idx) {
	if (palHwReady) {
		BG_PALETTE[idx] = dynPal[idx];
		BG_PALETTE_SUB[idx] = dynPal[idx];
	}
}

u8 palIdx(u16 rgb15) {
	for (int i = 0; i < dynCount; i++)
		if (dynPal[i] == rgb15) return (u8)i;
	if (dynCount < 256) {
		dynPal[dynCount] = rgb15;
		palCommit(dynCount);
		return (u8)(dynCount++);
	}
	int best = 0, bestD = 1 << 30;
	int r = rgb15 & 31, g = (rgb15 >> 5) & 31, b = (rgb15 >> 10) & 31;
	for (int i = 0; i < dynCount; i++) {
		u16 c = dynPal[i];
		int dr = (int)(c & 31) - r, dg = (int)((c >> 5) & 31) - g, db = (int)((c >> 10) & 31) - b;
		int d = dr * dr + dg * dg + db * db;
		if (d < bestD) { bestD = d; best = i; }
	}
	return (u8)best;
}

u8 blendC(u8 c0, u8 c1, int t) {
	if (t <= 0) return c0;
	if (t >= 256) return c1;
	t = (t >> 4) << 4;
	u16 a = dynPal[c0], b = dynPal[c1];
	int r = (int)(a & 31) + ((int)(b & 31) - (int)(a & 31)) * t / 256;
	int g = (int)((a >> 5) & 31) + ((int)((b >> 5) & 31) - (int)((a >> 5) & 31)) * t / 256;
	int bl = (int)((a >> 10) & 31) + ((int)((b >> 10) & 31) - (int)((a >> 10) & 31)) * t / 256;
	return palIdx(RGB15(r, g, bl));
}

// ============================================================
// shared glyph blitter (font bits are LSB-first: bit 0 = leftmost pixel)
// ============================================================
static void surfText(u8* dst, int x, int y, const char* utf8, u8 color, int scale) {
	unsigned char buf[256];
	utf8ToFont((const unsigned char*)utf8, buf, sizeof(buf));
	for (int ci = 0; buf[ci]; ci++) {
		const unsigned char* g = &font_custom_bin[buf[ci] * 8];
		for (int r = 0; r < 8; r++) {
			unsigned char bits = g[r];
			if (!bits) continue;
			for (int c = 0; c < 8; c++) {
				if (bits & (0x01 << c)) {
					if (scale == 1) {
						int xx = x + c, yy = y + r;
						if (xx >= 0 && xx < 256 && yy >= 0 && yy < 192) dst[yy * 256 + xx] = color;
					} else {
						for (int sy = 0; sy < scale; sy++)
							for (int sx = 0; sx < scale; sx++) {
								int xx = x + c * scale + sx, yy = y + r * scale + sy;
								if (xx >= 0 && xx < 256 && yy >= 0 && yy < 192) dst[yy * 256 + xx] = color;
							}
					}
				}
			}
		}
		x += 8 * scale;
	}
}

static int textW(const char* utf8, int scale) {
	unsigned char buf[256];
	int n = utf8ToFont((const unsigned char*)utf8, buf, sizeof(buf));
	return n * 8 * scale;
}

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
		u8 c = blendC(c0, c1, t);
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

static int rInset(int r, int j, int h) {
	int fromEdge;
	if (j < r) fromEdge = r - j;
	else if (j >= h - r) fromEdge = j - (h - r - 1);
	else return 0;
	if (fromEdge <= 0 || fromEdge > r) return 0;
	int dy = r - fromEdge + 1;
	if (dy > r) dy = r;
	if (dy < 0) return 0;
	return r - (int)sqrtf((float)(r * r - dy * dy));
}

void tRoundRect(int x, int y, int w, int h, int r, u8 fill, u8 border) {
	if (r * 2 > h) r = h / 2;
	if (r * 2 > w) r = w / 2;
	if (border != fill) {
		tRoundRect(x, y, w, h, r, border, border);
		if (r > 1) r -= 1;
		tRoundRect(x + 1, y + 1, w - 2, h - 2, r, fill, fill);
		return;
	}
	for (int j = 0; j < h; j++) {
		int in = rInset(r, j, h);
		int ww = w - 2 * in;
		if (ww <= 0) continue;
		tRect(x + in, y + j, ww, 1, fill);
	}
}

void tText(int x, int y, const char* utf8, u8 color, int scale) {
	surfText(fb, x, y, utf8, color, scale);
}

int tTextW(const char* utf8, int scale) {
	return textW(utf8, scale);
}

void tTextC(int y, const char* utf8, u8 color, int scale) {
	tText((256 - textW(utf8, scale)) / 2, y, utf8, color, scale);
}

void tShadowText(int x, int y, const char* utf8, u8 color, int scale) {
	surfText(fb, x + 1, y + 1, utf8, P_BLACK, scale);
	surfText(fb, x, y, utf8, color, scale);
}

void tShadowTextC(int y, const char* utf8, u8 color, int scale) {
	int x = (256 - textW(utf8, scale)) / 2;
	tShadowText(x, y, utf8, color, scale);
}

void drawWifiBars(int x, int y, int level, u8 color) {
	static const int h[4] = { 0, 5, 9, 13 };
	for (int i = 0; i < 3; i++) {
		int bh = (level > i) ? h[i + 1] : 3;
		tRect(x + i * 5, y + 13 - bh, 3, bh, color);
	}
}

// ---------- weather icons (top screen) ----------
static void iconCloud(int x, int y, int s, u8 color) {
	tCircle(x + 5 * s, y + 9 * s, 3 * s, color);
	tCircle(x + 8 * s, y + 7 * s, 4 * s, color);
	tCircle(x + 11 * s, y + 9 * s, 3 * s, color);
	tRect(x + 2 * s, y + 8 * s, 10 * s, 3 * s, color);
}

static void iconSun(int cx, int cy, int s, u8 color) {
	int r = 4 * s;
	tCircle(cx, cy, r, color);
	for (int i = 0; i < 8; i++) {
		float a = i * 3.14159f / 4.0f;
		for (int t = r + s; t <= r + 3 * s; t++) {
			int xx = cx + (int)(cosf(a) * t);
			int yy = cy + (int)(sinf(a) * t);
			for (int oy = 0; oy < s; oy++)
				for (int ox = 0; ox < s; ox++)
					px(xx + ox, yy + oy, color);
		}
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
				tRect(x + (3 + i * 3) * s, y + (13 + (i & 1) * 2) * s, s, 3 * s, P_LBLUE);
			if (cond == C_FREEZE) tRect(x + 4 * s, y + 18 * s, 10 * s, s, P_WHITE);
			break;
		case C_SHOWERS:
			iconCloud(x, y, s, P_MGRAY);
			for (int i = 0; i < 4; i++)
				tRect(x + (3 + i * 3) * s, y + (13 + (i & 1) * 2) * s, s, 2 * s, P_CYAN);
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
			for (int i = 0; i < 3; i++) {
				tRect(x + (8 - i) * s, y + (11 + i * 2) * s, 2 * s, 2 * s, P_SUN);
				tRect(x + (5 + i) * s, y + (15 + i * 2) * s, 2 * s, 2 * s, P_SUN);
			}
			break;
		case C_HAIL:
			iconCloud(x, y, s, P_MGRAY);
			for (int i = 0; i < 4; i++)
				tCircle(x + (3 + i * 3) * s, y + (15 + (i & 1) * 2) * s, s, P_WHITE);
			break;
	}
}

// ============================================================
// bottom screen bitmap layer
// ============================================================
static u8* bfb = NULL;

static inline void bpx(int x, int y, u8 c) {
	if (x >= 0 && x < 256 && y >= 0 && y < 192) bfb[y * 256 + x] = c;
}

void bClear(void) {
	if (!bfb) return;
	memset(bfb, 0, 256 * 192);
}

void bRect(int x, int y, int w, int h, u8 color) {
	for (int j = y; j < y + h; j++)
		for (int i = x; i < x + w; i++)
			bpx(i, j, color);
}

void bGrad(int y0, int y1, u8 c0, u8 c1) {
	for (int y = y0; y < y1; y++) {
		int t = (y1 > y0) ? (y - y0) * 256 / (y1 - y0) : 0;
		u8 c = blendC(c0, c1, t);
		for (int x = 0; x < 256; x++) bpx(x, y, c);
	}
}

// ---- frosted glass rectangles (gradient + top gloss) ----
static void glassFillTop(int x, int y, int w, int h, int r, u8 cTop, u8 cBot) {
	if (w <= 0 || h <= 0) return;
	int gloss = h * 45 / 100;
	for (int j = 0; j < h; j++) {
		int in = rInset(r, j, h);
		int ww = w - 2 * in;
		if (ww <= 0) continue;
		u8 c = blendC(cTop, cBot, j * 256 / (h > 1 ? h - 1 : 1));
		if (j < gloss) c = blendC(c, P_BTNH, 56);
		for (int i = 0; i < ww; i++) px(x + in + i, y + j, c);
	}
	int inB = rInset(r, h - 1, h);
	if (w - 2 * inB > 0) tRect(x + inB, y + h - 1, w - 2 * inB, 1, blendC(cBot, P_BLACK, 40));
}

static void glassFillBot(int x, int y, int w, int h, int r, u8 cTop, u8 cBot) {
	if (w <= 0 || h <= 0) return;
	int gloss = h * 45 / 100;
	for (int j = 0; j < h; j++) {
		int in = rInset(r, j, h);
		int ww = w - 2 * in;
		if (ww <= 0) continue;
		u8 c = blendC(cTop, cBot, j * 256 / (h > 1 ? h - 1 : 1));
		if (j < gloss) c = blendC(c, P_BTNH, 56);
		for (int i = 0; i < ww; i++) bpx(x + in + i, y + j, c);
	}
	int inB = rInset(r, h - 1, h);
	if (w - 2 * inB > 0) bRect(x + inB, y + h - 1, w - 2 * inB, 1, blendC(cBot, P_BLACK, 40));
}

void tGlassRect(int x, int y, int w, int h, int r, u8 cTop, u8 cBot, u8 border) {
	if (w < 4 || h < 4) { tRect(x, y, w, h, cTop); return; }
	if (r * 2 > h) r = h / 2;
	if (r * 2 > w) r = w / 2;
	if (border != cTop && border != cBot) tRoundRect(x, y, w, h, r, border, border);
	if (r > 1) r -= 1;
	glassFillTop(x + 1, y + 1, w - 2, h - 2, r, cTop, cBot);
}

void bGlassRect(int x, int y, int w, int h, int r, u8 cTop, u8 cBot, u8 border) {
	if (w < 4 || h < 4) { bRect(x, y, w, h, cTop); return; }
	if (r * 2 > h) r = h / 2;
	if (r * 2 > w) r = w / 2;
	if (border != cTop && border != cBot) bRoundRect(x, y, w, h, r, border, border);
	if (r > 1) r -= 1;
	glassFillBot(x + 1, y + 1, w - 2, h - 2, r, cTop, cBot);
}

void bRoundRect(int x, int y, int w, int h, int r, u8 fill, u8 border) {
	if (r * 2 > h) r = h / 2;
	if (r * 2 > w) r = w / 2;
	if (border != fill) {
		bRoundRect(x, y, w, h, r, border, border);
		if (r > 1) r -= 1;
		bRoundRect(x + 1, y + 1, w - 2, h - 2, r, fill, fill);
		return;
	}
	for (int j = 0; j < h; j++) {
		int in = rInset(r, j, h);
		int ww = w - 2 * in;
		if (ww <= 0) continue;
		bRect(x + in, y + j, ww, 1, fill);
	}
}

void bText(int x, int y, const char* utf8, u8 color, int scale) {
	surfText(bfb, x, y, utf8, color, scale);
}

int bTextW(const char* utf8, int scale) {
	return textW(utf8, scale);
}

void bTextC(int y, const char* utf8, u8 color, int scale) {
	bText((256 - textW(utf8, scale)) / 2, y, utf8, color, scale);
}

void bWifiBars(int x, int y, int level, u8 color) {
	static const int h[4] = { 0, 4, 8, 11 };
	for (int i = 0; i < 3; i++) {
		int bh = (level > i) ? h[i + 1] : 2;
		bRect(x + i * 4, y + 11 - bh, 3, bh, color);
	}
}

void bPixel(int x, int y, u8 color) { bpx(x, y, color); }

void bCopyFromTop(void) {
	if (fb && bfb) memcpy(bfb, fb, 256 * 192);
}

void bCircle(int cx, int cy, int r, u8 color) {
	for (int y = -r; y <= r; y++) {
		int w = (int)(0.5f + sqrtf((float)(r * r - y * y)));
		for (int x = -w; x <= w; x++) bpx(cx + x, cy + y, color);
	}
}

// ============================================================
// touch buttons (pixel rects)
// ============================================================
#define MAX_BTNS 24
static struct { int x, y, w, h; } btns[MAX_BTNS];
static int nBtns = 0;
static bool lastTouch = false;
static touchPosition lastTp;

int bButton(int x, int y, int w, int h, const char* label, bool accent) {
	if (nBtns >= MAX_BTNS) return -1;
	int id = nBtns++;

	bRoundRect(x + 1, y + 2, w, h, 5, P_BLACK, P_BLACK);
	if (accent) {
		bGlassRect(x, y, w, h, 5, P_ACCENT2, P_ACCENT, P_DEEP);
	} else {
		bGlassRect(x, y, w, h, 5, P_WHITE, P_BTN, P_BTNB);
	}
	int lw = textW(label, 1);
	int lx = x + (w - lw) / 2, ly = y + (h - 8) / 2;
	if (lw > w - 6) lx = x + 3;
	bText(lx, ly, label, accent ? P_WHITE : P_DGRAY, 1);
	return id;
}

void uiFrameStart(void) {
	nBtns = 0;
}

int uiButtonTouch(void) {
	if (nBtns == 0) return -1;
	if (!(keysHeld() & KEY_TOUCH)) { lastTouch = false; return -1; }
	for (int i = 0; i < nBtns; i++) {
		if (lastTp.px >= btns[i].x && lastTp.px < btns[i].x + btns[i].w &&
			lastTp.py >= btns[i].y && lastTp.py < btns[i].y + btns[i].h) {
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
}

void uiPollTouch(touchPosition tp) {
	if (!(keysHeld() & KEY_TOUCH)) lastTouch = false;
	lastTp = tp;
}

bool uiTapIn(int x, int y, int w, int h) {
	if (!(keysHeld() & KEY_TOUCH)) return false;
	if (lastTouch) return false; // only new taps; caller must acknowledge
	return lastTp.px >= x && lastTp.px < x + w && lastTp.py >= y && lastTp.py < y + h;
}

void uiAckTap(void) {
	lastTouch = true;
}

// ============================================================
// on-screen keyboard (blocking, graphical)
// ============================================================
static const char* kbRowsLower[3] = { "1234567890", "qwertyuiop", "asdfghjkl" };
static const char* kbRowsSym[3] = { "!\"#$%&'()", "*+,-./:;<", "=>?@[\\]" };

#define KB_X0 8
#define KB_KEYW 23
#define KB_KEYH 21
#define KB_PITCH 24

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

		bClear();
		bGrad(0, 192, P_LBLUE, P_PALE);
		bText(8, 3, title, P_MGRAY, 1);

		// input field
		bGlassRect(8, 15, 240, 26, 6, P_WHITE, P_BTN, P_BTNB);
		char line[80];
		if (len > 28) snprintf(line, sizeof(line), "...%s_", out + len - 24);
		else snprintf(line, sizeof(line), "%s_", out);
		bText(16, 24, line, P_DGRAY, 1);

		const char** rows = sym ? kbRowsSym : kbRowsLower;
		for (int r = 0; r < 3; r++) {
			int n = strlen(rows[r]);
			int x0 = KB_X0 + ((10 * KB_PITCH - 1) - n * KB_PITCH) / 2;
			int y = 52 + r * (KB_KEYH + 3);
			for (int k = 0; k < n; k++) {
				char ch = rows[r][k];
				if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
				char key[2] = { ch, 0 };
				int kx = x0 + k * KB_PITCH;
				bGlassRect(kx, y, KB_KEYW, KB_KEYH, 4, P_WHITE, P_BTN, P_BTNB);
				bText(kx + (KB_KEYW - 8) / 2, y + (KB_KEYH - 8) / 2, key, P_DGRAY, 1);
			}
		}

		// row 3: sym toggle + zxcvbnm (7 keys) + backspace
		int r3y = 52 + 3 * (KB_KEYH + 3);
		bGlassRect(KB_X0, r3y, 30, KB_KEYH, 4, sym ? P_ACCENT2 : P_WHITE, sym ? P_ACCENT : P_BTN, sym ? P_DEEP : P_BTNB);
		bText(KB_X0 + 3, r3y + 7, sym ? "&12" : "#+=", sym ? P_WHITE : P_DGRAY, 1);
		const char* low3 = sym ? "^~`|{}_" : "zxcvbnm";
		int lx0 = KB_X0 + 34;
		for (int k = 0; k < 7; k++) {
			char ch = low3[k];
			if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
			char key[2] = { ch, 0 };
			bGlassRect(lx0 + k * KB_PITCH, r3y, KB_KEYW, KB_KEYH, 4, P_WHITE, P_BTN, P_BTNB);
			bText(lx0 + k * KB_PITCH + (KB_KEYW - 8) / 2, r3y + (KB_KEYH - 8) / 2, key, P_DGRAY, 1);
		}
		bGlassRect(213, r3y, 34, KB_KEYH, 4, P_WHITE, P_BTN, P_BTNB);
		bText(213 + 4, r3y + 7, "<--", P_DGRAY, 1);

		// row 4: shift + space + OK
		int r4y = r3y + KB_KEYH + 3;
		bGlassRect(KB_X0, r4y, 52, KB_KEYH, 4, upper ? P_ACCENT2 : P_WHITE, upper ? P_ACCENT : P_BTN, upper ? P_DEEP : P_BTNB);
		bText(KB_X0 + 14, r4y + 7, upper ? "abc" : "ABC", upper ? P_WHITE : P_DGRAY, 1);
		bGlassRect(KB_X0 + 56, r4y, 104, KB_KEYH, 4, P_WHITE, P_BTN, P_BTNB);
		bText(KB_X0 + 56 + 48, r4y + 7, "_", P_MGRAY, 1);
		bGlassRect(KB_X0 + 164, r4y, 75, KB_KEYH, 4, P_LIME, P_GREEN, P_GREEN);
		bText(KB_X0 + 164 + 30, r4y + 7, "OK", P_WHITE, 1);

		bTextC(r4y + KB_KEYH + 5, "B = cancel", P_MGRAY, 1);

		// ---- input handling (pixel hit tests) ----
		bool touched = (keysHeld() & KEY_TOUCH) != 0;
		int cx = tp.px, cy = tp.py;
		int hit = 0; // 0 none, 1 char added, 2 redraw-only
		char addCh = 0;

		if (touched) {
			for (int r = 0; r < 3 && !hit; r++) {
				int n = strlen(rows[r]);
				int x0 = KB_X0 + ((10 * KB_PITCH - 1) - n * KB_PITCH) / 2;
				int y = 52 + r * (KB_KEYH + 3);
				if (cy >= y && cy < y + KB_KEYH && cx >= x0 && cx < x0 + n * KB_PITCH) {
					int k = (cx - x0) / KB_PITCH;
					if (k >= 0 && k < n) {
						char ch = rows[r][k];
						if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
						addCh = ch;
						hit = 1;
					}
				}
			}
			if (!hit && cy >= r3y && cy < r3y + KB_KEYH) {
				if (cx >= KB_X0 && cx < KB_X0 + 30) { sym = !sym; hit = 2; }
				else if (cx >= 213) { if (len > 0) out[--len] = 0; hit = 2; }
				else if (cx >= lx0 && cx < lx0 + 7 * KB_PITCH) {
					int k = (cx - lx0) / KB_PITCH;
					if (k >= 0 && k < 7) {
						char ch = low3[k];
						if (!sym && upper && ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
						addCh = ch;
						hit = 1;
					}
				}
			}
			if (!hit && cy >= r4y && cy < r4y + KB_KEYH) {
				if (cx >= KB_X0 && cx < KB_X0 + 52) { upper = !upper; hit = 2; }
				else if (cx >= KB_X0 + 56 && cx < KB_X0 + 160) { addCh = ' '; hit = 1; }
				else if (cx >= KB_X0 + 164) { res = 1; hit = 2; }
			}
			if (hit == 1 && addCh && len < maxLen - 1) {
				out[len++] = addCh;
				out[len] = 0;
			}
			if (res == -1 && hit) {
				// wait for finger release (no key repeat)
				while ((keysHeld() & KEY_TOUCH) && pmMainLoop()) {
					swiWaitForVBlank();
					scanKeys();
				}
				scanKeys();
				touchRead(&tp);
			}
		}
	}
	bClear();
	if (res == 0) out[0] = 0;
	return res;
}

// ============================================================
// init
// ============================================================
void uiInit(void) {
	// top screen: 8bpp bitmap (BG3 hidden until the first full frame is drawn
	// so leftover launcher VRAM never flashes on screen)
	videoSetMode(MODE_0_2D);
	vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
	int bgTop = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
	bgSetPriority(bgTop, 3);
	fb = (u8*)bgGetGfxPtr(bgTop);

	// bottom screen: 8bpp bitmap
	videoSetModeSub(MODE_0_2D);
	vramSetBankC(VRAM_C_SUB_BG_0x06200000);
	int bgBot = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
	bgSetPriority(bgBot, 3);
	bfb = (u8*)bgGetGfxPtr(bgBot);

	for (int i = 0; i < 32; i++) dynPal[i] = palData[i];
	palHwReady = true;
	for (int i = 0; i < 32; i++) palCommit(i);
	tClear();
	bClear();
}

// turn both screens on once the first frames are fully drawn
void uiShow(void) {
	videoSetMode(MODE_0_2D | DISPLAY_BG3_ACTIVE);
	videoSetModeSub(MODE_0_2D | DISPLAY_BG3_ACTIVE);
}

// utf8 -> custom font codepage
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
		{0x2019, '\''}, {0x2018, '\''}, {0x201C, '\"'}, {0x201D, '\"'},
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

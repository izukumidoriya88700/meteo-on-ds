#include "lang.h"
#include "weather.h"
#include "wifi.h"
#include "colors.h"
#include "http.h"
#include "json.h"
#include <dswifi9.h>
#include <wfc.h>
#include <fat.h>
#include <math.h>
#include <time.h>

static Weather g_wx;
static bool wxValid = false;

typedef enum {
	V_CONNECT, V_SETUP, V_MAIN, V_ADD, V_MANAGE, V_WIFI, V_SETTINGS,
	V_STATION, V_STATION_PICK
} View;

static View view = V_CONNECT;
static View prevView = V_MAIN;
static char statusLine[96] = "";
static char conLine1[96] = "";
static char conLine2[96] = "";
static bool needRedraw = true;
static int stationCity = 0;
static u32 framesStation = 0;
static int stationClockMin = -1;
static int bMainStation;
static int bPickBack;

static const int kIvals[5] = { 1, 2, 5, 10, 60 };

static void setStatus(const char* s) {
	snprintf(statusLine, sizeof(statusLine), "%s", s);
	needRedraw = true;
}

const char* assocStatusStr(int st) {
	switch (st) {
		case ASSOCSTATUS_SEARCHING: return "Searching...";
		case ASSOCSTATUS_ASSOCIATING: return "Authenticating...";
		case ASSOCSTATUS_ACQUIRINGDHCP: return tr(L_ST_IP);
		case ASSOCSTATUS_ASSOCIATED: return tr(L_ST_OK);
		default: return tr(L_ST_FAIL);
	}
}

static char condGlyph(int cond, int isDay) {
	switch (cond) {
		case C_CLEAR: return isDay ? 0xCC : 0xD2;
		case C_PARTLY: return 0xCD;
		case C_CLOUDY: return 0xCD;
		case C_OVERCAST: return 0xCD;
		case C_FOG: return 0xD1;
		case C_DRIZZLE: case C_RAIN: case C_SHOWERS: case C_FREEZE: return 0xCE;
		case C_SNOW: return 0xCF;
		case C_STORM: return 0xD0;
		case C_HAIL: return 0xCE;
		default: return 0xCD;
	}
}

static float dispTemp(float c) {
	return g_cfg.unitF ? c * 9.0f / 5.0f + 32.0f : c;
}

// ============================================================
// top screen rendering
// ============================================================
static void cloudShape(int x, int y, int s, u8 color) {
	tCircle(x + 5 * s, y + 9 * s, 3 * s, color);
	tCircle(x + 9 * s, y + 6 * s, 4 * s, color);
	tCircle(x + 13 * s, y + 9 * s, 3 * s, color);
	tRect(x + 3 * s, y + 8 * s, 12 * s, 4 * s, color);
}

static void bubble(int cx, int cy, int r, u8 bg) {
	tCircle(cx, cy, r, blendC(bg, P_WHITE, 60));
	tCircle(cx, cy, r > 2 ? r - 2 : 1, blendC(bg, P_WHITE, 25));
	if (r >= 4) tPixel(cx - r / 3, cy - r / 3, blendC(bg, P_WHITE, 120));
}

static void hills(int base, u8 c) {
	tRect(0, base + 14, 256, 192 - base - 14, c);
	for (int i = 0; i < 6; i++)
		tCircle(-14 + i * 52, base + 34, 34, c);
}

// repaint a bottom-screen patch with the shared light background gradient
static void bgPatch(int x, int y, int w, int h) {
	for (int j = y; j < y + h; j++) {
		u8 c = blendC(P_LBLUE, P_PALE, j * 256 / 192);
		bRect(x, j, w, 1, c);
	}
}

static void drawWallpaper(int cond, int isDay) {
	switch (cond) {
		case C_CLEAR:
			if (isDay) {
				tGrad(0, 192, P_SKY, P_PALE);
				tCircle(206, 44, 24, blendC(P_SUN, P_PALE, 90));
				tCircle(206, 44, 18, P_SUN);
				tCircle(202, 40, 12, blendC(P_SUN, P_WHITE, 130));
				cloudShape(24, 140, 2, P_WHITE);
				cloudShape(150, 162, 2, P_WHITE);
				bubble(60, 56, 10, P_SKY);
				bubble(170, 88, 6, P_SKY);
				bubble(110, 28, 5, P_SKY);
				hills(158, blendC(P_GREEN, P_WHITE, 45));
				hills(172, P_GREEN);
			} else {
				tGrad(0, 192, P_NAVY, P_DEEP);
				for (int i = 0; i < 50; i++) {
					int x = (i * 97 + 13) % 256;
					int y = (i * 53 + 7) % 140;
					u8 c = (i % 5 == 0) ? P_WHITE : ((i % 3 == 0) ? P_LGRAY : P_MGRAY);
					tPixel(x, y, c);
					if (i % 7 == 0) { tPixel(x + 1, y, c); tPixel(x, y + 1, c); }
				}
				tCircle(56, 42, 19, blendC(P_NAVY, P_WHITE, 45));
				tCircle(56, 42, 15, P_WHITE);
				tCircle(63, 38, 13, P_NAVY);
				bubble(150, 70, 7, P_DEEP);
				bubble(220, 110, 5, P_DEEP);
				tCircle(200, 176, 30, blendC(P_NAVY, P_DEEP, 128));
				tCircle(60, 186, 30, blendC(P_NAVY, P_DEEP, 128));
			}
			break;
		case C_PARTLY:
			tGrad(0, 192, P_SKY, P_LBLUE);
			tCircle(200, 40, 20, blendC(P_SUN, P_WHITE, 80));
			tCircle(200, 40, 14, P_SUN);
			cloudShape(150, 56, 2, P_WHITE);
			cloudShape(20, 104, 3, P_CGRAY);
			cloudShape(36, 114, 3, P_WHITE);
			cloudShape(150, 156, 2, P_WHITE);
			bubble(70, 50, 8, P_SKY);
			hills(160, blendC(P_GREEN, P_WHITE, 45));
			hills(174, P_GREEN);
			break;
		case C_CLOUDY:
			tGrad(0, 192, P_LBLUE, P_PALE);
			cloudShape(10, 24, 3, P_CGRAY);
			cloudShape(140, 54, 3, P_CGRAY);
			cloudShape(30, 112, 3, P_WHITE);
			cloudShape(150, 144, 2, P_WHITE);
			bubble(200, 90, 6, P_LBLUE);
			hills(168, P_GREEN);
			break;
		case C_OVERCAST:
			tGrad(0, 192, P_STEEL, P_MGRAY);
			cloudShape(20, 20, 3, P_CGRAY);
			cloudShape(130, 40, 4, P_MGRAY);
			cloudShape(60, 90, 3, P_CGRAY);
			cloudShape(150, 140, 3, P_STEEL);
			hills(170, blendC(P_GREEN, P_BLACK, 60));
			break;
		case C_FOG:
			tGrad(0, 192, P_LGRAY, P_MGRAY);
			for (int i = 0; i < 6; i++)
				tRect(0, 30 + i * 28 + (i % 2) * 8, 256, 7, P_PALE);
			cloudShape(40, 130, 3, P_STEEL);
			break;
		case C_DRIZZLE:
		case C_RAIN:
		case C_SHOWERS:
		case C_FREEZE:
			tGrad(0, 192, P_SLATE, P_DEEP);
			cloudShape(20, 10, 3, P_STEEL);
			cloudShape(130, 24, 3, P_DGRAY);
			for (int i = 0; i < 34; i++) {
				int x = (i * 73 + 21) % 256;
				int y = (i * 111 + 40) % 150;
				for (int k = 0; k < 3; k++)
					tRect(x + k * 2, y + k * 4, 2, 4, P_LBLUE);
			}
			if (cond == C_FREEZE) {
				for (int i = 0; i < 10; i++)
					tRect((i * 83 + 11) % 256, (i * 47 + 60) % 140, 4, 4, P_WHITE);
			}
			break;
		case C_SNOW:
			tGrad(0, 192, P_MGRAY, P_LGRAY);
			cloudShape(30, 16, 3, P_STEEL);
			cloudShape(140, 30, 3, P_CGRAY);
			for (int i = 0; i < 40; i++) {
				int x = (i * 89 + 17) % 256;
				int y = (i * 47 + 50) % 150;
				tRect(x, y, 2, 2, P_WHITE);
				if (i % 4 == 0) { tPixel(x + 1, y - 1, P_WHITE); tPixel(x - 1, y + 1, P_WHITE); }
			}
			for (int i = 0; i < 7; i++)
				tCircle(-10 + i * 42, 196, 26, P_WHITE);
			break;
		case C_STORM:
			tGrad(0, 192, P_PURPLE, P_DEEP);
			cloudShape(20, 8, 3, P_DGRAY);
			cloudShape(120, 20, 4, P_DGRAY);
			for (int i = 0; i < 20; i++) {
				int x = (i * 83 + 5) % 256;
				int y = (i * 127 + 60) % 130;
				for (int k = 0; k < 3; k++)
					tRect(x + k * 2, y + k * 4, 2, 4, P_LPURPLE);
			}
			for (int k = 0; k < 4; k++)
				tRect(70 + k * 8, 70 + k * 22, 16, 20, P_SUN);
			for (int k = 0; k < 3; k++)
				tRect(38 - k * 8, 158 - k * 20, 16, 18, P_SUN);
			break;
		case C_HAIL:
			tGrad(0, 192, P_SLATE, P_MGRAY);
			cloudShape(30, 14, 3, P_STEEL);
			cloudShape(140, 26, 3, P_MGRAY);
			for (int i = 0; i < 24; i++)
				tCircle((i * 67 + 31) % 256, (i * 91 + 60) % 150, 2, P_WHITE);
			break;
		default:
			tGrad(0, 192, P_SKY, P_LBLUE);
			break;
	}
}

static void topStatusScreen(void) {
	drawWallpaper(C_CLEAR, 1);
	tShadowTextC(56, tr(L_APPNAME), P_WHITE, 3);
	if (statusLine[0]) tShadowTextC(110, statusLine, P_WHITE, 1);
	else tShadowTextC(110, tr(L_LOADING), P_WHITE, 1);
}

static void renderTop(void) {
	tClear();
	int level = wifiIsConnected() ? (int)wlmgrGetSignalStrength() : 0;
	drawWifiBars(232, 6, level, wxValid ? P_WHITE : P_MGRAY);

	if (!wxValid || g_cfg.nCities == 0) {
		topStatusScreen();
		return;
	}

	int cond = g_wx.cond;
	int isDay = g_wx.isDay;
	drawWallpaper(cond, isDay);

	const City* c = &g_cfg.cities[g_cfg.active];
	{
		char nm[52];
		snprintf(nm, sizeof(nm), "%.20s", c->name);
		int w = tTextW(nm, 2);
		tText((256 - w) / 2 + 1, 9, nm, P_BLACK, 2);
		tText((256 - w) / 2, 8, nm, P_WHITE, 2);
	}

	drawWeatherIcon(cond, isDay, 14, 30, 3, isDay ? P_SKY : P_DEEP);

	char buf[64];
	snprintf(buf, sizeof(buf), "%d", (int)lroundf(dispTemp(g_wx.tempC)));
	int tx = 108;
	int tw = tTextW(buf, 4);
	tText(tx + 2, 40 + 2, buf, P_BLACK, 4);
	tText(tx, 40, buf, P_WHITE, 4);
	tText(tx + tw + 6, 64, g_cfg.unitF ? "\xF8" "F" : "\xF8" "C", P_WHITE, 2);

	{
		char cd[40];
		snprintf(cd, sizeof(cd), "%s", trCond(cond));
		int w = tTextW(cd, 1);
		tText((256 - w) / 2 + 1, 97, cd, P_BLACK, 1);
		tText((256 - w) / 2, 96, cd, P_WHITE, 1);
	}

	// frosted glass info card
	tGlassRect(4, 112, 248, 76, 6, P_WHITE, P_BTN, P_BTNB);

	int x0 = 14, x1 = 132;
	int y = 122;
	tText(x0, y, tr(L_FEELS), P_MGRAY, 1);
	snprintf(buf, sizeof(buf), "%d\xF8", (int)lroundf(dispTemp(g_wx.feelsC)));
	tText(x0 + 64, y, buf, P_DGRAY, 1);

	tText(x0, y + 15, tr(L_HUM), P_MGRAY, 1);
	snprintf(buf, sizeof(buf), "%d%%", g_wx.humidity);
	tText(x0 + 64, y + 15, buf, P_DGRAY, 1);

	tText(x0, y + 30, tr(L_WIND), P_MGRAY, 1);
	snprintf(buf, sizeof(buf), "%d km/h", (int)lroundf(g_wx.windKmh));
	tText(x0 + 64, y + 30, buf, P_DGRAY, 1);

	tText(x1, y, tr(L_SUNRISE), P_MGRAY, 1);
	tText(x1 + 68, y, g_wx.sunrise[0] ? g_wx.sunrise : "--:--", P_DGRAY, 1);
	tText(x1, y + 15, tr(L_SUNSET), P_MGRAY, 1);
	tText(x1 + 68, y + 15, g_wx.sunset[0] ? g_wx.sunset : "--:--", P_DGRAY, 1);
	tText(x1, y + 30, tr(L_UPDATED), P_MGRAY, 1);
	tText(x1 + 68, y + 30, g_wx.curTime, P_DGRAY, 1);
}

// ============================================================
// station mode (big always-on weather display)
// ============================================================
static const char* windCard(int deg) {
	static const char* const cards[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
	return cards[(((deg % 360) + 360 + 22) / 45) % 8];
}

static void drawStationBottom(void) {
	bCopyFromTop();
	bGlassRect(48, 176, 160, 14, 4, P_WHITE, P_BTN, P_BTNB);
	const char* s = tr(L_STATION_EXIT);
	int w = bTextW(s, 1);
	bText((256 - w) / 2, 179, s, P_MGRAY, 1);
}

static void drawStation(void) {
	int cond = wxValid ? g_wx.cond : C_CLEAR;
	int isDay = wxValid ? g_wx.isDay : 1;

	tClear();
	drawWallpaper(cond, isDay);
	drawStationBottom();

	int level = wifiIsConnected() ? (int)wlmgrGetSignalStrength() : 0;
	drawWifiBars(232, 6, level, wxValid ? P_WHITE : P_MGRAY);

	time_t tnow = time(NULL);
	struct tm* tm = localtime(&tnow);
	if (tm) {
		char ck[8];
		snprintf(ck, sizeof(ck), "%02d:%02d", tm->tm_hour, tm->tm_min);
		tShadowText(8, 8, ck, P_WHITE, 2);
	}

	if (!wxValid) {
		tShadowTextC(110, statusLine[0] ? statusLine : tr(L_LOADING), P_WHITE, 1);
		return;
	}

	drawWeatherIcon(cond, isDay, 184, 30, 3, isDay ? P_SKY : P_DEEP);

	char buf[64];
	snprintf(buf, sizeof(buf), "%d", (int)lroundf(dispTemp(g_wx.tempC)));
	int tw = tTextW(buf, 4);
	const char* unit = g_cfg.unitF ? "\xF8" "F" : "\xF8" "C";
	int uw = tTextW(unit, 2);
	int tx = (256 - tw - uw - 6) / 2;
	tText(tx + 2, 36, buf, P_BLACK, 4);
	tText(tx, 34, buf, P_WHITE, 4);
	tText(tx + tw + 6, 52, unit, P_WHITE, 2);

	snprintf(buf, sizeof(buf), "%.24s", g_cfg.cities[stationCity].name);
	int w = tTextW(buf, 2);
	tText((256 - w) / 2 + 1, 75, buf, P_BLACK, 2);
	tText((256 - w) / 2, 74, buf, P_WHITE, 2);

	snprintf(buf, sizeof(buf), "%s %d%%   %s %d km/h %s",
		tr(L_HUM), g_wx.humidity, tr(L_WIND),
		(int)lroundf(g_wx.windKmh), windCard(g_wx.windDir));
	w = tTextW(buf, 1);
	tText((256 - w) / 2 + 1, 97, buf, P_BLACK, 1);
	tText((256 - w) / 2, 96, buf, P_WHITE, 1);

	tGlassRect(4, 110, 248, 76, 6, P_WHITE, P_BTN, P_BTNB);
	int y = 122;
	tText(14, y, tr(L_FEELS), P_MGRAY, 1);
	snprintf(buf, sizeof(buf), "%d\xF8", (int)lroundf(dispTemp(g_wx.feelsC)));
	tText(96, y, buf, P_DGRAY, 1);
	tText(132, y, tr(L_SUNRISE), P_MGRAY, 1);
	tText(198, y, g_wx.sunrise[0] ? g_wx.sunrise : "--:--", P_DGRAY, 1);
	y += 24;
	tText(14, y, tr(L_SUNSET), P_MGRAY, 1);
	tText(96, y, g_wx.sunset[0] ? g_wx.sunset : "--:--", P_DGRAY, 1);
	tText(132, y, tr(L_UPDATED), P_MGRAY, 1);
	tText(198, y, g_wx.curTime, P_DGRAY, 1);
}

static void drawStationPick(void) {
	bClear();
	bGrad(0, 192, P_LBLUE, P_PALE);
	bPickBack = bButton(4, 2, 44, 16, tr(L_BACK), false);
	bTextC(6, tr(L_STATION), P_DGRAY, 1);
	for (int i = 0; i < g_cfg.nCities; i++) {
		int ry = 22 + i * 21;
		bGlassRect(6, ry, 244, 19, 4, P_WHITE, P_BTN, P_BTNB);
		char line[48];
		snprintf(line, sizeof(line), "%.24s", g_cfg.cities[i].name);
		bText(14, ry + 6, line, (i == stationCity) ? P_ORANGE : P_DGRAY, 1);
	}
}

// ============================================================
// weather fetching
// ============================================================
static u32 framesSinceFetch = 0;

static void fetchWeatherCity(int idx) {
	if (idx < 0 || idx >= g_cfg.nCities) return;
	snprintf(statusLine, sizeof(statusLine), "%s", tr(L_LOADING));
	if (view == V_STATION) drawStation();
	else renderTop();
	needRedraw = true;
	swiWaitForVBlank();
	swiWaitForVBlank();
	int err = L_ERRNET;
	if (weatherFetch(&g_cfg.cities[idx], &g_wx, &err) == 0) {
		wxValid = true;
		setStatus("");
	} else {
		wxValid = false;
		setStatus(tr(err));
	}
	framesSinceFetch = 0;
}

static void fetchWeather(void) { fetchWeatherCity(g_cfg.active); }

static void enterStation(int idx) {
	stationCity = idx;
	fetchWeatherCity(idx);
	view = V_STATION;
	framesStation = 0;
	stationClockMin = -1;
	needRedraw = true;
}

// push a progress line onto the top status screen (only when it changes)
static void topProgress(const char* s) {
	if (strcmp(statusLine, s) == 0) return;
	snprintf(statusLine, sizeof(statusLine), "%.95s", s);
	renderTop();
}

// ============================================================
// geocoding (city search)
// ============================================================
typedef struct {
	char name[64];
	char region[64];
	double lat, lon;
} GeoResult;

static char geoBuf[24 * 1024];

static int geocode(const char* query, GeoResult* out, int max) {
	char enc[128];
	int i = 0;
	for (const char* p = query; *p && i < (int)sizeof(enc) - 4; p++) {
		unsigned char ch = *p;
		if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
			ch == '-' || ch == '.' || ch == '~' || ch == '_') {
			enc[i++] = ch;
		} else if (ch == ' ') {
			enc[i++] = '+';
		} else {
			i += snprintf(enc + i, sizeof(enc) - i, "%%%02X", ch);
		}
	}
	enc[i] = 0;

	char path[256];
	int langId = g_cfg.lang;
	const char* langCodes[5] = { "en", "fr", "de", "it", "es" };
	snprintf(path, sizeof(path),
		"/v1/search?name=%s&count=%d&language=%s", enc, max, langCodes[langId]);

	int n = httpGet("geocoding-api.open-meteo.com", path, geoBuf, sizeof(geoBuf) - 1);
	if (n < 0 || !strstr(geoBuf, "results")) return 0;

	const char* arr = jsonArray(geoBuf, "results");
	if (!arr) return 0;

	int count = 0;
	for (int i = 0; i < max; i++) {
		const char* e = jsonElem(arr, i);
		if (!e) break;
		jsonStr(e, "name", out[count].name, sizeof(out[count].name));
		jsonStr(e, "admin1", out[count].region, sizeof(out[count].region));
		char country[32];
		jsonStr(e, "country", country, sizeof(country));
		if (country[0] && strlen(out[count].region) + strlen(country) + 3 < (int)sizeof(out[count].region)) {
			if (out[count].region[0]) strcat(out[count].region, ", ");
			strcat(out[count].region, country);
		}
		out[count].lat = jsonNum(e, "latitude");
		out[count].lon = jsonNum(e, "longitude");
		if (out[count].name[0]) count++;
	}
	return count;
}

// ============================================================
// views: bottom screen
// ============================================================
static int bMainPrev, bMainNext, bMainPlus, bMainWifi, bMainSet, bMainRef;

static void drawMain(void) {
	bGrad(0, 192, P_LBLUE, P_PALE);
	bMainPrev = bButton(4, 4, 30, 26, "<", false);
	bMainNext = bButton(188, 4, 30, 26, ">", false);
	bMainPlus = bButton(222, 4, 30, 26, "+", true);

	if (g_cfg.nCities > 0) {
		char nm[44];
		snprintf(nm, sizeof(nm), "%.14s", g_cfg.cities[g_cfg.active].name);
		int w = bTextW(nm, 1);
		bText((256 - w) / 2, 13, nm, P_DGRAY, 1);
	}

	if (!wxValid) {
		bTextC(100, statusLine[0] ? statusLine : tr(L_LOADING), P_MGRAY, 1);
	} else {
		// next hours cards
		for (int i = 0; i < 4 && i < g_wx.nHours; i++) {
			int cx = 2 + i * 62;
			bGlassRect(cx, 36, 60, 44, 5, P_WHITE, P_BTN, P_BTNB);
			char tmp[16];
			snprintf(tmp, sizeof(tmp), "%s", g_wx.hourTime[i]);
			int w = bTextW(tmp, 1);
			bText(cx + (60 - w) / 2, 40, tmp, P_MGRAY, 1);
			char gl[2] = { condGlyph(g_wx.hourCond[i], 1), 0 };
			w = bTextW(gl, 1);
			bText(cx + (60 - w) / 2, 52, gl, P_CYAN, 1);
			snprintf(tmp, sizeof(tmp), "%d\xF8", (int)lroundf(dispTemp(g_wx.hourTemp[i])));
			w = bTextW(tmp, 1);
			bText(cx + (60 - w) / 2, 66, tmp, P_DGRAY, 1);
		}

		// 6-day forecast
		for (int i = 0; i < g_wx.nDays && i < 6; i++) {
			int ry = 88 + i * 11;
			char line[64];
			char dt[8];
			snprintf(dt, sizeof(dt), "%.2s/%.2s", g_wx.dayDate[i], g_wx.dayDate[i] + 3);
			snprintf(line, sizeof(line), "%s", trDay(g_wx.dayDow[i]));
			bText(8, ry, line, (i == 0) ? P_ORANGE : P_MGRAY, 1);
			bText(40, ry, dt, P_MGRAY, 1);
			char gl[2] = { condGlyph(g_wx.dayCond[i], 1), 0 };
			bText(84, ry, gl, P_CYAN, 1);
			snprintf(line, sizeof(line), "%3d\xF8", (int)lroundf(dispTemp(g_wx.dayMax[i])));
			bText(120, ry, line, P_DGRAY, 1);
			snprintf(line, sizeof(line), "%3d\xF8", (int)lroundf(dispTemp(g_wx.dayMin[i])));
			bText(184, ry, line, P_MGRAY, 1);
		}
	}

	bMainRef = bButton(4, 152, 122, 18, tr(L_REFRESH), false);
	bMainWifi = bButton(130, 152, 122, 18, tr(L_WIFI), false);
	bMainStation = bButton(4, 173, 122, 18, tr(L_STATION), false);
	bMainSet = bButton(130, 173, 122, 18, tr(L_SETTINGS), false);
}

static int nGeo = 0;
static GeoResult geo[8];
static int bAddCancel;

static void drawAdd(void) {
	bGrad(0, 192, P_LBLUE, P_PALE);
	bTextC(2, tr(L_ADDCITY), P_DGRAY, 1);
	bGlassRect(8, 14, 240, 24, 6, P_WHITE, P_BTN, P_BTNB);
	bText(16, 22, tr(L_SETUP_HINT), P_MGRAY, 1);
	bAddCancel = bButton(78, 166, 100, 22, tr(L_CANCEL), false);
	if (nGeo > 0) {
		bText(8, 44, tr(L_RESULTS), P_MGRAY, 1);
		for (int i = 0; i < nGeo; i++) {
			int ry = 56 + i * 17;
			bGlassRect(6, ry, 244, 16, 4, P_WHITE, P_BTN, P_BTNB);
			char line[80];
			snprintf(line, sizeof(line), "%.20s", geo[i].name);
			bText(14, ry + 4, line, P_DGRAY, 1);
			if (geo[i].region[0]) {
				snprintf(line, sizeof(line), "%.24s", geo[i].region);
				bText(140, ry + 4, line, P_MGRAY, 1);
			}
		}
	} else if (statusLine[0]) {
		bTextC(60, statusLine, P_MGRAY, 1);
	}
}

static int bManageBack;
static void drawManage(void) {
	bGrad(0, 192, P_LBLUE, P_PALE);
	bTextC(2, tr(L_RMCITY), P_DGRAY, 1);
	for (int i = 0; i < g_cfg.nCities; i++) {
		int ry = 20 + i * 18;
		bGlassRect(6, ry, 200, 18, 4, P_WHITE, P_BTN, P_BTNB);
		char line[48];
		snprintf(line, sizeof(line), "%s %.18s", i == g_cfg.active ? "*" : " ", g_cfg.cities[i].name);
		bText(14, ry + 5, line, (i == g_cfg.active) ? P_ORANGE : P_DGRAY, 1);
		bRoundRect(212, ry, 36, 18, 4, P_RED, P_DGRAY);
		bText(212 + 14, ry + 5, "x", P_WHITE, 1);
	}
	bManageBack = bButton(78, 164, 100, 24, tr(L_BACK), false);
}

static int bWifiBack, bWifiRescan;
static WlanBssDesc apList[16];
static int nAps = 0;
static int apTapped = -1;
static bool wifiBusy = false;

static void wifiProgress(int status, const char* ip) {
	snprintf(conLine1, sizeof(conLine1), "%s", assocStatusStr(status));
	snprintf(conLine2, sizeof(conLine2), "%s", ip ? ip : "");
	topProgress(conLine1);
	bgPatch(4, 148, 248, 40);
	bText(10, 152, conLine1, P_DGRAY, 1);
	if (conLine2[0]) bText(10, 164, conLine2, P_MGRAY, 1);
}

static void drawWifi(void) {
	bGrad(0, 192, P_LBLUE, P_PALE);
	bWifiBack = bButton(4, 4, 44, 24, tr(L_BACK), false);
	bTextC(10, tr(L_WIFI), P_DGRAY, 1);
	bWifiRescan = bButton(196, 4, 56, 24, tr(L_RESCAN), false);

	if (wifiIsConnected()) {
		char buf[64];
		snprintf(buf, sizeof(buf), "%s  (%s)", tr(L_CONNECTED), wifiIpStr());
		bText(8, 34, buf, P_GREEN, 1);
	} else {
		bText(8, 34, tr(L_NOTCONN), P_MGRAY, 1);
	}

	if (nAps < 0) {
		bText(8, 60, tr(L_ERRNET), P_RED, 1);
	} else if (nAps == 0) {
		bText(8, 60, tr(L_WIFI_NONE), P_LGRAY, 1);
	} else {
		for (int i = 0; i < nAps && i < 7; i++) {
			int ry = 50 + i * 17;
			bGlassRect(4, ry, 248, 16, 4, P_WHITE, P_BTN, P_BTNB);
			bWifiBars(10, ry + 2, (int)wlanCalcSignalStrength(apList[i].rssi), P_DGRAY);
			char ssid[28];
			if (apList[i].ssid_len)
				snprintf(ssid, sizeof(ssid), "%.19s", apList[i].ssid);
			else
				snprintf(ssid, sizeof(ssid), "%s", tr(L_HIDDEN));
			bText(34, ry + 4, ssid, P_DGRAY, 1);
			unsigned mask = apList[i].auth_mask;
			if (!wifiTwlMode() && (mask & ~0xFu)) {
				bText(226, ry + 4, "DSi", P_ORANGE, 1);
			} else if (mask & ~1u) {
				bText(230, ry + 4, "\xCA", P_MGRAY, 1);
			}
		}
	}

	if (conLine1[0]) {
		bGlassRect(4, 172, 248, 18, 4, P_WHITE, P_BTN, P_BTNB);
		bText(10, 175, conLine1, P_DGRAY, 1);
		if (conLine2[0]) bText(130, 175, conLine2, P_MGRAY, 1);
	}
}

static int bSetBack;
static void drawSettings(void) {
	bGrad(0, 192, P_LBLUE, P_PALE);
	bTextC(2, tr(L_SETTINGS), P_DGRAY, 1);

	static const char* const langNames[LANG_COUNT] = {
		"English", "Francais", "Deutsch", "Italiano", "Espanol"
	};
	char ivalStr[12];
	if (g_cfg.stationMin == 60) snprintf(ivalStr, sizeof(ivalStr), "1 h");
	else snprintf(ivalStr, sizeof(ivalStr), "%d min", g_cfg.stationMin);

	struct { const char* label; const char* value; } rows[4] = {
		{ tr(L_LANGUAGE), langNames[g_cfg.lang] },
		{ tr(L_UNIT), unitName(g_cfg.unitF) },
		{ tr(L_SERVER), srvName(g_cfg.server) },
		{ tr(L_STATION), ivalStr },
	};
	for (int i = 0; i < 4; i++) {
		int ry = 16 + i * 36;
		bGlassRect(6, ry, 244, 32, 6, P_WHITE, P_BTN, P_BTNB);
		bText(16, ry + 12, rows[i].label, P_MGRAY, 1);
		int vw = bTextW(rows[i].value, 1);
		bText(160 - vw / 2, ry + 12, rows[i].value, P_DGRAY, 1);
		bText(120, ry + 12, "<", P_CYAN, 1);
		bText(212, ry + 12, ">", P_CYAN, 1);
	}

	bSetBack = bButton(78, 166, 100, 22, tr(L_BACK), false);
}

// ============================================================
// connection flow
// ============================================================
static void slotsProgress(int slot, int status, const char* ip) {
	char buf[96];
	snprintf(buf, sizeof(buf), tr(L_ST_SLOT), slot);
	bgPatch(0, 60, 256, 40);
	bTextC(62, buf, P_DGRAY, 1);
	bTextC(76, assocStatusStr(status), P_MGRAY, 1);
	if (ip) bTextC(90, ip, P_GREEN, 1);
	char top[128];
	snprintf(top, sizeof(top), "%.90s - %.30s", buf, assocStatusStr(status));
	topProgress(top);
}

static bool connectSlotsScreen(void) {
	bClear();
	bGrad(0, 192, P_LBLUE, P_PALE);
	bTextC(20, tr(L_CONNECTING), P_DGRAY, 2);
	bTextC(50, tr(L_ST_INIT), P_MGRAY, 1);
	topProgress(tr(L_CONNECTING));
	uiShow();
	swiWaitForVBlank();

	if (!wifiInitRadio()) {
		bTextC(70, tr(L_ST_OFF), P_RED, 1);
		topProgress(tr(L_ST_OFF));
		return false;
	}

	int ok = wifiAutoConnectSlots(60 * 20, 1, slotsProgress);
	if (ok) {
		bTextC(70, tr(L_ST_OK), P_GREEN, 1);
		return true;
	}
	return false;
}

static void saveWifi(const WlanBssDesc* ap, int authType, const char* key) {
	memset(g_cfg.wifiSsid, 0, sizeof(g_cfg.wifiSsid));
	int n = ap->ssid_len;
	if (n > 32) n = 32;
	memcpy(g_cfg.wifiSsid, ap->ssid, n);
	g_cfg.wifiSsid[32] = 0;
	g_cfg.wifiType = authType;
	snprintf(g_cfg.wifiKey, sizeof(g_cfg.wifiKey), "%s", key ? key : "");
	cfgSave();
}

static void doScan(void) {
	conLine1[0] = 0;
	conLine2[0] = 0;
	bClear();
	bGrad(0, 192, P_LBLUE, P_PALE);
	bTextC(80, tr(L_WIFI_SCAN), P_MGRAY, 1);
	topProgress(tr(L_WIFI_SCAN));
	swiWaitForVBlank();
	nAps = wifiScan(apList, 16, 60 * 8);
	apTapped = -1;
	needRedraw = true;
}

static void connectFailMsg(int rc) {
	if (rc == WC_BADKEY) snprintf(conLine1, sizeof(conLine1), "%s", tr(L_ST_BADKEY));
	else if (rc == WC_WPA_TWL) snprintf(conLine1, sizeof(conLine1), "%s", tr(L_ST_WPA));
	else snprintf(conLine1, sizeof(conLine1), "%s", tr(L_ST_FAIL));
}

static void interactiveConnect(WlanBssDesc* ap, const char* presetKey, int presetType, bool askKey) {
	unsigned mask = ap->auth_mask;
	if (!wifiTwlMode() && !(mask & 0x0F)) {
		snprintf(conLine1, sizeof(conLine1), "%s", tr(L_ST_WPA));
		conLine2[0] = 0;
		drawWifi();
		return;
	}
	int authType = (presetKey && presetKey[0] && presetType >= 0) ? presetType : wifiPickAuth(mask);
	char key[WIFI_KEY_MAX + 1] = "";

	if (authType != WlanBssAuthType_Open) {
		if (askKey) {
			char title[96];
			char ssid[26];
			if (ap->ssid_len) snprintf(ssid, sizeof(ssid), "%.24s", ap->ssid);
			else snprintf(ssid, sizeof(ssid), "%s", tr(L_HIDDEN));
			snprintf(title, sizeof(title), tr(L_WIFI_KEY), ssid);
			if (uiKeyboard(key, WIFI_KEY_MAX, title) != 1) return;
		} else if (presetKey) {
			snprintf(key, sizeof(key), "%s", presetKey);
		}
	}

	wifiBusy = true;
	conLine1[0] = 0;
	conLine2[0] = 0;
	char ssid[40];
	if (ap->ssid_len) snprintf(ssid, sizeof(ssid), "%.28s", ap->ssid);
	else snprintf(ssid, sizeof(ssid), "%s", tr(L_HIDDEN));
	bGlassRect(4, 148, 248, 40, 6, P_WHITE, P_BTN, P_BTNB);
	bText(10, 152, tr(L_ST_CONN), P_MGRAY, 1);
	bText(10, 164, ssid, P_DGRAY, 1);

	int rc = wifiConnectAP(ap, authType, key, wifiProgress);
	if (rc == WC_OK) {
		saveWifi(ap, authType, key);
		snprintf(conLine1, sizeof(conLine1), "%s", tr(L_ST_OK));
		snprintf(conLine2, sizeof(conLine2), "%s", wifiIpStr());
	} else {
		connectFailMsg(rc);
		conLine2[0] = 0;
	}
	wifiBusy = false;
	needRedraw = true;
}

static bool tryStoredWifi(void) {
	if (!g_cfg.wifiSsid[0] || g_cfg.wifiType < 0 || nAps <= 0) return false;
	for (int i = 0; i < nAps; i++) {
		if (apList[i].ssid_len == (unsigned)strlen(g_cfg.wifiSsid) &&
			memcmp(apList[i].ssid, g_cfg.wifiSsid, apList[i].ssid_len) == 0) {
			char ssid[40];
			snprintf(ssid, sizeof(ssid), "%.28s", g_cfg.wifiSsid);
			bGlassRect(4, 148, 248, 40, 6, P_WHITE, P_BTN, P_BTNB);
			bText(10, 152, tr(L_ST_CONN), P_MGRAY, 1);
			bText(10, 164, ssid, P_DGRAY, 1);
			int rc = wifiConnectAP(&apList[i], g_cfg.wifiType, g_cfg.wifiKey, wifiProgress);
			if (rc == WC_OK) {
				bText(10, 176, tr(L_ST_OK), P_GREEN, 1);
				return true;
			}
		}
	}
	return false;
}

// ============================================================
// main loop handling
// ============================================================
static void nextCity(int dir) {
	if (g_cfg.nCities == 0) return;
	g_cfg.active = (g_cfg.active + dir + g_cfg.nCities) % g_cfg.nCities;
	cfgSave();
	fetchWeather();
}

int main(void) {
	defaultExceptionHandler();
	uiInit();

	// boot splash: shown before anything that can block, so the app stays
	// visible even if FAT or Wi-Fi init hangs
	tClear();
	tGrad(0, 192, P_SKY, P_PALE);
	tShadowTextC(70, tr(L_APPNAME), P_WHITE, 3);
	tShadowTextC(110, tr(L_LOADING), P_WHITE, 1);
	bClear();
	bGrad(0, 192, P_LBLUE, P_PALE);
	bTextC(88, tr(L_LOADING), P_MGRAY, 1);
	uiShow();

	fatInitDefault();
	cfgLoad();

	bool connected = connectSlotsScreen();

	if (!connected) {
		doScan();
		connected = tryStoredWifi();
	}

	if (connected) {
		if (g_cfg.nCities == 0) {
			view = V_SETUP;
		} else {
			view = V_MAIN;
			fetchWeather();
		}
	} else {
		view = V_WIFI;
		doScan();
	}
	needRedraw = true;

	while (pmMainLoop()) {
		uiFrameStart();

		if (needRedraw && !wifiBusy) {
			if (view != V_STATION) renderTop();
			switch (view) {
				case V_MAIN: drawMain(); break;
				case V_ADD:
				case V_SETUP: drawAdd(); break;
				case V_MANAGE: drawManage(); break;
				case V_WIFI: drawWifi(); break;
				case V_SETTINGS: drawSettings(); break;
				case V_STATION: drawStation(); break;
				case V_STATION_PICK: drawStationPick(); break;
				default: break;
			}
			needRedraw = false;
		}

		scanKeys();
		touchPosition tp;
		touchRead(&tp);
		uiPollTouch(tp);
		u32 pressed = keysDown();

		swiWaitForVBlank();

		if (pressed & KEY_B && (view == V_WIFI || view == V_SETTINGS || view == V_MANAGE || view == V_ADD)) {
			view = (g_cfg.nCities == 0) ? V_SETUP : V_MAIN;
			if (view == V_SETUP) doScan();
			needRedraw = true;
			continue;
		}

		// auto refresh every ~15 minutes
		framesSinceFetch++;
		if (wxValid && framesSinceFetch > 15 * 60 * 60) fetchWeather();

		// station mode: clock tick + configurable auto refresh
		if (view == V_STATION) {
			framesStation++;
			if (framesStation >= (u32)(g_cfg.stationMin * 60 * 60)) {
				framesStation = 0;
				fetchWeatherCity(stationCity);
			}
			time_t tnow = time(NULL);
			struct tm* tmn = localtime(&tnow);
			int curMin = tmn ? tmn->tm_hour * 60 + tmn->tm_min : -1;
			if (curMin != stationClockMin && wxValid) {
				stationClockMin = curMin;
				drawStation();
			}
		}

		int btn = uiButtonTouch();

		switch (view) {
			case V_MAIN: {
				if (pressed & KEY_LEFT) nextCity(-1);
				else if (pressed & KEY_RIGHT) nextCity(1);
				if (btn == bMainPrev) nextCity(-1);
				else if (btn == bMainNext) nextCity(1);
				else if (btn == bMainPlus) {
					nGeo = 0;
					statusLine[0] = 0;
					view = V_ADD;
					needRedraw = true;
				} else if (btn == bMainWifi) {
					prevView = V_MAIN;
					conLine1[0] = 0;
					conLine2[0] = 0;
					doScan();
					view = V_WIFI;
				} else if (btn == bMainStation) {
					if (g_cfg.nCities > 1) {
						view = V_STATION_PICK;
						needRedraw = true;
					} else {
						enterStation(g_cfg.active);
					}
				} else if (btn == bMainSet) {
					view = V_SETTINGS;
					needRedraw = true;
				} else if (btn == bMainRef) {
					fetchWeather();
				} else if (g_cfg.nCities > 0 && uiTapIn(36, 4, 150, 26)) {
					uiAckTap();
					view = V_MANAGE;
					needRedraw = true;
				}
				break;
			}
			case V_ADD:
			case V_SETUP: {
				if (btn == bAddCancel) {
					view = (g_cfg.nCities == 0) ? V_SETUP : V_MAIN;
					needRedraw = true;
					break;
				}
				// search field = top card
				if (uiTapIn(8, 14, 240, 24)) {
					uiAckTap();
					char q[64] = "";
					if (uiKeyboard(q, sizeof(q), tr(L_SEARCH)) == 1 && q[0]) {
						bClear();
						bGrad(0, 192, P_LBLUE, P_PALE);
						bText(8, 8, tr(L_SEARCH), P_MGRAY, 1);
						bText(8, 20, q, P_DGRAY, 1);
						bTextC(40, tr(L_LOADING), P_MGRAY, 1);
						swiWaitForVBlank();
						nGeo = geocode(q, geo, 6);
						if (nGeo == 0) {
							setStatus(tr(L_NORESULTS));
							for (int i = 0; i < 90; i++) swiWaitForVBlank();
							setStatus("");
						} else if (g_cfg.nCities == 0) {
							// first result becomes default city
							City* c = &g_cfg.cities[0];
							snprintf(c->name, sizeof(c->name), "%.44s", geo[0].name);
							c->lat = (float)geo[0].lat;
							c->lon = (float)geo[0].lon;
							g_cfg.nCities = 1;
							g_cfg.active = 0;
							cfgSave();
							view = V_MAIN;
							fetchWeather();
						}
						needRedraw = true;
					}
					break;
				}
				// result tap
				if (nGeo > 0) {
					for (int i = 0; i < nGeo; i++) {
						if (uiTapIn(6, 56 + i * 17, 244, 16)) {
							uiAckTap();
							if (g_cfg.nCities < MAX_CITIES) {
								City* c = &g_cfg.cities[g_cfg.nCities++];
								snprintf(c->name, sizeof(c->name), "%s", geo[i].name);
								c->lat = (float)geo[i].lat;
								c->lon = (float)geo[i].lon;
								g_cfg.active = g_cfg.nCities - 1;
								cfgSave();
								view = V_MAIN;
								fetchWeather();
							}
							break;
						}
					}
				}
				if (btn == bAddCancel) {
					view = (g_cfg.nCities == 0) ? V_SETUP : V_MAIN;
					needRedraw = true;
				}
				break;
			}
			case V_MANAGE: {
				if (btn == bManageBack) {
					view = V_MAIN;
					needRedraw = true;
					break;
				}
				for (int i = 0; i < g_cfg.nCities; i++) {
					int ry = 20 + i * 18;
					if (uiTapIn(212, ry, 36, 18)) {
						uiAckTap();
						if (g_cfg.nCities > 1) {
							for (int j = i; j < g_cfg.nCities - 1; j++)
								g_cfg.cities[j] = g_cfg.cities[j + 1];
							g_cfg.nCities--;
							if (g_cfg.active >= g_cfg.nCities) g_cfg.active = 0;
							cfgSave();
							fetchWeather();
						} else {
							setStatus(tr(L_CANNOT_DEL));
						}
						needRedraw = true;
						break;
					}
					if (uiTapIn(6, ry, 200, 18)) {
						uiAckTap();
						g_cfg.active = i;
						cfgSave();
						fetchWeather();
						needRedraw = true;
						break;
					}
				}
				break;
			}
			case V_WIFI: {
				if (btn == bWifiBack) {
					view = (g_cfg.nCities == 0) ? V_SETUP : V_MAIN;
					needRedraw = true;
					break;
				}
				if (btn == bWifiRescan) {
					doScan();
					break;
				}
				if (!wifiBusy && nAps > 0) {
					for (int i = 0; i < nAps && i < 7; i++) {
						if (uiTapIn(4, 50 + i * 17, 248, 16)) {
							uiAckTap();
							interactiveConnect(&apList[i], NULL, -1, true);
							break;
						}
					}
				}
				break;
			}
			case V_SETTINGS: {
				if (btn == bSetBack) {
					cfgSave();
					view = V_MAIN;
					fetchWeather();
					break;
				}
				if (uiTapIn(6, 16, 244, 32)) {
					uiAckTap();
					g_cfg.lang = (g_cfg.lang + 1) % LANG_COUNT;
					cfgSave();
					needRedraw = true;
				} else if (uiTapIn(6, 52, 244, 32)) {
					uiAckTap();
					g_cfg.unitF = !g_cfg.unitF;
					cfgSave();
					fetchWeather();
				} else if (uiTapIn(6, 88, 244, 32)) {
					uiAckTap();
					g_cfg.server = (g_cfg.server + 1) % SRV_COUNT;
					cfgSave();
					fetchWeather();
				} else if (uiTapIn(6, 124, 244, 32)) {
					uiAckTap();
					int idx = 0;
					for (int i = 0; i < 5; i++)
						if (kIvals[i] == g_cfg.stationMin) idx = i;
					g_cfg.stationMin = kIvals[(idx + 1) % 5];
					cfgSave();
					needRedraw = true;
				}
				break;
			}
			case V_STATION_PICK: {
				if (btn == bPickBack) {
					view = V_MAIN;
					needRedraw = true;
					break;
				}
				for (int i = 0; i < g_cfg.nCities; i++) {
					if (uiTapIn(6, 22 + i * 21, 244, 19)) {
						uiAckTap();
						enterStation(i);
						break;
					}
				}
				break;
			}
			case V_STATION: {
				if ((pressed & KEY_B) || uiTapIn(0, 0, 256, 192)) {
					uiAckTap();
					view = V_MAIN;
					stationClockMin = -1;
					if (stationCity != g_cfg.active) fetchWeather();
					needRedraw = true;
				}
				break;
			}
			default:
				break;
		}
	}

	return 0;
}

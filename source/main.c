#include "common.h"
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

static Weather g_wx;
static bool wxValid = false;

typedef enum {
	V_CONNECT, V_SETUP, V_MAIN, V_ADD, V_MANAGE, V_WIFI, V_SETTINGS
} View;

static View view = V_CONNECT;
static View prevView = V_MAIN;
static char statusLine[96] = "";
static char conLine1[96] = "";
static char conLine2[96] = "";

static void setStatus(const char* s) {
	snprintf(statusLine, sizeof(statusLine), "%s", s);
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
static void drawWallpaper(int cond, int isDay) {
	switch (cond) {
		case C_CLEAR:
			if (isDay) {
				tGrad(0, 192, P_SKY, P_LBLUE);
				tCircle(206, 34, 16, P_SUN);
				tCircle(206, 34, 12, P_PALE);
			} else {
				tGrad(0, 192, P_NAVY, P_NBLUE);
				for (int i = 0; i < 40; i++) {
					int x = (i * 97 + 13) % 256;
					int y = (i * 53 + 7) % 130;
					tPixel(x, y, P_WHITE);
				}
			}
			break;
		case C_PARTLY:
			tGrad(0, 192, P_SKY, P_LBLUE);
			tCircle(40, 40, 12, P_SUN);
			tCircle(70, 150, 22, P_CLOUD);
			tCircle(110, 160, 26, P_CLOUD);
			tRect(50, 160, 90, 26, P_CLOUD);
			break;
		case C_CLOUDY:
			tGrad(0, 192, P_STEEL, P_MGRAY);
			tCircle(60, 60, 24, P_CGRAY);
			tCircle(200, 110, 30, P_CGRAY);
			break;
		case C_OVERCAST:
			tGrad(0, 192, P_MGRAY, P_DGRAY);
			tCircle(128, 40, 40, P_CGRAY);
			break;
		case C_FOG:
			tGrad(0, 192, P_LGRAY, P_MGRAY);
			for (int i = 0; i < 5; i++)
				tRect(0, 40 + i * 30, 256, 8, P_LGRAY);
			break;
		case C_DRIZZLE:
		case C_RAIN:
		case C_SHOWERS:
		case C_FREEZE:
			tGrad(0, 192, P_SLATE, P_DEEP);
			for (int i = 0; i < 26; i++) {
				int x = (i * 73 + 21) % 256;
				int y = (i * 111 + 3) % 180;
				tRect(x, y, 2, 10, P_LBLUE);
			}
			break;
		case C_SNOW:
			tGrad(0, 192, P_MGRAY, P_LGRAY);
			for (int i = 0; i < 30; i++) {
				int x = (i * 89 + 17) % 256;
				int y = (i * 47 + 29) % 184;
				tRect(x, y, 3, 3, P_WHITE);
			}
			break;
		case C_STORM:
			tGrad(0, 192, P_PURPLE, P_DEEP);
			for (int i = 0; i < 18; i++) {
				int x = (i * 83 + 5) % 256;
				int y = (i * 127 + 11) % 170;
				tRect(x, y, 2, 12, P_LPURPLE);
			}
			break;
		case C_HAIL:
			tGrad(0, 192, P_SLATE, P_MGRAY);
			for (int i = 0; i < 20; i++) {
				int x = (i * 67 + 31) % 256;
				int y = (i * 91 + 3) % 180;
				tCircle(x, y, 2, P_WHITE);
			}
			break;
		default:
			tGrad(0, 192, P_SKY, P_LBLUE);
			break;
	}
}

static void topStatusScreen(void) {
	drawWallpaper(C_CLEAR, 1);
	tTextC(50, tr(L_APPNAME), P_WHITE, 3);
	tTextC(110, statusLine[0] ? statusLine : tr(L_LOADING), P_WHITE, 1);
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
	tTextC(8, c->name, P_WHITE, 2);

	u8 shadow = P_DGRAY;
	drawWeatherIcon(cond, isDay, 18, 34, 3, P_DEEP);

	char buf[64];
	if (g_cfg.unitF) {
		int t = (int)lroundf(dispTemp(g_wx.tempC));
		snprintf(buf, sizeof(buf), "%d", t);
	} else {
		snprintf(buf, sizeof(buf), "%d", (int)lroundf(g_wx.tempC));
	}
	int tx = 108;
	tText(tx + 2, 42 + 2, buf, shadow, 4);
	tText(tx, 42, buf, P_WHITE, 4);
	int w = tTextW(buf, 4);
	tText(tx + w + 4, 66, g_cfg.unitF ? "\xF8" "F" : "\xF8" "C", P_WHITE, 2);

	snprintf(buf, sizeof(buf), "%s", trCond(cond));
	tTextC(96, buf, P_WHITE, 1);

	// info panel
	tRect(0, 116, 256, 76, P_DEEP);
	tRect(0, 116, 256, 2, P_NBLUE);
	tRect(0, 190, 256, 2, P_NBLUE);

	int x0 = 8, x1 = 136;
	int y = 124;
	tText(x0, y, tr(L_FEELS), P_MGRAY, 1);
	snprintf(buf, sizeof(buf), "%d\xF8", (int)lroundf(dispTemp(g_wx.feelsC)));
	tText(x0 + 76, y, buf, P_WHITE, 1);

	tText(x0, y + 14, tr(L_HUM), P_MGRAY, 1);
	snprintf(buf, sizeof(buf), "%d%%", g_wx.humidity);
	tText(x0 + 76, y + 14, buf, P_WHITE, 1);

	tText(x0, y + 28, tr(L_WIND), P_MGRAY, 1);
	snprintf(buf, sizeof(buf), "%d km/h", (int)lroundf(g_wx.windKmh));
	tText(x0 + 76, y + 28, buf, P_WHITE, 1);

	tText(x1, y, tr(L_SUNRISE), P_MGRAY, 1);
	tText(x1 + 88, y, g_wx.sunrise[0] ? g_wx.sunrise : "--:--", P_WHITE, 1);
	tText(x1, y + 14, tr(L_SUNSET), P_MGRAY, 1);
	tText(x1 + 88, y + 14, g_wx.sunset[0] ? g_wx.sunset : "--:--", P_WHITE, 1);
	tText(x1, y + 28, tr(L_UPDATED), P_MGRAY, 1);
	tText(x1 + 88, y + 28, g_wx.curTime, P_WHITE, 1);
}

// ============================================================
// weather fetching
// ============================================================
static u32 framesSinceFetch = 0;

static void fetchWeather(void) {
	if (g_cfg.nCities == 0) return;
	snprintf(statusLine, sizeof(statusLine), "%s", tr(L_LOADING));
	renderTop();
	swiWaitForVBlank();
	swiWaitForVBlank();
	int err = L_ERRNET;
	if (weatherFetch(&g_cfg.cities[g_cfg.active], &g_wx, &err) == 0) {
		wxValid = true;
		setStatus("");
	} else {
		wxValid = false;
		setStatus(tr(err));
	}
	framesSinceFetch = 0;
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
	// simple URL encode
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
static int bMainPrev, bMainNext, bMainPlus, bMainWifi, bMainSet, bMainRef, bMainCity;

static void drawMain(void) {
	conClear();
	bMainPrev = conButton(0, 0, 3, "<");
	bMainPlus = conButton(26, 0, 6, "+");
	bMainNext = conButton(22, 0, 3, ">");
	if (g_cfg.nCities > 0) {
		char nm[48];
		snprintf(nm, sizeof(nm), "%.16s", g_cfg.cities[g_cfg.active].name);
		int w = strlen(nm);
		conText((32 - w) / 2, 1, nm);
	}

	if (!wxValid) {
		conText(0, 10, statusLine[0] ? statusLine : tr(L_LOADING));
	} else {
		// next hours strip
		conText(0, 4, "\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4\xC4");
		char line[64];
		int pos = 0;
		for (int i = 0; i < 4 && i < g_wx.nHours; i++) {
			pos += snprintf(line + pos, sizeof(line) - pos, "%s %c %2d\xF8  ",
				g_wx.hourTime[i], condGlyph(g_wx.hourCond[i], 1),
				(int)lroundf(dispTemp(g_wx.hourTemp[i])));
		}
		conText(0, 5, line);

		// forecast
		conText(0, 7, tr(L_FORECAST));
		for (int i = 0; i < g_wx.nDays && i < 6; i++) {
			char dt[8];
			snprintf(dt, sizeof(dt), "%.2s/%.2s", g_wx.dayDate[i], g_wx.dayDate[i] + 3);
			snprintf(line, sizeof(line), "%s  %s   %c  %3d\xF8 /%3d\xF8",
				trDay(g_wx.dayDow[i]), dt, condGlyph(g_wx.dayCond[i], 1),
				(int)lroundf(dispTemp(g_wx.dayMax[i])),
				(int)lroundf(dispTemp(g_wx.dayMin[i])));
			conText(0, 9 + i, line);
		}
	}

	bMainWifi = conButton(0, 20, 15, tr(L_WIFI));
	bMainSet = conButton(16, 20, 15, tr(L_SETTINGS));
	bMainRef = conButton(0, 16, 15, tr(L_REFRESH));
	bMainCity = conButton(16, 16, 15, tr(L_ADDCITY));
		if (statusLine[0]) conText(0, 23, statusLine);
}

static int nGeo = 0;
static GeoResult geo[8];
static int bAddCancel;

static void drawAdd(void) {
	conClear();
	conText(0, 0, tr(L_ADDCITY));
	conText(0, 1, tr(L_SETUP_HINT));
	bAddCancel = conButton(0, 21, 10, tr(L_CANCEL));
	if (nGeo > 0) {
		conText(0, 3, tr(L_RESULTS));
		for (int i = 0; i < nGeo; i++) {
			char line[64];
			snprintf(line, sizeof(line), ">%.30s", geo[i].name);
			conText(0, 5 + i * 2, line);
			if (geo[i].region[0]) conText(4, 6 + i * 2, geo[i].region);
		}
	}
}

static int bManageBack;
static void drawManage(void) {
	conClear();
	conText(0, 0, tr(L_RMCITY));
	bManageBack = conButton(0, 21, 10, tr(L_BACK));
	for (int i = 0; i < g_cfg.nCities; i++) {
		char line[48];
		snprintf(line, sizeof(line), "%s%.24s", i == g_cfg.active ? "*" : " ", g_cfg.cities[i].name);
		conText(0, 3 + i * 2, line);
		conText(28, 3 + i * 2, "x");
	}
}

static int bWifiBack, bWifiRescan;
static WlanBssDesc apList[16];
static int nAps = 0;
static int apTapped = -1;
static bool wifiBusy = false;

static void wifiProgress(int status, const char* ip) {
	snprintf(conLine1, sizeof(conLine1), "%s", assocStatusStr(status));
	snprintf(conLine2, sizeof(conLine2), "%s", ip ? ip : "");
	conText(0, 17, "                                        ");
	conText(0, 17, conLine1);
	conText(0, 18, conLine2);
}

static void drawWifi(void) {
	conClear();
	bWifiBack = conButton(0, 0, 8, tr(L_BACK));
	bWifiRescan = conButton(23, 0, 9, tr(L_RESCAN));

	if (wifiIsConnected()) {
		char buf[64];
		snprintf(buf, sizeof(buf), tr(L_CONNECTED));
		conText(0, 4, buf);
		snprintf(buf, sizeof(buf), tr(L_IP), wifiIpStr());
		conText(0, 5, buf);
	} else {
		conText(0, 4, tr(L_NOTCONN));
	}

	if (nAps < 0) {
		conText(0, 7, tr(L_ERRNET));
	} else if (nAps == 0) {
		conText(0, 7, tr(L_WIFI_NONE));
	} else {
		conText(0, 7, tr(L_WIFI_PICK));
		for (int i = 0; i < nAps && i < 8; i++) {
			char ssid[26];
			if (apList[i].ssid_len)
				snprintf(ssid, sizeof(ssid), "%.24s", apList[i].ssid);
			else
				snprintf(ssid, sizeof(ssid), "%s", tr(L_HIDDEN));
			unsigned mask = apList[i].auth_mask;
			int at = mask ? (31 - __builtin_clz(mask)) : 0;
			char line[64];
			snprintf(line, sizeof(line), "%c %.19s %s", 0xC6 + wlanCalcSignalStrength(apList[i].rssi),
				ssid, (mask & ~1) ? "\xCA" : " ");
			conText(0, 9 + i, line);
			(void)at;
		}
	}
	conText(0, 18, conLine1);
	conText(0, 19, conLine2);
	const char* hint = tr(L_HINT);
	char hint1[64], hint2[64];
	const char* nl = strchr(hint, '\n');
	if (nl) {
		snprintf(hint1, (size_t)(nl - hint) + 1, "%s", hint);
		snprintf(hint2, sizeof(hint2), "%s", nl + 1);
		hint1[32] = 0;
		hint2[32] = 0;
		conText(0, 21, hint1);
		conText(0, 22, hint2);
	}
}

static int bSetBack;
static void drawSettings(void) {
	conClear();
	bSetBack = conButton(0, 21, 10, tr(L_BACK));
	conText(0, 0, tr(L_SETTINGS));

	static const char* const langNames[LANG_COUNT] = {
		"English", "Francais", "Deutsch", "Italiano", "Espanol"
	};
	char row[48];
	snprintf(row, sizeof(row), "%s <", tr(L_LANGUAGE));
	conText(0, 3, row);
	conText(20, 3, langNames[g_cfg.lang]);
	conText(30, 3, ">");

	snprintf(row, sizeof(row), "%s <", tr(L_UNIT));
	conText(0, 6, row);
	conText(20, 6, unitName(g_cfg.unitF));
	conText(30, 6, ">");

	snprintf(row, sizeof(row), "%s <", tr(L_SERVER));
	conText(0, 9, row);
	conText(20, 9, srvName(g_cfg.server));
	conText(30, 9, ">");
}

// ============================================================
// connection flow
// ============================================================
static void slotsProgress(int slot, int status, const char* ip) {
	char buf[96];
	snprintf(buf, sizeof(buf), tr(L_ST_SLOT), slot);
	conText(0, 6, "                                    ");
	conText(0, 6, buf);
	conText(0, 8, "                                    ");
	conText(0, 8, assocStatusStr(status));
	if (ip) conText(0, 10, ip);
}

static bool connectSlotsScreen(void) {
	conClear();
	conText(0, 0, tr(L_CONNECTING));
	conText(0, 3, tr(L_ST_INIT));
	swiWaitForVBlank();

	if (!wifiInitRadio()) {
		conText(0, 6, tr(L_ST_OFF));
		return false;
	}

	int ok = wifiAutoConnectSlots(60 * 20, 1, slotsProgress);
	if (ok) {
		conText(0, 12, tr(L_ST_OK));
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
	conClear();
	conText(0, 3, tr(L_WIFI_SCAN));
	swiWaitForVBlank();
	nAps = wifiScan(apList, 16, 60 * 8);
	apTapped = -1;
}

static void interactiveConnect(WlanBssDesc* ap, const char* presetKey, int presetType, bool askKey) {
	unsigned mask = ap->auth_mask;
	int authType = mask ? (31 - __builtin_clz(mask)) : WlanBssAuthType_Open;
	if (presetKey && presetKey[0] && presetType >= 0) authType = presetType;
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
	conText(0, 15, tr(L_ST_CONN));
	char ssid[40];
	if (ap->ssid_len) snprintf(ssid, sizeof(ssid), "%.28s", ap->ssid);
	else snprintf(ssid, sizeof(ssid), "%s", tr(L_HIDDEN));
	conText(0, 16, ssid);
	conText(0, 17, "                    ");
	conText(0, 18, "                    ");

	bool ok = wifiConnectAP(ap, authType, key, strlen(key), wifiProgress);
	if (ok) {
		saveWifi(ap, authType, key);
		snprintf(conLine1, sizeof(conLine1), "%s", tr(L_ST_OK));
		snprintf(conLine2, sizeof(conLine2), "%s", wifiIpStr());
	} else {
		snprintf(conLine1, sizeof(conLine1), "%s", tr(L_ST_FAIL));
		conLine2[0] = 0;
	}
	wifiBusy = false;
}

static bool tryStoredWifi(void) {
	if (!g_cfg.wifiSsid[0] || g_cfg.wifiType < 0 || nAps <= 0) return false;
	for (int i = 0; i < nAps; i++) {
		if (apList[i].ssid_len == (unsigned)strlen(g_cfg.wifiSsid) &&
			memcmp(apList[i].ssid, g_cfg.wifiSsid, apList[i].ssid_len) == 0) {
			conText(0, 12, tr(L_ST_CONN));
			conText(0, 13, g_cfg.wifiSsid);
			bool ok = wifiConnectAP(&apList[i], g_cfg.wifiType, g_cfg.wifiKey,
				strlen(g_cfg.wifiKey), wifiProgress);
			if (ok) {
				conText(0, 15, tr(L_ST_OK));
				return true;
			}
		}
	}
	return false;
}

// ============================================================
// main loop handling
// ============================================================
static void cityFetchOrStatus(void) {
	fetchWeather();
}

static void nextCity(int dir) {
	if (g_cfg.nCities == 0) return;
	g_cfg.active = (g_cfg.active + dir + g_cfg.nCities) % g_cfg.nCities;
	cfgSave();
	cityFetchOrStatus();
}

int main(void) {
	fatInitDefault();
	cfgLoad();
	uiInit();

	bool connected = connectSlotsScreen();

	if (!connected) {
		conClear();
		conText(0, 3, tr(L_WIFI_SCAN));
		swiWaitForVBlank();
		nAps = wifiScan(apList, 16, 60 * 8);
		apTapped = -1;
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

	while (pmMainLoop()) {
		uiFrameStart();
		scanKeys();
		touchPosition tp;
		touchRead(&tp);
		uiPollTouch(tp);
		u32 pressed = keysDown();

		switch (view) {
			case V_MAIN:
				drawMain();
				break;
			case V_ADD:
				drawAdd();
				break;
			case V_MANAGE:
				drawManage();
				break;
			case V_WIFI:
				if (!wifiBusy) drawWifi();
				break;
			case V_SETTINGS:
				drawSettings();
				break;
			case V_SETUP:
				drawAdd();
				break;
			default:
				break;
		}

		swiWaitForVBlank();

		if (pressed & KEY_B && (view == V_WIFI || view == V_SETTINGS || view == V_MANAGE || view == V_ADD)) {
			view = (g_cfg.nCities == 0) ? V_SETUP : V_MAIN;
			if (view == V_SETUP) doScan();
			continue;
		}

		// auto refresh every ~15 minutes
		framesSinceFetch++;
		if (wxValid && framesSinceFetch > 15 * 60 * 60) fetchWeather();

		int btn = uiButtonTouch();

		switch (view) {
			case V_MAIN: {
				if (pressed & KEY_LEFT) nextCity(-1);
				else if (pressed & KEY_RIGHT) nextCity(1);
				if (btn == bMainPrev) nextCity(-1);
				else if (btn == bMainNext) nextCity(1);
				else if (btn == bMainPlus || btn == bMainCity) {
					nGeo = 0;
					view = V_ADD;
				} else if (btn == bMainWifi) {
					prevView = V_MAIN;
					conLine1[0] = 0;
					conLine2[0] = 0;
					doScan();
					view = V_WIFI;
				} else if (btn == bMainSet) {
					view = V_SETTINGS;
				} else if (btn == bMainRef) {
					fetchWeather();
				}
				break;
			}
			case V_ADD:
			case V_SETUP: {
				if (btn == bAddCancel) {
					view = (g_cfg.nCities == 0) ? V_SETUP : V_MAIN;
					break;
				}
				// search button = whole top area
				if (uiTapIn(0, 0, 32, 2)) {
					uiAckTap();
					char q[64] = "";
					if (uiKeyboard(q, sizeof(q), tr(L_SEARCH)) == 1 && q[0]) {
						int prevActive = g_cfg.active;
						g_cfg.lang = g_cfg.lang; // keep
						conClear();
						conText(0, 1, tr(L_SEARCH));
						conText(0, 2, q);
						conText(0, 4, tr(L_LOADING));
						swiWaitForVBlank();
						nGeo = geocode(q, geo, 6);
						if (g_cfg.nCities == 0) {
							if (nGeo > 0) {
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
							} else {
								conText(0, 6, tr(L_WIFI_NONE));
								for (int i = 0; i < 60; i++) swiWaitForVBlank();
							}
						} else if (nGeo == 0) {
							conText(0, 6, tr(L_WIFI_NONE));
							for (int i = 0; i < 60; i++) swiWaitForVBlank();
						}
						g_cfg.active = (g_cfg.nCities > 0) ? g_cfg.active : prevActive;
					}
					break;
				}
				// result tap
				if (nGeo > 0) {
					for (int i = 0; i < nGeo; i++) {
						if (uiTapIn(0, 5 + i * 2, 32, 2)) {
							uiAckTap();
							if (g_cfg.nCities == 0) g_cfg.nCities = 0;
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
				if (btn == bAddCancel) view = (g_cfg.nCities == 0) ? V_SETUP : V_MAIN;
				break;
			}
			case V_MANAGE: {
				if (btn == bManageBack) {
					view = V_MAIN;
					break;
				}
				for (int i = 0; i < g_cfg.nCities; i++) {
					if (uiTapIn(28, 3 + i * 2, 4, 2)) {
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
						break;
					}
					if (uiTapIn(0, 3 + i * 2, 26, 2)) {
						uiAckTap();
						g_cfg.active = i;
						cfgSave();
						fetchWeather();
						break;
					}
				}
				break;
			}
			case V_WIFI: {
				if (btn == bWifiBack) {
					view = (g_cfg.nCities == 0) ? V_SETUP : (prevView == V_MAIN ? V_MAIN : V_MAIN);
					break;
				}
				if (btn == bWifiRescan) {
					doScan();
					break;
				}
				if (!wifiBusy && nAps > 0) {
					for (int i = 0; i < nAps && i < 8; i++) {
						if (uiTapIn(0, 9 + i, 32, 1)) {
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
				if (uiTapIn(0, 3, 32, 2)) {
					uiAckTap();
					g_cfg.lang = (g_cfg.lang + 1) % LANG_COUNT;
					cfgSave();
				} else if (uiTapIn(0, 6, 32, 2)) {
					uiAckTap();
					g_cfg.unitF = !g_cfg.unitF;
					cfgSave();
				} else if (uiTapIn(0, 9, 32, 2)) {
					uiAckTap();
					g_cfg.server = (g_cfg.server + 1) % SRV_COUNT;
					cfgSave();
				}
				break;
			}
			default:
				break;
		}
	}

	return 0;
}

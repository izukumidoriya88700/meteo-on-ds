// Meteo DS - common definitions
#ifndef COMMON_H
#define COMMON_H

#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>

#define MAX_CITIES 8
#define WIFI_KEY_MAX 64

typedef struct {
	char name[48];
	float lat;
	float lon;
} City;

typedef struct {
	int lang;        // 0=EN 1=FR 2=DE 3=IT 4=ES
	int unitF;       // 0=C 1=F
	int server;      // 0=Open-Meteo 1=wttr.in
	int stationMin;  // station refresh interval in minutes (1,2,5,10,60)
	City cities[MAX_CITIES];
	int nCities;
	int active;
	char wifiSsid[33];
	int wifiType;                  // -1 none, else WlanBssAuthType
	char wifiKey[WIFI_KEY_MAX + 1];
} Config;

typedef struct {
	int cond;        // internal condition id
	int isDay;
	float tempC, feelsC, windKmh;
	int humidity;
	int windDir;     // degrees, 0 = north
	char curTime[6];   // HH:MM local
	char sunrise[6];
	char sunset[6];
	int nHours;
	int hourCond[24];
	float hourTemp[24];
	char hourTime[24][6];
	int nDays;
	int dayCond[7];
	int dayDow[7];   // 0=Monday
	float dayMax[7], dayMin[7];
	char dayDate[7][6]; // dd/mm
} Weather;

extern Config g_cfg;

void cfgLoad(void);
void cfgSave(void);

const char* tr(int id);
const char* trDay(int dow);      // 0=Mon..6=Sun
const char* trCond(int cond);
const char* trAuth(int t);

int weatherFetch(const City* city, Weather* out, int* errStage);
int wmoToCond(int wmo);
int wttrToCond(int code);

int httpGet(const char* host, const char* path, char* out, int outSize);

// ui
void uiInit(void);
void uiShow(void);                           // enable both screens after first full draw
u8   blendC(u8 c0, u8 c1, int t);           // blend two palette colors (t: 0..256)
int  uiButtonTouch(void);                 // returns pressed button id this frame or -1
void uiFrameStart(void);
void uiFrameEnd(void);

// top screen drawing (bitmap)
void tClear(void);
void tRect(int x, int y, int w, int h, u8 color);
void tGrad(int y0, int y1, u8 c0, u8 c1);
void tHLine(int x0, int x1, int y, u8 color);
void tVLine(int x, int y0, int y1, u8 color);
void tCircle(int cx, int cy, int r, u8 color);
void tRoundRect(int x, int y, int w, int h, int r, u8 fill, u8 border);
void tGlassRect(int x, int y, int w, int h, int r, u8 cTop, u8 cBot, u8 border);
void tText(int x, int y, const char* utf8, u8 color, int scale);
int  tTextW(const char* utf8, int scale);
void tTextC(int y, const char* utf8, u8 color, int scale);
void tShadowText(int x, int y, const char* utf8, u8 color, int scale);
void tShadowTextC(int y, const char* utf8, u8 color, int scale);
void drawWeatherIcon(int cond, int isDay, int x, int y, int scale, u8 bgColor);
void drawWifiBars(int x, int y, int level, u8 color);
void tPixel(int x, int y, u8 color);

// bottom screen drawing (bitmap)
void bClear(void);
void bRect(int x, int y, int w, int h, u8 color);
void bGrad(int y0, int y1, u8 c0, u8 c1);
void bRoundRect(int x, int y, int w, int h, int r, u8 fill, u8 border);
void bGlassRect(int x, int y, int w, int h, int r, u8 cTop, u8 cBot, u8 border);
void bText(int x, int y, const char* utf8, u8 color, int scale);
int  bTextW(const char* utf8, int scale);
void bCircle(int cx, int cy, int r, u8 color);
void bPixel(int x, int y, u8 color);
void bCopyFromTop(void);                      // mirror top bitmap onto bottom
void bTextC(int y, const char* utf8, u8 color, int scale);
int  bButton(int x, int y, int w, int h, const char* label, bool accent); // draws, registers, returns id
void bWifiBars(int x, int y, int level, u8 color);

// generic region tap check (pixel rects); call uiAckTap after handling a tap
bool uiTapIn(int x, int y, int w, int h);
void uiAckTap(void);
void uiPollTouch(touchPosition tp);

// keyboard (blocking, returns 1 ok / 0 cancel)
int uiKeyboard(char* out, int maxLen, const char* title);

// utf8 -> custom font codepage conversion (in ui.c)
int utf8ToFont(const unsigned char* in, unsigned char* out, int outMax);

// wifi.c
bool wifiInitRadio(void);
int  wifiAutoConnectSlots(int slotTrySeconds, int retries, void (*progress)(int slot, int status, const char* ip));
int  wifiScan(WlanBssDesc* out, int max, int timeoutFrames);
int  wifiConnectAP(WlanBssDesc* bss, int authType, const char* key,
	void (*progress)(int status, const char* ip));
void wifiDisconnect(void);
const char* wifiIpStr(void);
bool wifiIsConnected(void);
const char* assocStatusStr(int st);

#endif

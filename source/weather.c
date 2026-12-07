#include "common.h"
#include "weather.h"
#include "lang.h"
#include "json.h"
#include "http.h"

static char httpBuf[80 * 1024];

int wmoToCond(int w) {
	if (w == 0) return C_CLEAR;
	if (w == 1 || w == 2) return C_PARTLY;
	if (w == 3) return C_OVERCAST;
	if (w == 45 || w == 48) return C_FOG;
	if (w == 51 || w == 53 || w == 55) return C_DRIZZLE;
	if (w == 56 || w == 57) return C_FREEZE;
	if (w >= 61 && w <= 65) return C_RAIN;
	if (w == 66 || w == 67) return C_FREEZE;
	if ((w >= 71 && w <= 77) || w == 85 || w == 86) return C_SNOW;
	if (w >= 80 && w <= 82) return C_SHOWERS;
	if (w == 95) return C_STORM;
	if (w == 96 || w == 99) return C_HAIL;
	return C_CLOUDY;
}

int wttrToCond(int c) {
	switch (c) {
		case 113: return C_CLEAR;
		case 116: return C_PARTLY;
		case 119: return C_CLOUDY;
		case 122: return C_OVERCAST;
		case 143: case 248: case 260: return C_FOG;
		case 176: case 263: case 266: case 268: case 293: case 353: return C_DRIZZLE;
		case 296: case 302: case 305: case 308: return C_RAIN;
		case 299: case 356: case 359: return C_SHOWERS;
		case 350: case 374: case 377: case 394: return C_FREEZE;
		case 200: case 386: case 389: case 392: case 395: return C_STORM;
		case 96: case 99: return C_HAIL;
		default:
			if (c == 179 || c == 182 || c == 185 || c == 227 || c == 230 ||
				(c >= 320 && c <= 329) || c == 335 || (c >= 368 && c <= 371) ||
				(c >= 362 && c <= 367)) return C_SNOW;
			return C_CLOUDY;
	}
}

int dayOfWeek(int y, int m, int d) {
	static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
	if (m < 3) y -= 1;
	return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static void timeFromIso(const char* iso, char* out, int max) {
	const char* t = strchr(iso, 'T');
	if (t && strlen(t) >= 6) snprintf(out, max, "%.5s", t + 1);
	else snprintf(out, max, "--:--");
}

static void dateFromIso(const char* iso, char* out, int max) {
	if (strlen(iso) >= 10) snprintf(out, max, "%.2s/%.2s", iso + 8, iso + 5);
	else snprintf(out, max, "--/--");
}

static int parseTimeHM(const char* s, int* h, int* m) {
	while (*s == ' ') s++;
	if (strchr(s, ':')) {
		if (sscanf(s, "%d:%d", h, m) == 2) return 1;
	}
	if (*s >= '0' && *s <= '9') {
		int v = atoi(s);
		*h = (v / 100) % 24;
		*m = 0;
		return 1;
	}
	return 0;
}

static int fetchOpenMeteo(const City* city, Weather* out) {
	char path[512];
	snprintf(path, sizeof(path),
		"/v1/forecast?latitude=%.4f&longitude=%.4f"
		"&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m,wind_direction_10m"
		"&hourly=temperature_2m,weather_code"
		"&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset"
		"&timezone=auto&forecast_days=6&forecast_hours=24",
		city->lat, city->lon);

	int n = httpGet("api.open-meteo.com", path, httpBuf, sizeof(httpBuf) - 1);
	if (n < 0 || !strstr(httpBuf, "temperature")) return -1;

	const char* cur = jsonValue(httpBuf, "current");
	if (!cur) return -1;

	out->tempC = jsonNum(cur, "temperature_2m");
	out->feelsC = jsonNum(cur, "apparent_temperature");
	out->humidity = (int)jsonNum(cur, "relative_humidity_2m");
	out->windKmh = jsonNum(cur, "wind_speed_10m");
	out->windDir = (int)jsonNum(cur, "wind_direction_10m");
	out->cond = wmoToCond((int)jsonNum(cur, "weather_code"));
	out->isDay = (int)jsonNum(cur, "is_day");

	char tmp[32];
	jsonStr(cur, "time", tmp, sizeof(tmp));
	timeFromIso(tmp, out->curTime, sizeof(out->curTime));

	out->nHours = 0;
	const char* hsec = jsonValue(httpBuf, "hourly");
	if (hsec) {
		for (int i = 0; i < 24; i++) {
			const char* te = jsonElem(jsonArray(hsec, "temperature_2m"), i);
			const char* ce = jsonElem(jsonArray(hsec, "weather_code"), i);
			char ht[32];
			if (!te || !ce || !jsonArrStr(hsec, "time", i, ht, sizeof(ht))) break;
			timeFromIso(ht, out->hourTime[out->nHours], sizeof(out->hourTime[0]));
			out->hourTemp[out->nHours] = (float)atof(te);
			out->hourCond[out->nHours] = wmoToCond((int)atof(ce));
			out->nHours++;
		}
	}

	out->nDays = 0;
	const char* dsec = jsonValue(httpBuf, "daily");
	if (dsec) {
		for (int i = 0; i < 6; i++) {
			char dt[32];
			if (!jsonArrStr(dsec, "time", i, dt, sizeof(dt))) break;
			const char* me = jsonElem(jsonArray(dsec, "temperature_2m_max"), i);
			const char* ne = jsonElem(jsonArray(dsec, "temperature_2m_min"), i);
			const char* we = jsonElem(jsonArray(dsec, "weather_code"), i);
			if (!me || !ne || !we) break;
			dateFromIso(dt, out->dayDate[out->nDays], sizeof(out->dayDate[0]));
			int y = 0, mo = 0, d = 0;
			sscanf(dt, "%d-%d-%d", &y, &mo, &d);
			out->dayDow[out->nDays] = (dayOfWeek(y, mo, d) + 6) % 7;
			out->dayCond[out->nDays] = wmoToCond((int)atof(we));
			out->dayMax[out->nDays] = (float)atof(me);
			out->dayMin[out->nDays] = (float)atof(ne);
			out->nDays++;
		}
		char sr[32], ss[32];
		if (jsonArrStr(dsec, "sunrise", 0, sr, sizeof(sr)))
			timeFromIso(sr, out->sunrise, sizeof(out->sunrise));
		if (jsonArrStr(dsec, "sunset", 0, ss, sizeof(ss)))
			timeFromIso(ss, out->sunset, sizeof(out->sunset));
	}
	return 0;
}

static void urlEncode(char* out, int max, const char* s) {
	int i = 0;
	for (; *s && i < max - 4; s++) {
		unsigned char c = *s;
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
			c == '-' || c == '_' || c == '.' || c == '~') {
			out[i++] = c;
		} else {
			i += snprintf(out + i, max - i, "%%%02X", c);
		}
	}
	out[i] = 0;
}

static int fetchWttr(const City* city, Weather* out) {
	char enc[160];
	urlEncode(enc, sizeof(enc), city->name);
	char path[256];
	snprintf(path, sizeof(path), "/%s?format=j1", enc);

	int n = httpGet("wttr.in", path, httpBuf, sizeof(httpBuf) - 1);
	if (n < 0 || !strstr(httpBuf, "current_condition")) return -1;

	const char* cc = jsonElem(jsonArray(httpBuf, "current_condition"), 0);
	if (!cc) return -1;

	out->tempC = jsonNum(cc, "temp_C");
	out->feelsC = jsonNum(cc, "FeelsLikeC");
	out->humidity = (int)jsonNum(cc, "humidity");
	out->windKmh = jsonNum(cc, "windspeedKmph");
	out->windDir = (int)jsonNum(cc, "winddirDegree");
	out->cond = wttrToCond((int)jsonNum(cc, "weatherCode"));
	out->isDay = 1;

	char tmp[40];
	if (jsonArrStr(cc, "localObsDateTime", 0, tmp, sizeof(tmp)) && strchr(tmp, 'T'))
		timeFromIso(tmp, out->curTime, sizeof(out->curTime));
	else
		snprintf(out->curTime, sizeof(out->curTime), "--:--");

	out->nDays = 0;
	for (int i = 0; i < 3; i++) {
		const char* w = jsonElem(jsonArray(httpBuf, "weather"), i);
		if (!w) break;
		char dt[32];
		jsonStr(w, "date", dt, sizeof(dt));
		dateFromIso(dt, out->dayDate[out->nDays], sizeof(out->dayDate[0]));
		{
			int y = 0, mo = 0, d = 0;
			sscanf(dt, "%d-%d-%d", &y, &mo, &d);
			out->dayDow[out->nDays] = (dayOfWeek(y, mo, d) + 6) % 7;
		}
		out->dayMax[out->nDays] = jsonNum(w, "maxtempC");
		out->dayMin[out->nDays] = jsonNum(w, "mintempC");
		const char* h4 = jsonElem(jsonArray(w, "hourly"), 4);
		out->dayCond[out->nDays] = h4 ? wttrToCond((int)jsonNum(h4, "weatherCode")) : C_CLOUDY;
		out->nDays++;
	}

	out->nHours = 0;
	const char* w0 = jsonElem(jsonArray(httpBuf, "weather"), 0);
	if (w0) {
		for (int i = 0; i < 8; i++) {
			const char* h = jsonElem(jsonArray(w0, "hourly"), i);
			if (!h) break;
			int hh = 0, mm = 0;
			char ht[16];
			jsonStr(h, "time", ht, sizeof(ht));
			if (!parseTimeHM(ht, &hh, &mm)) continue;
			snprintf(out->hourTime[out->nHours], sizeof(out->hourTime[0]), "%02d:%02d", hh, mm);
			out->hourTemp[out->nHours] = jsonNum(h, "tempC");
			out->hourCond[out->nHours] = wttrToCond((int)jsonNum(h, "weatherCode"));
			out->nHours++;
		}
	}

	const char* a0 = w0 ? jsonElem(jsonArray(w0, "astronomy"), 0) : NULL;
	if (a0) {
		jsonStr(a0, "sunrise", tmp, sizeof(tmp));
		snprintf(out->sunrise, sizeof(out->sunrise), "%.5s", tmp);
		jsonStr(a0, "sunset", tmp, sizeof(tmp));
		snprintf(out->sunset, sizeof(out->sunset), "%.5s", tmp);
	}
	return 0;
}

int weatherFetch(const City* city, Weather* out, int* errStage) {
	memset(out, 0, sizeof(*out));
	out->isDay = 1;
	int r = (g_cfg.server == SRV_WTTR) ? fetchWttr(city, out) : fetchOpenMeteo(city, out);
	if (r != 0) {
		*errStage = L_ERRNET;
		return -1;
	}
	if (out->nDays == 0) {
		*errStage = L_ERRDATA;
		return -1;
	}
	return 0;
}

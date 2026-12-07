#include "common.h"
#include "lang.h"
#include <fat.h>

#define CFG_PATH "/data/meteonds.cfg"

static char* unesc(char* s) {
	char* o = s;
	char* p = s;
	while (*p) {
		if (p[0] == '\\' && p[1] == '|') { *o++ = '|'; p += 2; }
		else if (p[0] == '\\' && p[1] == '\\') { *o++ = '\\'; p += 2; }
		else *o++ = *p++;
	}
	*o = 0;
	return s;
}

static void esc(char* out, int n, const char* s) {
	int i = 0;
	for (; *s && i < n - 2; s++) {
		if (*s == '|' || *s == '\\') out[i++] = '\\';
		out[i++] = *s;
	}
	out[i] = 0;
}

void cfgLoad(void) {
	memset(&g_cfg, 0, sizeof(g_cfg));
	g_cfg.lang = LANG_EN;
	g_cfg.server = SRV_OPENMETEO;
	g_cfg.wifiType = -1;
	g_cfg.stationMin = 5;

	FILE* f = fopen(CFG_PATH, "r");
	if (!f) return;

	char line[512];
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		char* eq = strchr(line, '=');
		if (!eq) continue;
		*eq = 0;
		char* val = eq + 1;
		if (!strcmp(line, "lang")) g_cfg.lang = atoi(val);
		else if (!strcmp(line, "unit")) g_cfg.unitF = atoi(val);
		else if (!strcmp(line, "server")) g_cfg.server = atoi(val);
		else if (!strcmp(line, "station")) g_cfg.stationMin = atoi(val);
		else if (!strcmp(line, "active")) g_cfg.active = atoi(val);
		else if (!strcmp(line, "city")) {
			// name|lat|lon
			char* p1 = strchr(val, '|');
			if (p1) {
				*p1 = 0;
				char* p2 = strchr(p1 + 1, '|');
				if (p2 && g_cfg.nCities < MAX_CITIES) {
					*p2 = 0;
					City* c = &g_cfg.cities[g_cfg.nCities++];
					strncpy(c->name, unesc(val), sizeof(c->name) - 1);
					c->lat = atof(p1 + 1);
					c->lon = atof(p2 + 1);
				}
			}
		} else if (!strcmp(line, "wifi")) {
			// ssid|type|key
			char* p1 = strchr(val, '|');
			if (p1) {
				*p1 = 0;
				char* p2 = strchr(p1 + 1, '|');
				if (p2) {
					*p2 = 0;
					strncpy(g_cfg.wifiSsid, unesc(val), sizeof(g_cfg.wifiSsid) - 1);
					g_cfg.wifiType = atoi(p1 + 1);
					strncpy(g_cfg.wifiKey, unesc(p2 + 1), sizeof(g_cfg.wifiKey) - 1);
				}
			}
		}
	}
	fclose(f);

	if (g_cfg.lang >= LANG_COUNT) g_cfg.lang = LANG_EN;
	if (g_cfg.server >= SRV_COUNT) g_cfg.server = SRV_OPENMETEO;
	if (g_cfg.stationMin != 1 && g_cfg.stationMin != 2 &&
		g_cfg.stationMin != 10 && g_cfg.stationMin != 60) g_cfg.stationMin = 5;
	if (g_cfg.nCities == 0) g_cfg.active = 0;
	if (g_cfg.active >= g_cfg.nCities) g_cfg.active = 0;
}

void cfgSave(void) {
	fatInitDefault();
	mkdir("/data", 0777);
	FILE* f = fopen(CFG_PATH, "w");
	if (!f) return;
	fprintf(f, "lang=%d\n", g_cfg.lang);
	fprintf(f, "unit=%d\n", g_cfg.unitF);
	fprintf(f, "server=%d\n", g_cfg.server);
	fprintf(f, "station=%d\n", g_cfg.stationMin);
	fprintf(f, "active=%d\n", g_cfg.active);
	char buf[128];
	for (int i = 0; i < g_cfg.nCities; i++) {
		esc(buf, sizeof(buf), g_cfg.cities[i].name);
		fprintf(f, "city=%s|%.4f|%.4f\n", buf, g_cfg.cities[i].lat, g_cfg.cities[i].lon);
	}
	if (g_cfg.wifiSsid[0]) {
		char buf2[160];
		esc(buf, sizeof(buf), g_cfg.wifiSsid);
		esc(buf2, sizeof(buf2), g_cfg.wifiKey);
		fprintf(f, "wifi=%s|%d|%s\n", buf, g_cfg.wifiType, buf2);
	}
	fclose(f);
}

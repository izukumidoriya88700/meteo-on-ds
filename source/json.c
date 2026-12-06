#include "common.h"
#include "json.h"

static const char* skipValue(const char* p) {
	if (*p == '"') {
		p++;
		while (*p && *p != '"') {
			if (*p == '\\' && p[1]) p++;
			p++;
		}
		return *p ? p + 1 : p;
	}
	if (*p == '{' || *p == '[') {
		char open = *p;
		char close = (open == '{') ? '}' : ']';
		int depth = 0;
		while (*p) {
			if (*p == '"') {
				p = skipValue(p);
				continue;
			}
			if (*p == open) depth++;
			else if (*p == close) {
				depth--;
				if (depth == 0) return p + 1;
			}
			p++;
		}
		return p;
	}
	while (*p && *p != ',' && *p != '}' && *p != ']') p++;
	return p;
}

static const char* findKey(const char* js, const char* key) {
	char pat[64];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char* p = js;
	int klen = strlen(pat);
	while ((p = strchr(p, pat[0])) != NULL) {
		if (!strncasecmp(p, pat, klen)) {
			const char* q = p + klen;
			while (*q == ' ' || *q == ':' || *q == '\n' || *q == '\r' || *q == '\t') q++;
			return q;
		}
		p++;
	}
	return NULL;
}

const char* jsonValue(const char* js, const char* key) {
	return findKey(js, key);
}

const char* jsonArray(const char* js, const char* key) {
	const char* v = findKey(js, key);
	if (!v || *v != '[') return NULL;
	return v;
}

const char* jsonElem(const char* arr, int idx) {
	if (!arr || *arr != '[') return NULL;
	const char* p = arr + 1;
	int elem = 0;
	while (*p) {
		if (*p == ']') return NULL;
		if (elem == idx) return p;
		p = skipValue(p);
		while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
		if (*p == ',') p++;
		while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
		elem++;
	}
	return NULL;
}

double jsonNumAt(const char* v) {
	if (!v) return 0;
	if (*v == '"') v++;
	return atof(v);
}

void jsonStrAt(const char* v, char* out, int max) {
	if (!v) { out[0] = 0; return; }
	if (*v == '"') {
		v++;
		int i = 0;
		while (*v && *v != '"' && i < max - 1) {
			if (*v == '\\' && v[1]) {
				v++;
				if (*v == 'n') { out[i++] = '\n'; v++; continue; }
				if (*v == 'u' && v[1] && v[2] && v[3] && v[4]) {
					unsigned cp = (unsigned)strtol(v + 1, NULL, 16) & 0xFFFF;
					v += 4;
					if (cp < 0x80) out[i++] = cp;
					else if (cp < 0x800) {
						out[i++] = 0xC0 | (cp >> 6);
						out[i++] = 0x80 | (cp & 0x3F);
					} else {
						out[i++] = 0xE0 | (cp >> 12);
						out[i++] = 0x80 | ((cp >> 6) & 0x3F);
						out[i++] = 0x80 | (cp & 0x3F);
					}
					v++;
					continue;
				}
			}
			out[i++] = *v++;
		}
		out[i] = 0;
	} else {
		const char* p = v;
		int i = 0;
		while (*p && *p != ',' && *p != '}' && *p != ']' && i < max - 1) out[i++] = *p++;
		out[i] = 0;
	}
}

double jsonNum(const char* js, const char* key) {
	return jsonNumAt(jsonValue(js, key));
}

void jsonStr(const char* js, const char* key, char* out, int max) {
	jsonStrAt(jsonValue(js, key), out, max);
}

bool jsonArrStr(const char* js, const char* key, int idx, char* out, int max) {
	const char* arr = jsonArray(js, key);
	const char* e = jsonElem(arr, idx);
	if (!e) return false;
	jsonStrAt(e, out, max);
	return true;
}

double jsonArrNum(const char* js, const char* key, int idx) {
	const char* arr = jsonArray(js, key);
	return jsonNumAt(jsonElem(arr, idx));
}

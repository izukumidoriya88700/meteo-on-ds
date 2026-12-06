#include "common.h"
#include "wifi.h"
#include <dswifi9.h>
#include <wfc.h>
#include <calico/nds/wlmgr.h>
#include <netinet/in.h>

// Auth data and target BSS must live in main RAM (read by the ARM7 via DMA)
static WlanAuthData s_auth;
static WlanBssDesc s_target;
static char s_ipStr[20];

bool wifiInitRadio(void) {
	return Wifi_InitDefault(INIT_ONLY);
}

bool wifiTwlMode(void) {
	return systemIsTwlMode();
}

static void refreshIp(void) {
	unsigned ip = Wifi_GetIP();
	snprintf(s_ipStr, sizeof(s_ipStr), "%u.%u.%u.%u",
		ip & 0xFF, (ip >> 8) & 0xFF, (ip >> 16) & 0xFF, (ip >> 24) & 0xFF);
}

const char* wifiIpStr(void) {
	return s_ipStr;
}

bool wifiIsConnected(void) {
	return Wifi_AssocStatus() == ASSOCSTATUS_ASSOCIATED;
}

// Wait until the wireless manager can accept a new command (async state machine)
static bool waitIdle(int timeoutFrames) {
	for (int i = 0; i < timeoutFrames; i++) {
		WlMgrState st = wlmgrGetState();
		if (st == WlMgrState_Stopped || st == WlMgrState_Idle) return true;
		swiWaitForVBlank();
	}
	return false;
}

// Pick the best auth type usable on this system for the given network mask.
// WPA requires DSi mode (the DS-mode radio only supports Open/WEP).
static int pickAuth(unsigned mask) {
	unsigned usable = mask;
	if (!systemIsTwlMode()) usable &= 0x0F; // keep Open + WEP only
	if (usable == 0) return WlanBssAuthType_Open;
	// prefer the highest type available (WPA2-AES > ... > WEP > Open)
	return 31 - __builtin_clz(usable);
}

int wifiPickAuth(unsigned authMask) {
	return pickAuth(authMask);
}

int wifiAutoConnectSlots(int timeoutFrames, int retries, void (*progress)(int slot, int status, const char* ip)) {
	wfcLoadFromNvram();
	unsigned nslots = wfcGetNumSlots();
	if (nslots == 0) {
		if (progress) progress(0, ASSOCSTATUS_DISCONNECTED, NULL);
		return 0;
	}

	for (int attempt = 0; attempt <= retries; attempt++) {
		wlmgrDisassociate();
		waitIdle(120);

		bool started = false;
		for (int i = 0; i < 120 && !started; i++) {
			started = wfcBeginAutoConnect();
			if (!started) swiWaitForVBlank();
		}
		if (!started) continue;

		int frames = 0;
		int lastSt = -1;
		while (frames < timeoutFrames) {
			swiWaitForVBlank();
			int st = Wifi_AssocStatus();
			if (st != lastSt) {
				refreshIp();
				if (progress) progress((int)wfcGetActiveSlot() + 1, st, st == ASSOCSTATUS_ASSOCIATED ? s_ipStr : NULL);
				lastSt = st;
			}
			if (st == ASSOCSTATUS_ASSOCIATED) {
				refreshIp();
				if (progress) progress((int)wfcGetActiveSlot() + 1, st, s_ipStr);
				return 1;
			}
			if (st == ASSOCSTATUS_DISCONNECTED) break;
			frames++;
		}
	}
	if (progress) progress(0, ASSOCSTATUS_DISCONNECTED, NULL);
	return 0;
}

int wifiScan(WlanBssDesc* out, int max, int timeoutFrames) {
	static const WlanBssScanFilter filter = {
		.channel_mask = UINT32_MAX,
		.target_bssid = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
	};

	wlmgrDisassociate();
	waitIdle(120);

	bool started = false;
	for (int i = 0; i < 120 && !started; i++) {
		started = wfcBeginScan(&filter);
		if (!started) swiWaitForVBlank();
	}
	if (!started) return -1;

	unsigned count = 0;
	WlanBssDesc* list = NULL;
	int frames = 0;
	while (frames < timeoutFrames) {
		swiWaitForVBlank();
		list = wfcGetScanBssList(&count);
		if (list) break;
		frames++;
	}
	if (!list || count == 0) return 0;

	int n = (count > (unsigned)max) ? max : (int)count;
	memcpy(out, list, n * sizeof(WlanBssDesc));
	return n;
}

// Fill s_auth with WEP key bytes from the user string.
// Accepts hex (10/26/32 chars) or ASCII (5/13/16 chars). Sets *outType.
static int parseWepKey(const char* in, int* outType) {
	int n = in ? strlen(in) : 0;
	int need = 0;
	if (n == 10 || n == 5) need = 5;
	else if (n == 26 || n == 13) need = 13;
	else if (n == 32 || n == 16) need = 16;
	if (need == 0) return 0;

	*outType = (need == 5) ? WlanBssAuthType_WEP_40
		: (need == 13) ? WlanBssAuthType_WEP_104
		: WlanBssAuthType_WEP_128;

	if (n == need) return need; // ASCII key: raw bytes

	// hex form
	for (int i = 0; i < n; i++) {
		char c = in[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return 0;
	}
	for (int i = 0; i < need; i++) {
		char hi = in[i * 2], lo = in[i * 2 + 1];
		s_auth.wep_key[i] = (u8)((hi <= '9' ? hi - '0' : (hi | 32) - 'a' + 10) << 4 |
			(lo <= '9' ? lo - '0' : (lo | 32) - 'a' + 10));
	}
	return need;
}

int wifiConnectAP(WlanBssDesc* bss, int authType, const char* key,
	void (*progress)(int status, const char* ip)) {

	memcpy(&s_target, bss, sizeof(s_target));
	memset(&s_auth, 0, sizeof(s_auth));

	unsigned mask = s_target.auth_mask;
	int type = authType;
	if (type == WlanBssAuthType_Open && (mask & ~1u)) type = pickAuth(mask);

	if (type >= WlanBssAuthType_WPA_PSK_TKIP) {
		if (!systemIsTwlMode()) return WC_WPA_TWL;
		if (!key || !key[0]) return WC_BADKEY;
		if (!wfcDeriveWpaKey(&s_auth, s_target.ssid, s_target.ssid_len, key, strlen(key))) {
			return WC_WPA_TWL;
		}
	} else if (type != WlanBssAuthType_Open) {
		if (parseWepKey(key ? key : "", &type) == 0) return WC_BADKEY;
	} else {
		type = WlanBssAuthType_Open;
	}
	s_target.auth_type = (WlanBssAuthType)type;

	wlmgrDisassociate();
	waitIdle(120);

	bool started = false;
	for (int i = 0; i < 180 && !started; i++) {
		started = wfcBeginConnect(&s_target, &s_auth);
		if (!started) swiWaitForVBlank();
	}
	if (!started) return WC_FAIL;

	int lastSt = -1;
	for (int frames = 0; frames < 60 * 45; frames++) {
		swiWaitForVBlank();
		int st = Wifi_AssocStatus();
		if (st != lastSt) {
			if (st == ASSOCSTATUS_ASSOCIATED) refreshIp();
			if (progress) progress(st, st == ASSOCSTATUS_ASSOCIATED ? s_ipStr : NULL);
			lastSt = st;
		}
		if (st == ASSOCSTATUS_ASSOCIATED) return WC_OK;
		if (st == ASSOCSTATUS_DISCONNECTED) {
			waitIdle(60);
			return WC_FAIL;
		}
	}
	waitIdle(60);
	return WC_FAIL;
}

void wifiDisconnect(void) {
	wlmgrDisassociate();
	s_ipStr[0] = 0;
}

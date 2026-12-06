#include "common.h"
#include "wifi.h"
#include <dswifi9.h>
#include <wfc.h>
#include <netinet/in.h>

static WlanAuthData s_auth;
static WlanBssDesc s_target;
static char s_ipStr[20];

bool wifiInitRadio(void) {
	return Wifi_InitDefault(INIT_ONLY);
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

int wifiAutoConnectSlots(int timeoutFrames, int retries, void (*progress)(int slot, int status, const char* ip)) {
	wfcLoadFromNvram();
	unsigned nslots = wfcGetNumSlots();
	if (nslots == 0) {
		if (progress) progress(0, ASSOCSTATUS_DISCONNECTED, NULL);
		return 0;
	}

	for (int attempt = 0; attempt <= retries; attempt++) {
		Wifi_DisconnectAP();
		for (int i = 0; i < 10; i++) swiWaitForVBlank();

		wfcBeginAutoConnect();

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
			if (progress) progress((int)wfcGetActiveSlot() + 1, st, NULL);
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

	unsigned count = 0;
	WlanBssDesc* list = NULL;
	if (!wfcBeginScan(&filter)) return -1;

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

bool wifiConnectAP(WlanBssDesc* bss, int authType, const char* key, int keyLen,
	void (*progress)(int status, const char* ip)) {

	memcpy(&s_target, bss, sizeof(s_target));
	s_target.auth_type = (WlanBssAuthType)authType;
	memset(&s_auth, 0, sizeof(s_auth));

	if (authType != WlanBssAuthType_Open) {
		if (authType < WlanBssAuthType_WPA_PSK_TKIP) {
			if (keyLen > WLAN_WEP_128_LEN) keyLen = WLAN_WEP_128_LEN;
			memcpy(s_auth.wep_key, key, keyLen);
		} else {
			wfcDeriveWpaKey(&s_auth, s_target.ssid, s_target.ssid_len, key, keyLen);
		}
	}

	Wifi_DisconnectAP();
	for (int i = 0; i < 10; i++) swiWaitForVBlank();

	if (!wfcBeginConnect(&s_target, &s_auth)) return false;

	int lastSt = -1;
	for (int frames = 0; frames < 60 * 30; frames++) {
		swiWaitForVBlank();
		int st = Wifi_AssocStatus();
		if (st != lastSt) {
			if (st == ASSOCSTATUS_ASSOCIATED) refreshIp();
			if (progress) progress(st, st == ASSOCSTATUS_ASSOCIATED ? s_ipStr : NULL);
			lastSt = st;
		}
		if (st == ASSOCSTATUS_ASSOCIATED) return true;
		if (st == ASSOCSTATUS_DISCONNECTED) return false;
		if (progress) progress(st, NULL);
	}
	return false;
}

void wifiDisconnect(void) {
	Wifi_DisconnectAP();
	s_ipStr[0] = 0;
}

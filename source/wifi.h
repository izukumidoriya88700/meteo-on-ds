#ifndef WIFI_H
#define WIFI_H

#include "common.h"
#include <wfc.h>

typedef enum {
	WC_OK = 0,
	WC_BADKEY,
	WC_WPA_TWL,
	WC_FAIL,
} WifiConnResult;

bool wifiInitRadio(void);
bool wifiTwlMode(void);
// best auth type usable on this system for a network auth_mask
int wifiPickAuth(unsigned authMask);
// try saved WFC slots (1..6). progress(slot,status,ip) called on changes. 1=ok 0=fail
int wifiAutoConnectSlots(int timeoutFrames, int retries, void (*progress)(int slot, int status, const char* ip));
// returns number of APs, 0 if none, -1 on error
int wifiScan(WlanBssDesc* out, int max, int timeoutFrames);
// key: WPA passphrase or WEP key (hex 10/26/32 or ASCII 5/13/16). Returns WifiConnResult
int wifiConnectAP(WlanBssDesc* bss, int authType, const char* key,
	void (*progress)(int status, const char* ip));
void wifiDisconnect(void);
const char* wifiIpStr(void);
bool wifiIsConnected(void);

#endif

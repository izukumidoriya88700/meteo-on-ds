#ifndef WIFI_H
#define WIFI_H

#include "common.h"
#include <wfc.h>

bool wifiInitRadio(void);
// try saved WFC slots (1..6). progress(slot,status,ip) called every frame. 1=ok 0=fail
int wifiAutoConnectSlots(int timeoutFrames, int retries, void (*progress)(int slot, int status, const char* ip));
int wifiScan(WlanBssDesc* out, int max, int timeoutFrames);
bool wifiConnectAP(WlanBssDesc* bss, int authType, const char* key, int keyLen,
	void (*progress)(int status, const char* ip));
void wifiDisconnect(void);
const char* wifiIpStr(void);
bool wifiIsConnected(void);

#endif

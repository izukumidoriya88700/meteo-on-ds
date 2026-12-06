#ifndef WEATHER_H
#define WEATHER_H

#include "common.h"

int weatherFetch(const City* city, Weather* out, int* errStage);
int wmoToCond(int wmo);
int wttrToCond(int code);
int dayOfWeek(int y, int m, int d);

#endif

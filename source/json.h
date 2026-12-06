#ifndef JSON_H
#define JSON_H

#include <stdbool.h>

// find the value right after "key":
const char* jsonValue(const char* js, const char* key);
// array value: returns pointer to '[' of "key":[...
const char* jsonArray(const char* js, const char* key);
// pointer to the idx-th element inside array arr (elements separated at depth 0)
const char* jsonElem(const char* arr, int idx);
double jsonNumAt(const char* v);
void jsonStrAt(const char* v, char* out, int max);
double jsonNum(const char* js, const char* key);
void jsonStr(const char* js, const char* key, char* out, int max);
// string element idx of array key
bool jsonArrStr(const char* js, const char* key, int idx, char* out, int max);
double jsonArrNum(const char* js, const char* key, int idx);

#endif

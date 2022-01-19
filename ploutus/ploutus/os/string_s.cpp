#include "string_s.h"
#include <cstring>

char *(*strcpy_s)(char *, const char*) = &strcpy;

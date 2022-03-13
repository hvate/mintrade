#include "string_s.h"
#include <string.h>

char *(*strcpy_s)(char *, const char*) = &strcpy;

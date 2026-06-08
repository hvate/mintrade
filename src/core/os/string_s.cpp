#include <cstring>

char *(*strcpy_s)(char *, const char*) = &strcpy;

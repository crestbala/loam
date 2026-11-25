#include <string.h>

int hardened_copy(const char *s) {
    char buffer[16];
    strcpy(buffer, s);
    return (int)strlen(buffer);
}

#include <os/string.h>

__attribute__((optimize("O2")))
void memcpy(uint8_t *dest, const uint8_t *src, uint32_t len)
{
    if ((((uintptr_t)dest | (uintptr_t)src) & 7u) == 0) {
        uint64_t *d64 = (uint64_t *)dest;
        const uint64_t *s64 = (const uint64_t *)src;
        while (len >= 8) {
            *d64++ = *s64++;
            len -= 8;
        }
        dest = (uint8_t *)d64;
        src = (const uint8_t *)s64;
    }
    while (len--) {
        *dest++ = *src++;
    }
}

__attribute__((optimize("O2")))
void memset(void *dest, uint8_t val, uint32_t len)
{
    uint8_t *dst = (uint8_t *)dest;
    if ((((uintptr_t)dst) & 7u) == 0 && len >= 8) {
        uint64_t v64 = (uint64_t)val;
        v64 |= v64 << 8;
        v64 |= v64 << 16;
        v64 |= v64 << 32;
        uint64_t *d64 = (uint64_t *)dst;
        while (len >= 8) {
            *d64++ = v64;
            len -= 8;
        }
        dst = (uint8_t *)d64;
    }
    while (len--) {
        *dst++ = val;
    }
}

void bzero(void *dest, uint32_t len)
{
    memset(dest, 0, len);
}

int strlen(const char *src)
{
    int i = 0;
    while (src[i] != '\0') {
        i++;
    }
    return i;
}

int strcmp(const char *str1, const char *str2)
{
    while (*str1 && *str2) {
        if (*str1 != *str2) {
            return (*str1) - (*str2);
        }
        ++str1;
        ++str2;
    }
    return (*str1) - (*str2);
}

int strncmp(const char *str1, const char *str2, uint32_t n)
{
    for (uint32_t i = 0; i < n; ++i)
        if (str1[i] == '\0' || str1[i] != str2[i])
            return str1[i] - str2[i];
    return 0;
}

char *strcpy(char *dest, const char *src)
{
    char *tmp = dest;

    while (*src) {
        *dest++ = *src++;
    }

    *dest = '\0';

    return tmp;
}

char *strncpy(char *dest, const char *src, int n)
{
    char *tmp = dest;

    while (*src && n-- > 0) {
        *dest++ = *src++;
    }

    while (n-- > 0) {
        *dest++ = '\0';
    }

    return tmp;
}

char *strcat(char *dest, const char *src)
{
    char *tmp = dest;

    while (*dest != '\0') {
        dest++;
    }
    while (*src) {
        *dest++ = *src++;
    }

    *dest = '\0';

    return tmp;
}

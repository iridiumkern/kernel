#include <stddef.h>
#include <stdint.h>

void *memcpy(void *dest, const void *src, size_t n) {
	uint8_t *pdest = (uint8_t*)dest;
	const uint8_t *psrc = (const uint8_t*)src;

	for (size_t i = 0; i < n; i++) {
		pdest[i] = psrc[i];
	}

	return dest;
}

void *memset(void *s, int c, size_t n) {
	uint8_t *p = (uint8_t*)s;

	for (size_t i = 0; i < n; i++) {
		p[i] = (uint8_t)c;
	}

	return s;
}

void *memmove(void *dest, const void *src, size_t n) {
	uint8_t *pdest = (uint8_t*)dest;
	const uint8_t *psrc = (uint8_t*)src;

	if ((uintptr_t)src > (uintptr_t)dest) {
		for (size_t i = 0; i < n; i++) {
			pdest[i] = psrc[i];
		}
	} else if ((uintptr_t)src < (uintptr_t)dest) {
		for (size_t i = n; i > 0; i--) {
			pdest[i-1] = psrc[i-1];
		}
	}

	return dest;
}

int memcmp(const void *s1, const void *s2, size_t n) {
	const uint8_t *p1 = (uint8_t*)s1;
	const uint8_t *p2 = (uint8_t*)s2;

	for (size_t i = 0; i < n; i++) {
		if (p1[i] != p2[i]) {
			return p1[i] < p2[i] ? -1 : 1;
		}
	}

	return 0;
}

char *strcpy(char *dest, const char *src) {
	char *ret = dest;

	while ((*dest++ = *src++));

	return ret;
}

char *strcat(char *dest, const char *src) {
	char *ret = dest;

	while (*dest)
		dest++;

	while ((*dest++ = *src++));

	return ret;
}

size_t strlen(const char *str) {
	size_t len = 0;

	while (str[len] != '\0')
		len++;

	return len;
}

int strcmp(const char *s1, const char *s2) {
    while (*s1 && *s1 == *s2) {
        s1++;
        s2++;
    }
	
    return (unsigned char)*s1 - (unsigned char)*s2;
}

char *strstr(const char *haystack, const char *needle) {
    if (*needle == '\0') return (char *)haystack;
    for (; *haystack; haystack++) {
        const char *h = haystack, *n = needle;
        while (*h && *n && *h == *n) { h++; n++; }
        if (*n == '\0') return (char *)haystack;
    }
    return NULL;
}
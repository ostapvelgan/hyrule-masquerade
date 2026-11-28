#ifndef HM_MEMORY_H
#define HM_MEMORY_H
#include <stddef.h>
static inline void hm_zero(void *p, size_t n) {
    unsigned char *b = (unsigned char *)p;
    while (n--) *b++ = 0;
}
#endif

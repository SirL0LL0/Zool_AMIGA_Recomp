/* zool_cielo.h - see zool_cielo.c */
#ifndef ZOOL_CIELO_H
#define ZOOL_CIELO_H
#include <stdint.h>
extern int g_zool_cielo;                              /* the option: 24-bit sky */
void zool_cielo_avvia(void);
int zool_cielo_vicini(uint32_t a, uint32_t b);        /* two colours of one gradient */
uint32_t zool_cielo_fra(uint32_t a, uint32_t b, int t, int n);   /* a + (b - a) * t / n, ARGB */
#endif

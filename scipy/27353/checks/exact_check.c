#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef intptr_t npy_intp;
typedef uint64_t npy_uint64;
#include FN
static uint64_t st;
static uint64_t rnd(void) {
    st ^= st << 13;
    st ^= st >> 7;
    st ^= st << 17;
    return st * 0x2545F4914F6CDD1DULL;
}
static double U(void) { return (rnd() >> 11) * 0x1p-53; }
static double sg(double v) { return rnd() & 1 ? -v : v; }
static const double pool[] = {0.,       -0.,     0x1p-1074, -0x1p-1074, DBL_MAX,
                              -DBL_MAX, 1e308,   -1e308,    INFINITY,   -INFINITY,
                              NAN,      1.,      -1.,       281.,       1e40,
                              -1e40,    1e20,    -1e20,     0x1p53,     0x1p-53,
                              -0x1p-53, DBL_MIN, -DBL_MIN,  3.,         0.1};
enum { L = 700 };
int main(int c, char **v) {
    st = strtoull(v[1], 0, 10) * 0x9E3779B97F4A7C15ULL + 1;
    long R = atol(v[2]);
    static long big[13], over[13], kt[13], kb[13];
    static double x[2 * L], y[L], z[L], e[2 * L];
    long tot = 0, bad = 0, split = 0, blk = 0, wide = 0;
    for (long q = 0; q < R; q++) {
        int kind = rnd() % 13;
        int k = kind == 11  ? 1 + rnd() % 5
                : rnd() % 4 ? 1 + rnd() % 20
                            : 1 + rnd() % 300,
            n = 1 + rnd() % (rnd() % 3 ? 60 : 400), m = n + k - 1;
        int s = rnd() % 80, e0 = (int)(rnd() % 2040) - 1060, low = 1 + rnd() % 30;
        for (int i = 0; i < m; i++) {
            double a;
            switch (kind) {
            case 0:
                a = pool[rnd() % 25];
                break;
            case 1: {
                uint64_t u = rnd();
                memcpy(&a, &u, 8);
                break;
            }
            case 2:
                a = sg(ldexp(1 + U(), (int)(rnd() % (s + 1))));
                break;
            case 3:
                a = sg(
                    ldexp((double)(rnd() & ((1 << low) - 1)), (int)(rnd() % (s + 1))));
                break; /* few bits: many ties */
            case 4:
                a = sg(ldexp(1 + U(), e0 + (int)(rnd() % (s + 1))));
                break;
            case 5:
                a = U() + 1;
                if (rnd() % 50 == 0)
                    a = NAN;
                break;
            case 6:
                a = U() + 1;
                if (rnd() % 50 == 0)
                    a = sg(1e20);
                break;
            case 7:
                a = i & 1 ? -x[i - 1] * (rnd() % 4 ? 1 : 1 + 0x1p-52)
                          : sg(ldexp(1 + U(), (int)(rnd() % (s + 1))));
                break; /* cancellation */
            case 8:
                a = sg(ldexp(1., (int)(rnd() % 110)));
                break; /* powers of two */
            case 9:
                a = ldexp(1 + U(), 1015 + (int)(rnd() % 9)) * (rnd() & 1 ? 1 : -1);
                break;
            case 10:
                a = ldexp((double)(rnd() >> (12 + rnd() % 50)), -1074) *
                    (rnd() & 1 ? 1 : -1);
                break;
            case 11: {
                int t = 24 + (int)(low % 5);
                a = sg((2 - ldexp(1., -(int)(20 + rnd() % 33))) *
                       (rnd() & 1 ? 1 : ldexp(1., t)));
                break;
            } /* top of the range */
            default:
                a = (float)sg(exp(20 * (U() + U() - 1)));
            }
            x[i] = a;
        }
        int b = 0;
        for (npy_intp w = k - 1; w > 0; w >>= 1)
            ++b;
#ifndef SHORT
        if (k > 1) {
            if (_uniform_split(x, y, n, k, b))
                split++;
            else if (_uniform_blocks(x, y, e, n < k ? n : k, k))
                blk++;
            else {
                wide++;
            }
        }
#endif
        _uniform_line(x, y, e, n, k, b);
        _uniform_wide(x, z, n, k);
        for (int i = 0; i < n; i++) {
            tot++;
            kt[kind]++;
            if (!(y[i] == z[i] || (isnan(y[i]) && isnan(z[i])))) {
                kb[kind]++;
                if (!(fabs(y[i] - z[i]) <= 1e-12 * fabs(z[i]))) {
                    big[kind]++;
                    if (!isfinite(y[i]) || fabs(z[i]) > 1e306)
                        over[kind]++;
                }
                if (bad++ < 3)
                    printf("  WRONG kind %d size %d: %a exact %a\n", kind, k, y[i],
                           z[i]);
            }
        }
    }
    printf("outputs %ld wrong %ld | first group: split %ld blocks %ld exact %ld\n", tot,
           bad, split, blk, wide);
    for (int i = 0; i < 13; i++)
        printf("  kind %d: outputs %ld, last digits differ %ld, clearly wrong %ld (of "
               "these sum too large %ld)\n",
               i, kt[i], kb[i] - big[i], big[i], over[i]);
    return bad > 0;
}

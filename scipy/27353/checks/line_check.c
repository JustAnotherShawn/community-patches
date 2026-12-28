/* Only the new C functions, without SciPy. See replay.sh */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef ptrdiff_t npy_intp;
typedef int64_t npy_int64;
#include "functions.inc"
static int memory(void) {
    long k = 0, c = 0;
    for (npy_intp n = 0; n < 45; n++)
        for (npy_intp w = 1; w < 50; w++)
            for (int t = 0; t < 6; t++) {
                double *x = malloc((n + w - 1) * 8 + 1), *y = malloc(n * 8 + 1);
                for (int i = 0; i < n + w - 1; i++) {
                    x[i] = rand() % 7 + (t == 1 || t == 4 ? .25 : 0);
                    if (t >= 2 && rand() % 9 == 0)
                        x[i] = t == 2   ? NAN
                               : t == 3 ? -INFINITY
                               : t == 4 ? 1e300
                                        : 9e18;
                }
                if (n)
                    verify(x, y, n, w);
                for (int i = 0; i < n; i++, c++) {
                    double s = 0;
                    for (int j = 0; j < w; j++)
                        s += x[i + j];
                    double e = s / w;
                    if (!(e != e     ? y[i] != y[i]
                          : isinf(e) ? y[i] == e
                                     : fabs(y[i] - e) <= 1e-12 * fabs(e)))
                        k++;
                }
                free(x);
                free(y);
            }
    printf("memory and undefined-behaviour check done: %ld outputs, wrong %ld\n", c, k);
    return k != 0;
}
/* 128-bit check: sums of whole multiples of 2^-20 below 2^90 are exact in __int128 */
static unsigned long long st = 88172645463325252ULL;
static unsigned long long rn(void) {
    st ^= st << 13;
    st ^= st >> 7;
    st ^= st << 17;
    return st;
}
int main(void) {
    if (memory())
        return 1;
    long c = 0, bad = 0;
    double worst = 0;
    for (int q = 0; q < 60000; q++) {
        npy_intp n = 1 + rn() % 60, w = 1 + rn() % 30;
        double x[128], y[128];
        __int128 v[128];
        int k = rn() % 4;
        for (int i = 0; i < n + w - 1; i++) {
            int big = rn() % 12 == 0;
            long long m = (long long)(rn() % (1ULL << 40)) - (1LL << 39);
            int sh = big && k ? (k == 1 ? 45 : (int)(rn() % 47)) : 0;
            v[i] = (__int128)m * ((__int128)1 << sh);
            if (k == 3)
                v[i] = (v[i] / 1048576) * 1048576;
            x[i] = ldexp((double)m, sh - 20);
            if (k == 3)
                x[i] = (double)(v[i] / 1048576);
        }

        verify(x, y, n, w);
        for (int i = 0; i < n; i++, c++) {
            __int128 s = 0, a;
            for (int j = 0; j < w; j++)
                s += v[i + j];
            a = s < 0 ? -s : s;
            double e = (double)s;
            e = ldexp(e, -20) / w;
            if (memcmp(&e, &y[i], 8) && !(e == 0 && y[i] == 0)) {
                bad++;
                double r = fabs(y[i] - e) / fabs(e);
                if (!(r <= worst))
                    worst = r;
            }
            (void)a;
        }
    }
    printf("%ld outputs, different from the exactly rounded sum divided by the size: "
           "%ld (worst "
           "%.1e)\n",
           c, bad, worst);
    return bad != 0;
}

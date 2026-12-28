#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef intptr_t npy_intp;
typedef uint64_t npy_uint64;
#pragma STDC FENV_ACCESS ON
#include FN
int main(void) {
    volatile double values[] = {INFINITY, -INFINITY, NAN};
    int failed = 0;
    for (int j = 0; j < 3; ++j) {
        double x[] = {1., 2., values[j], 5., 6., 7., 8.};
        double y[5], err[6];
        feclearexcept(FE_ALL_EXCEPT);
        _uniform_line(x, y, err, 5, 3, 2);
        int invalid = fetestexcept(FE_INVALID);
        int ok = y[3] == 6 && y[4] == 7;
        for (int i = 0; i < 3; ++i)
            ok &= isnan(x[2]) ? isnan(y[i]) : y[i] == x[2];
        printf("sample=%g correct=%d invalid=%d\n", x[2], ok, !!invalid);
        failed |= !ok || invalid;
    }
    return failed != 0;
}

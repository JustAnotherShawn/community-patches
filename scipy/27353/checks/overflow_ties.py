"""Subnormal perturbations of halfway cases where the sum overflows."""

import math
from fractions import Fraction

from numpy.testing import assert_array_equal
from scipy.ndimage import uniform_filter1d

a = 2.0**1023
u = math.ulp(a)
tiny = math.ulp(0.0)
total = 0
for sign in (-1, 1):
    for n in (2, 6):
        for tail in (-tiny, 0.0, tiny):
            w = [sign * v for v in (1.5 * a, 1.5 * a, a + n * u, tail)]
            expected = float(sum(map(Fraction, w)) / 4)
            y = uniform_filter1d([*w, 0.0, *w], 4, origin=-2)
            assert_array_equal(y[[0, 5]], [expected, expected])
            total += 2
print(f"Overflow tie outputs checked {total}")

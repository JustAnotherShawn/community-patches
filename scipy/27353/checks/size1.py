import numpy as np
import scipy.ndimage as nd
from scipy.ndimage import uniform_filter1d as u

n = nd.__file__.split("/")[-4]
mx = np.finfo(float).max
print("==", n)
for name, x in [
    ("A large, opposite signs", [1.7e308, -1.7e308, 1.6e308, 1.5e308]),
    (
        "B 2**27-1 after a small one",
        [-(2 - 2**-26), 2.0**27 - 1, -(2 - 2**-26), 2.0**27 - 1],
    ),
    ("C same, times 1", [-1.9999999, 134217727.0, 1.5, 1.25]),
]:
    x = np.array(x)
    y = u(x, 1)
    print(" ", name, "OK" if (x == y).all() else "WRONG", x.tolist(), "->", y.tolist())
# targeted: top of the allowed range, sizes 1 to 4, against exact sums
from fractions import Fraction as F

r = np.random.default_rng(5)
for k in (1, 2, 3, 4, 5, 8, 9):
    bad = tot = 0
    ex = None
    b = (k - 1).bit_length()
    for q in range(1500):
        s = 26 - b - int(r.integers(0, 2))
        m = 30
        hi = r.choice([-1.0, 1.0], m) * (2.0 - np.ldexp(1.0, -r.integers(20, 53, m)))
        x = np.ldexp(hi, np.where(r.random(m) < 0.5, s, 0))
        if q % 3 == 0:
            x = np.ldexp(x, 1023 - b - s)
        y = u(x, k, origin=-(k // 2), mode="constant")[: m - k + 1]
        for j in range(m - k + 1):
            w = float(sum(F(v) for v in x[j : j + k].tolist())) / k
            tot += 1
            if y[j] != w:
                bad += 1
                ex = ex or (x[j : j + k].tolist(), float(y[j]), w)
    print(f"  size {k}: wrong {bad} of {tot}", ex or "")

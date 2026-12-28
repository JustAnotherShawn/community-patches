import math
import resource
import threading
import warnings

import numpy as np
import scipy.ndimage as nd

n = nd.__file__.split("/")[-4]
u = nd.uniform_filter1d
P = []


def t(name, ok):
    P.append((name, bool(ok)))


r = np.random.default_rng(0)
for s in [(0,), (0, 5), (5, 0)]:
    for k in (1, 3, 9):
        t(f"empty {s} size {k}", u(np.zeros(s), k).shape == s)
t("0-d array", nd.uniform_filter(np.array(3.0), 1) == 3.0)
x = r.random(1000)
for k in (999, 1000, 1001, 2500):
    y = u(x, k, mode="wrap")
    p = np.pad(x, (k // 2, k - k // 2 - 1), mode="wrap")
    t(
        f"filter longer than line {k}",
        all(y[i] == math.fsum(p[i : i + k]) / k for i in range(0, 1000, 37)),
    )
w = np.ldexp(r.random(1000), r.integers(0, 90, 1000))
for k in (999, 1000, 1001, 2500):
    y = u(w, k, mode="wrap")
    p = np.pad(w, (k // 2, k - k // 2 - 1), mode="wrap")
    t(
        f"same, wide range {k}",
        all(y[i] == math.fsum(p[i : i + k]) / k for i in range(0, 1000, 37)),
    )
a = np.ldexp(r.random((64, 64)), r.integers(0, 90, (64, 64)))
b = a.copy()
e = u(a, 5, axis=0)
u(b, 5, axis=0, output=b)
t("in place", np.array_equal(b, e))
z = a + 1j * a[::-1]
t("complex", np.array_equal(u(z, 5), u(z.real, 5) + 1j * u(z.imag, 5)))
t(
    "flat line stays flat",
    all(
        np.ptp(u(np.full(300, v), k)) == 0
        for v in (0.1, 1 / 3, 1e-310, 1e300)
        for k in range(1, 40)
    ),
)
t(
    "mirror image gives mirror result",
    all(
        np.array_equal(u(q, k)[::-1], u(q[::-1], k))
        for q in (x, w)
        for k in (3, 5, 15, 51)
    ),
)
t(
    "negated input",
    all(np.array_equal(u(-q, k), -u(q, k)) for q in (x, w) for k in (2, 3, 15)),
)
t(
    "scaled by 2**k",
    all(
        np.array_equal(u(q * 2.0**-300, k), u(q, k) * 2.0**-300)
        for q in (x, w)
        for k in (2, 3, 15)
    ),
)
t(
    "same as each line alone",
    np.array_equal(u(a, 7, axis=0), np.stack([u(c, 7) for c in a.T], 1)),
)
c = np.asfortranarray(a)
t("Fortran order", np.array_equal(u(c, 7, axis=1), u(a, 7, axis=1)))
ro = a.copy()
ro.flags.writeable = False
t("read-only input", np.array_equal(u(ro, 7), u(a, 7)))
big = np.ldexp(r.random((600, 3000)), r.integers(0, 90, (600, 3000)))
ref = u(big, 31)
res = [None] * 8


def f(i):
    res[i] = np.array_equal(u(big, 31), ref)


T = [threading.Thread(target=f, args=(i,)) for i in range(8)]
[q.start() for q in T]
[q.join() for q in T]
t("8 threads at once", all(res))
with warnings.catch_warnings():
    warnings.simplefilter("error")
    with np.errstate(all="raise"):
        u(np.array([1e308, 1e308, np.nan, np.inf, -np.inf, 1]), 3)
        t("no warnings", True)
u(big, 31)
m0 = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
for _ in range(400):
    u(big[:20], 31)
    u(w, 900)
t("no memory growth", resource.getrusage(resource.RUSAGE_SELF).ru_maxrss - m0 < 4e6)
for bad, ex in ((0, RuntimeError), (-1, RuntimeError)):
    try:
        u(x, bad)
        t(f"size {bad} refused", False)
    except ex:
        t(f"size {bad} refused", True)
print(
    n,
    "passed",
    sum(o for _, o in P),
    "of",
    len(P),
    "| failed:",
    [q for q, o in P if not o],
)

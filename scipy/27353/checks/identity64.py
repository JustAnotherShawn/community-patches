"""Check width-one identity across NumPy typedefs, byte orders and views."""

from itertools import product

import numpy as np
from numpy.testing import assert_array_equal
from scipy.ndimage import uniform_filter, uniform_filter1d

rng = np.random.default_rng(28122026)
total = 0
for types in ((np.int64, np.longlong), (np.uint64, np.ulonglong)):
    dtypes = [np.dtype(t).newbyteorder(order) for t, order in product(types, "<>")]
    for src in dtypes:
        a = np.frombuffer(rng.bytes(64 * 257 * 8), dtype=src).reshape(64, 257)
        for axis, mode in product(
            (0, 1), ("constant", "nearest", "reflect", "mirror", "wrap")
        ):
            x = a[::-1, ::-2]
            default = uniform_filter1d(x, 1, axis=axis, mode=mode)
            assert_array_equal(default, x)
            assert_array_equal(default, uniform_filter(x, 1, mode=mode))
            total += x.size
            for dst in dtypes:
                out = np.empty_like(a, dtype=dst)[:, ::2]
                uniform_filter1d(x, 1, axis=axis, mode=mode, output=out)
                assert_array_equal(out, x)
                total += x.size
            b = a.copy()
            uniform_filter1d(b[:, 1:], 1, axis=axis, mode=mode, output=b[:, :-1])
            assert_array_equal(b[:, :-1], a[:, 1:])
            total += b[:, :-1].size
print(f"Width-one integer outputs checked {total}")

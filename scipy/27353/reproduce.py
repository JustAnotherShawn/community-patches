"""Run without a source checkout to see what an installed SciPy returns."""

import numpy as np
import scipy
from scipy.ndimage import uniform_filter1d

print("SciPy", scipy.__version__, "NumPy", np.__version__)
a = [1e20, 280.0, 281.0, 282.0, 283.0, 284.0]
print("After 1e20 leaves (expected 281):", uniform_filter1d(a, 3)[2])
w = [1e40, 1e20, 281.0, -1e20, -1e40]
out = uniform_filter1d([*w, 0.0, *w], 5, origin=-2)
print("Identical windows (expected 56.2 twice):", out[[0, 6]].tolist())
for kind in (np.int64, np.uint64, np.longlong, np.ulonglong):
    values = np.array([2**53 + 1], dtype=kind)
    result = uniform_filter1d(values, 1)
    print(kind.__name__, "width one:", values.item(), "->", result.item())

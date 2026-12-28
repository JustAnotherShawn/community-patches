import math

import numpy as np
import pytest
from numpy.testing import assert_allclose, assert_array_equal
from scipy import ndimage


@pytest.mark.parametrize("size, origin", [(2, -1), (3, 0), (4, 1), (11, 2)])
@pytest.mark.parametrize(
    "values",
    [
        [1e20, 280.0, 281.0, 282.0, 283.0, 284.0],
        [1e40, 1e20, 280.0, 281.0, 282.0, 283.0, 284.0],
        [1e15, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6],
        [1e20, 280.0, 281.0, 282.0, 283.0, 284.0, np.nan, 285.0, 286.0, 287.0, 288.0],
        [280.0, 281.0, 282.0, 283.0, np.nan, 284.0, 285.0, 286.0],
        [280.0, np.inf, 281.0, 282.0, 283.0, 284.0, 285.0],
    ],
)
def test_uniform_filter1d_uses_only_its_window(values, size, origin):
    # gh-27353, gh-7818: a large value, an infinity or a nan must not affect
    # the outputs whose windows do not contain it.
    x = np.asarray(values)
    left = size // 2 + origin
    padded = np.pad(x, (left, size - 1 - left), mode="symmetric")
    windows = np.lib.stride_tricks.sliding_window_view(padded, size)
    expected = windows.sum(axis=-1) / size
    out = ndimage.uniform_filter1d(x, size, origin=origin)
    assert_allclose(out, expected, rtol=1e-14, atol=0)


def test_uniform_filter_uses_only_its_window():
    # gh-27353, the example with two dimensions
    x = np.full((4, 6), 280.0)
    x[1, 0] = 1e20
    assert_array_equal(ndimage.uniform_filter(x, 3)[:, 2:], 280.0)


def test_uniform_filter1d_rounding():
    # equal windows give equal results
    for size in range(1, 12):
        out = ndimage.uniform_filter1d(np.full(50, 0.1), size)
        assert_array_equal(out, out[0])
    # large values that cancel inside a window
    out = ndimage.uniform_filter1d(np.array([1e40, 283.0, 1e20, 281.0, -1e20]), 3)
    assert_allclose(out[3], 281 / 3, rtol=1e-15)
    # whole numbers whose sum is above 2**53
    out = ndimage.uniform_filter1d(np.array([2.0**53, 1.0, 1.0, 0.0]), 3)
    assert out[1] == (2**53 + 2) / 3


@pytest.mark.parametrize(
    "values, expected",
    [
        ([1e40, 1e20, 281.0, -1e20, -1e40], 281 / 5),
        ([1e308, 1e308, -1e308], 1e308 / 3),
        ([1e308, 1e308, -np.inf], -np.inf),
        ([np.finfo(float).max] * 5, np.finfo(float).max),
        ([np.inf, -np.inf, 1.0], np.nan),
        ([1e300, 1e-300, -1e300], 1e-300 / 3),
    ],
)
def test_uniform_filter1d_repeated_window(values, expected):
    # Changing the alignment must not change the mean of the same window.
    n = len(values)
    x = np.array([*values, 0.0, *values])
    out = ndimage.uniform_filter1d(x, n, origin=-(n // 2))
    assert_array_equal(out[[0, n + 1]], [expected, expected])


@pytest.mark.parametrize("size", [3, 16, 65, 129])
def test_uniform_filter1d_mixed_ranges(size):
    # An extreme value anywhere else on the line cannot affect a flat region.
    x = np.full(521, 0.1)
    x[[0, 64, 493, 520]] = [np.nan, 1e300, -1e300, np.inf]
    out = ndimage.uniform_filter1d(x, size, origin=-(size // 2))
    expected = (size * 0.1) / size
    assert_array_equal(out[65 : 494 - size], expected)


@pytest.mark.parametrize("cval", [0.5, 1e20, np.inf])
def test_uniform_filter1d_integer_padding(cval):
    # A whole-number input does not imply that the padded line is integral.
    a = np.array([4, 6, 8, 10], dtype=np.int16)
    out = ndimage.uniform_filter1d(a, 3, mode="constant", cval=cval, output=np.float64)
    assert_array_equal(out, [(10 + cval) / 3, 6.0, 8.0, (18 + cval) / 3])


def test_uniform_filter1d_carry_and_borrow():
    # The tiny value must survive a carry across the entire exponent range.
    tiny = np.finfo(float).smallest_subnormal
    big = np.finfo(float).max
    x = np.array([big, 3 * tiny, -big, big, -3 * tiny, -big])
    out = ndimage.uniform_filter1d(x, 3)
    assert_array_equal(out[1:5], [tiny, tiny, -tiny, -tiny])


@pytest.mark.parametrize(
    "values",
    [
        [1.7e308, -1.7e308, 1.6e308],
        [-(2.0 - 2.0**-26), 2.0**27 - 1, 1.5],
    ],
)
def test_uniform_filter1d_size_one(values):
    # The mean of one sample is the sample.
    out = ndimage.uniform_filter1d(np.array(values), 1)
    assert_array_equal(out, values)


@pytest.mark.parametrize("size", [2, 3, 5, 16, 65])
@pytest.mark.parametrize("bits", [2, 8, 53])
def test_uniform_filter1d_wide_range(size, bits):
    # With few bits, many sums are halfway between two doubles.
    rng = np.random.default_rng(27353)
    x = rng.integers(-(2**bits), 2**bits, 2000).astype(float)
    x = np.ldexp(x, rng.integers(0, 80, 2000))
    out = ndimage.uniform_filter1d(x, size, origin=-(size // 2))
    n = len(x) - size + 1
    expected = [math.fsum(x[i : i + size]) / size for i in range(n)]
    assert_array_equal(out[:n], expected)


@pytest.mark.parametrize(
    "values, size",
    [
        # The large parts of the last two need 54 bits.
        ([-(2 - 2.0**-42), -(2**27 - 2.0**-22), -(2 - 2.0**-47), 2**27 - 2.0**-22], 2),
        # The last three are just above halfway between two doubles.
        ([-1.0, 2.0, 2.0**55, 2.0**108], 3),
        # Only the first windows overflow.
        ([1.7e308, 1.7e308, 1.7e308, 1e305, 1e305, 1e305], 3),
    ],
)
def test_uniform_filter1d_last_window(values, size):
    out = ndimage.uniform_filter1d(np.array(values), size, origin=-(size // 2))
    assert out[len(values) - size] == math.fsum(values[-size:]) / size


@pytest.mark.parametrize("dtype", [np.int64, np.uint64])
def test_uniform_filter1d_large_integers(dtype):
    x = np.array([2**60, 1, 2, 3, 4], dtype=dtype)
    out = ndimage.uniform_filter1d(x, 3, output=np.float64)
    assert_array_equal(out[2:], [2, 3, 11 / 3])


@pytest.mark.parametrize(
    "dtype", [np.int64, np.uint64, ">i8", ">u8", np.longlong, np.ulonglong]
)
def test_uniform_filter1d_size_one_integers(dtype):
    # A double line buffer would drop the low bits even without any summation.
    limit = np.iinfo(dtype)
    a = np.array([2**53 + 1, 2**60 + 27, limit.max, limit.min + 1], dtype=dtype)
    expected = a[::-1].copy()
    out = np.empty_like(a)
    ndimage.uniform_filter1d(a[::-1], 1, output=out)
    assert_array_equal(out, expected)
    # The default output can have another type number, such as long.
    assert_array_equal(ndimage.uniform_filter1d(a[::-1], 1), expected)
    ndimage.uniform_filter1d(a, 1, output=a)
    assert_array_equal(a, expected[::-1])

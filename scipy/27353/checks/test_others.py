import numpy as np
import pytest
from numpy.testing import assert_allclose, assert_array_equal
from scipy import ndimage


@pytest.mark.parametrize(
    "values, first",
    [
        ([1e20, 280.0, 281.0, 282.0, 283.0, 284.0], 2),
        ([1e40, 1e20, 280.0, 280.0, 280.0, 280.0], 3),
    ],
)
def test_uniform_filter1d_large_value_leaves(values, first):
    # gh-27353: data outside the window must not affect its sum.
    x = np.asarray(values)
    out = ndimage.uniform_filter1d(x, 3)
    expected = np.pad(x, 1, mode="symmetric")
    expected = np.lib.stride_tricks.sliding_window_view(expected, 3).mean(axis=-1)
    assert_allclose(out[first:], expected[first:], rtol=1e-14, atol=0)


@pytest.mark.parametrize("width, origin", [(2, -1), (4, 1), (5, 0), (11, 2)])
def test_uniform_filter1d_partial_block(width, origin):
    # Include an even width, a partial last block and a width > len(x).
    x = np.array([1.0, 4.0, 2.0, 6.0, 3.0, 9.0, 5.0])
    left = width // 2 + origin
    padded = np.pad(x, (left, width - 1 - left), mode="symmetric")
    expected = np.lib.stride_tricks.sliding_window_view(padded, width).mean(axis=-1)
    ndimage.uniform_filter1d(x, width, origin=origin, output=x)
    assert_allclose(x, expected, rtol=1e-14, atol=0)


def test_uniform_filter_large_value_leaves():
    x = np.full((4, 6), 280.0)
    x[1, 0] = 1e20
    assert_array_equal(ndimage.uniform_filter(x, 3)[:, 2:], 280.0)


def test_gh_27353():
    # Small values must not be lost after a large value leaves the
    # uniform_filter1d window.
    x = np.array([1e20, 280, 281, 282, 283, 284])
    expected = ndimage.correlate1d(x, np.ones(3) / 3)
    assert_allclose(ndimage.uniform_filter1d(x, size=3), expected, rtol=1e-12)
    assert_allclose(
        ndimage.uniform_filter1d(x, size=3)[2:], [281, 282, 283, 851 / 3], rtol=1e-12
    )

    img = np.full((4, 6), 280.0)
    img[1, 0] = 1e20
    result = ndimage.uniform_filter(img, size=3)
    assert_allclose(result[:, 2:], np.full((4, 4), 280.0), rtol=1e-12)

    # Infinite values in the window still give an infinite result.
    y = np.array([1, np.inf, 2, 3, 4, 5])
    assert_array_equal(ndimage.uniform_filter1d(y, size=3)[:3], np.inf)

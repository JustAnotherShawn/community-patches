#!/bin/bash
# Build the ndimage C extension using a SciPy checkout and installed wheel.
# All generated files go under a new, user-named directory.
set -euo pipefail
R=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$1" && pwd)
test ! -e "$2" || { echo "Use a new destination directory." >&2; exit 1; }
mkdir -p "$2"
export D=$(cd "$2" && pwd)
export PYTHONDONTWRITEBYTECODE=1 HYPOTHESIS_STORAGE_DIRECTORY="$D/.hypothesis"
p=$("${PYTHON:-python3}" -c 'import sys;print(sys.executable)')
cc=${CC:-cc}
base=2abb38d46c506749707cc1f00302f8106f9c3eb9
sp=$("$p" -c 'import scipy,os; print(os.path.dirname(scipy.__file__))')
np=$("$p" -c 'import numpy;print(numpy.get_include())')
py=$("$p" -c 'import sysconfig;print(sysconfig.get_path("include"))')
suffix=$("$p" -c 'import sysconfig;print(sysconfig.get_config_var("EXT_SUFFIX"))')
link=(-shared)
if [ "$(uname)" = Darwin ]; then link=(-bundle -undefined dynamic_lookup); fi
mkdir "$D/gen" "$D/base" "$D/v"
printf '#pragma once\n#define HAVE__THREAD_LOCAL\n#define SCIPY_TLS _Thread_local\n' > "$D/gen/scipy_config.h"
git -C "$repo" archive "$base" scipy/ndimage scipy/_lib scipy/_build_utils | tar -xf - -C "$D/base"
cd "$D"
export GIT_CEILING_DIRECTORIES="$D"
mkdir -p stack
cp -R "$D/base/scipy" stack/
for part in "$R"/series/*.patch; do
  (cd stack; git apply --whitespace=error "$part")
done
for tag in main final; do
  v="$D/v/$tag"
  mkdir -p "$v/o"
  cp -R "$D/base/scipy" "$v/"
  if [ "$tag" = final ]; then
    (cd "$v"; git apply --whitespace=error "$R/scipy-27353.patch")
    grep -q PyArray_EquivTypenums "$v/scipy/ndimage/src/ni_filters.c"
    diff -qr "$D/stack/scipy" "$v/scipy"
    echo "Both patch routes agree."
  fi
  mv "$v/scipy" "$v/sources"
  cp -R "$sp" "$v/scipy"
  cp "$v/sources/ndimage/"*.py "$v/scipy/ndimage/"
  cp -R "$v/sources/ndimage/tests/." "$v/scipy/ndimage/tests/"
  for f in nd_image ni_filters ni_fourier ni_interpolation ni_measure ni_morphology ni_splines ni_support; do
    "$cc" -O2 -DNDEBUG -fPIC -std=c17 -Wall -Wextra -Wno-unused-parameter \
      -Wno-missing-field-initializers -I"$np" -I"$py" -I"$v/sources/_build_utils/src" \
      -I"$v/sources/_lib/src" -I"$v/sources/_lib" -I"$D/gen" \
      -c "$v/sources/ndimage/src/$f.c" -o "$v/o/$f.o" 2> "$v/o/$f.log" || { cat "$v/o/$f.log"; exit 1; }
  done
  test "$(ls "$v/o/"*.o | wc -l)" -eq 8
  "$cc" "${link[@]}" "$v"/o/*.o -lm -o "$v/scipy/ndimage/_nd_image$suffix"
  PYTHONPATH="$v" "$p" -c 'import os,pathlib,scipy.ndimage._nd_image as m; assert pathlib.Path(m.__file__).is_relative_to(os.environ["PYTHONPATH"])'
done
for tag in main final; do
  echo "Short reproducer on $tag"
  PYTHONPATH="$D/v/$tag" "$p" "$R/reproduce.py"
done
export PYTHONPATH="$D/v/final"
"$p" -m pytest -q -p no:cacheprovider --import-mode=importlib "$PYTHONPATH/scipy/ndimage/tests" >suite.log || { tail -35 suite.log; exit 1; }
tail -1 suite.log
"$p" -m pytest -q -p no:cacheprovider "$R/checks/test_candidate.py" "$R/checks/test_others.py"
"$p" -W ignore "$R/checks/exact.py"
"$p" "$R/checks/extended.py"
"$p" -W ignore "$R/checks/api.py" 27353 3000 |tee api.log
grep -q 'wrong 0$' api.log
"$p" -W ignore "$R/checks/ints.py" "$D" 7818 2000 |tee ints.log
grep -q 'different bit 0$' ints.log
{
  echo '#include <float.h>'
  echo 'typedef uint64_t npy_uint64;'
  awk '/^\/\* Split a binary64/{f=1} f && /^int$/{exit} f' "$D/v/final/sources/ndimage/src/ni_filters.c"
  echo 'static void verify(const double *x, double *y, npy_intp n, npy_intp w) { int b=0; for (npy_intp t=w-1; t>0; t>>=1) ++b; double errors[2*128]; if(w>128) abort(); _uniform_line(x,y,errors,n,w,b); }'
} >functions.inc
for opts in "-O0" "-O2" "-O3" "-O1 -fsanitize=address,undefined -fno-sanitize-recover=all"; do
 echo "== $opts"
 "$cc" -I. -std=c17 $opts "$R/checks/line_check.c" -o c-check -lm
 ./c-check
done

"$p" -W ignore "$R/checks/strict.py" 2812 7000 | tee strict.log
grep -q 'wrong 0, last digit differs 0' strict.log
"$p" -W ignore "$R/checks/size1.py" | tee identity.log
grep -q 'size 1: wrong 0 of 45000' identity.log
if grep -Eq 'WRONG|wrong [1-9]' identity.log; then exit 1; fi
"$p" -W ignore "$R/checks/unusual_uses.py" | tee unusual.log
grep -q 'passed 32 of 32' unusual.log
awk '/^\/\* Split a binary64/{f=1} f && /^int$/{exit} f' "$D/v/final/sources/ndimage/src/ni_filters.c" > numerics.inc
for t in nonfinite exact_check; do
  "$cc" -O2 -std=c17 -I. -DFN='"numerics.inc"' "$R/checks/$t.c" -o "$t" -lm
  "./$t" 281227 300000
done

"$p" "$R/checks/identity64.py"
"$p" "$R/checks/overflow_ties.py"
"$p" -W ignore "$R/checks/bigint.py" 2735303 24000

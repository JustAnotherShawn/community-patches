# Swap the box and capsule

[clime-alertviz's #2308](https://github.com/jrouwe/JoltPhysics/pull/2308) tackles the [sphere contact in #2307](https://github.com/jrouwe/JoltPhysics/issues/2307). We found a separate regression in the proposed change. With the same two shapes and transforms, the box-first call reports about 1.5 m of overlap. The capsule-first call misses entirely.

## One test, no engine changes

[Download the test patch](capsule-test-only.patch). This is our own reduced pose. The test calls `CollisionDispatch::sCollideShapeVsShape` twice, reversing only the arguments.

From a clean checkout of the reviewed [PR tip](https://github.com/jrouwe/JoltPhysics/commit/9e9d8346bdb17c0fa52e566a1b3e6db1e34258f9), use a configured Release build with UnitTests enabled. Set HISTORY to the directory containing this file, BUILD to the build directory, and UNIT to the unit test executable. The macOS path is usually `$BUILD/UnitTests.app/Contents/MacOS/UnitTests`.

```bash
git apply --check "$HISTORY/capsule-test-only.patch"
git apply "$HISTORY/capsule-test-only.patch"
cmake --build "$BUILD" --target UnitTests
"$UNIT" --no-colors --success --test-case=TestCapsuleAlongBoxEdge
```

The expected failure is the **second** `HadHit()` check. Repeat on the parent with its own checkout and build. The repair already includes the test, so run only the final command there.

| Revision tested | Box first | Capsule first | Test output |
| --- | --- | --- | --- |
| [Parent db80c26](https://github.com/jrouwe/JoltPhysics/commit/db80c26d7d063594d6e6151f452a262afa468c58) | Hit | Hit | [4/4](evidence/capsule-base.txt) |
| [Code change 7c7e3af](https://github.com/jrouwe/JoltPhysics/commit/7c7e3af2d3943f899d02a2d9dfcde7c72894a7ce) | Hit | Miss | [2/3](evidence/capsule-code.txt) |
| [Hash update 9e9d834](https://github.com/jrouwe/JoltPhysics/commit/9e9d8346bdb17c0fa52e566a1b3e6db1e34258f9) | Hit | Miss | [2/3](evidence/capsule-proposal.txt) |
| Repair on [stock bd5911a](https://github.com/jrouwe/JoltPhysics/commit/bd5911a095b58335f9774da7184e71af47b2545d) including the proposal | Hit | Hit | [4/4](evidence/capsule-repaired.txt) |

The test checks depth only after a hit. The code change is the first failing commit on this branch. Its immediate successor changes only the determinism reference hashes. These results apply to the listed revisions.

## Why both orders must hit

The box spans X from -0.25 to 0.25 and starts at Z = FLT_EPSILON. A quarter turn about Z puts the capsule axis along X. Its midpoint is inside the box's X/Y footprint. The ball of radius 1.5 m at that midpoint alone needs 1.5 - FLT_EPSILON metres of separation. Moving the whole capsule that far along negative Z clears the box. The test allows 0.001 m of error.

In an [earlier instrumented run](evidence/earlier-proposal.trace) of the proposal on a separate baseline, EPA traversed a zero-area neighbour. Expansion stopped after a replacement face faced the origin. The selected face had squared distance about 6.85e-15, and the overlap query returned false. The direct PR comparisons above isolate the revision independently of that diagnostic run.

## Two older misses

[Full revisions](evidence/revisions.tsv) and [measurements](evidence/measurements.tsv) distinguish the capsule change from two default casts that already miss on **v5.3.0**, our earliest sample. Both also miss before and after [#2080](https://github.com/jrouwe/JoltPhysics/pull/2080), on v5.7.0 and on the stock pin. We have no earlier passing revision for either cast.

- **Box moving diagonally down.** The bottom starts 0.5 m above the floor and descends 2 m. Expect fraction 0.25. With back faces allowed, stock reports 0.249994636 but the axis dot motion is negative. Default filtering discards it. The repair gives the same fraction and a positive dot close to 2 / sqrt(5).
- **Sphere on a triangle.** The sphere starts tangent over the interior and moves down. Expect fraction zero. The plane gap is zero, but the closest-point calculation exceeds the squared radius by one float step (2^-30 square metres). Both stock settings miss. The repair accepts the initial contact.

To compare the three queries without applying a test patch, [probe.cpp](probe.cpp) links to each build's own library. On Apple Silicon, configure trusted local CMake/Ninja Release builds with UnitTests enabled and `CMAKE_EXPORT_COMPILE_COMMANDS=ON`. Build the Jolt library first. The helper reads compiler options from each build and prints a TSV with its directory name in the first column.

```bash
python3.12 -B "$HISTORY/probe.py" "$BASE_BUILD" "$PR_BUILD" "$REPAIRED_BUILD"
```

The recorded runs used Apple Clang 21 and single precision. The saved TSV substitutes revision IDs for local build names. The final row uses the query repairs through the lens contact change with optional rays enabled. Columns ending in `_t` report cast fractions, `_dot` compares the normalized axis and motion, and `both` enables back faces. The final two columns give overlap depths in metres.

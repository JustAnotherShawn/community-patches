# Which object wins the cast?

A box starts inside two objects. We ask for the deepest point and send the hits to the same closest-hit collector in both orders. All these hits occur at fraction zero. A correct direction can still come with the wrong pair of contact points. Their separation changes which object wins.

| Fixture | Geometric expectation | Stock | With repairs |
| --- | --- | --- | --- |
| [Prism and floor](winner.cpp) | Floor, about 20 µm deep against 0.906 µm at the rim | [Prism twice](results/stock-winner.txt) | [Floor twice](results/combined-winner.txt) |
| [Two thin lenses and a floor](lens-winner.cpp) | Floor in 10 queries, lens overlap at most 0.443 µm | [8 wrong winners](results/stock-lens-winner.txt) | [0 wrong](results/combined-lens-winner.txt) |
| [Asymmetric ridge and floor](ranking.cpp) | Ridge, 0.746 µm deep against 0.499 µm | [Floor twice](results/stock-ranking.txt) | [Ridge twice](results/combined-ranking.txt) |

The [prism history](prism-history.txt) shows the same wrong target on the parent of [#2080](https://github.com/jrouwe/JoltPhysics/pull/2080), well before [#2308](https://github.com/jrouwe/JoltPhysics/pull/2308). In v5.3.0 the floor won because the prism alone was missed. These samples do not establish the first bad commit.

In the lens case, stock reports 63.716 µm when the geometric upper bound is 0.442186 µm. The repair returns 0.442145 µm. For the ridge the reference checks 1,281 projection axes. Stock already gets the isolated ridge depth close, but its isolated floor result is far too deep. Modes 0 and 1 test each object alone. Modes 2 and 3 change only the order. The collector is unchanged.

## Checking location as well as direction

- [27,360 finite edge crossings](results/caps.tsv) cover 18 prism sizes. Test the original rim segments because reducing a wide face for clipping can replace several edges with a chord. The [probe](cap.cpp) compares the contact with an independently constructed intersection. No approach misses, departure hits or point or depth differences over 5 µm occurred.
- [10,800 ridge crossings](results/ridges.tsv) vary angle, position, size and overlap. The [probe](skew.cpp) also counts how many other faces rank ahead of the ones sharing the ridge. A face normal that ranks poorly can still belong to the actual contact. No case tripped the 5 µm position or depth thresholds or the 0.0001 normal-vector difference threshold.
- [35,569 lens cases](results/lenses.txt) were judged across three shape pairings. The [reference](polycast.cpp) builds candidate axes from the stored coordinates in double precision, excludes ties and sub-noise overlaps, and checks approach, departure, normal, surface points, and location or depth. All five flag columns were clear. The saved SHA-256 covers the entire printed dump, including the inputs used for matching.

## Cost and limits

The search examines the faces at a supporting vertex. A 250-sided cone tip took about 53 µs per query in this [short local benchmark](results/valence.txt). The 128-sided prism used four allocations totalling 10,240 requested bytes per query through the Jolt allocator. The test uses the median of seven batches of 100 queries on one Mac. These are selected high-cost geometries. The point search is still bounded and the checks cannot exclude every near-tie.

## Replay

From this folder supply absolute paths to your local Apple Silicon CMake Release builds. The control records the three expected failures on unmodified stock. The next command runs those three checks, both sweeps and the benchmark on the combined build. The last command runs the longer lens checks. The generator depends on the compiler and standard library.

```bash
set -eu
work=$(mktemp -d)
python3.12 -B check.py "$STOCK" "$work/stock" --control
python3.12 -B check.py "$REPAIRED" "$work/combined"
bash lenses.sh "$REPAIRED" "$work/lenses"
```

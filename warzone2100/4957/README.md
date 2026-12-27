# Warzone 2100 #4957 · Can a truck reach this oil?

Thanks to [duckfood for the Roughness report and PeacemakerAI test](https://github.com/Warzone2100/warzone2100/issues/4957) and hiSandog for suggesting a comparison from the same starting point.

**Two cliff pockets were incorrectly connected. The right-hand site really can be built on after clearing three trees.** Both engine APIs agreed with each other in every case. They share the same cached terrain labels.

[Patch for 4.7.0](changes/release.patch) · [Patch for the tested development revision](changes/master.patch) · [Run the skirmish](probe/) · [All 128 orders](results.csv)

## What changed in play

Each truck tried each target once per condition. We used the four original wheeled trucks, two per player. For each engine we ran four rotations with the trees present and four with the same three trees removed. We repeated the series with actual derrick orders, giving **32 headless skirmishes** in total. Each ran for 180 game seconds after dispatch.

| Test | 4.7.0 | With patch | Completed derricks on each build |
| --- | --- | --- | --- |
| Left, oil (27,56) | Both say yes | Both say no | 0/4 in either tree condition |
| Centre, oil (67,38) | Both say yes | Both say no | 0/4 in either tree condition |
| Right, oil (89,41) | Both say yes | Both say yes | 0/4 intact, 4/4 cleared |
| Open oil (60,75) | Both say yes | Both say yes | 4/4 in either tree condition |

For ordinary move orders to the reported tiles just north of the left and centre oils, stock trucks set off and stopped five and three tiles short. With the patch, none of those eight moves started on the intact map. The same held after clearing the trees. Stock **build** orders for those two oils briefly became active without leaving the starting tile. Issuing an order in JS can return true even when the simulation later discards it.

The reporter’s [pathfinder](https://github.com/duckfood/PeacemakerAI/blob/f5d6cf8a085fdd86720a6b353e9c8b71a1875ead/multiplay/skirmish/PeacemakerAI_includes/map.js#L482) found no path to the two pockets even with destruction allowed. With trees intact it found a path to the right only when allowed to clear obstacles. Removing exactly three trees in the running match left 538 others and let all four starts build on the right in separate trials.

## How two small mismatches combined

1. Both [script calls](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/wzapi.cpp#L1697-L1720) call [fpathCheck](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/fpath.cpp#L752-L779). It adjusts blocked endpoints and compares region numbers. The [initial map fill](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/map.cpp#L1904-L1977) crossed diagonal gaps between two cliffs. For instance (37,54) touches (38,53) diagonally, but (37,53) and (38,54) are cliffs. Ordinary [A* movement](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/astar.cpp#L399-L416) cannot squeeze through.
2. Walking only cardinal neighbours during the fill keeps every ordinary legal connection, because a legal diagonal has a route through its side tiles. Actual paths can still use diagonals. The lookup remains constant time.
3. This exposed a second problem. The seed loops skipped the last playable row and column. Two isolated cells could both have label zero and compare equal. On Roughness, (94,49) and (52,94) already did. Changing directions alone added another false connection from (94,49) to (94,79). Extending the seed loops to match the traversal bounds fixed both. The number of unlabelled land tiles on Roughness went from 4 to 8 with the partial change, then to 0.

## Wider checks and limits

We compiled the original and edited C++ flood functions with a small static terrain adapter for [4.7.0](https://github.com/Warzone2100/warzone2100/commit/7d3d8e51a61ceee89e6bf672a41337e1a9cd7392) and [39fd717](https://github.com/Warzone2100/warzone2100/commit/39fd717a8e1f26f63d5e31e7c1f5e57a1db6e4e1). The two full builds used in matches were local macOS arm64 builds of 4.7.0, with identical build settings, release data, a null renderer and the macOS background app registration call omitted in both. The development revision was checked at function level only.

| Static fill across 39 maps | Unlabelled land | Water | Hover |
| --- | ---: | ---: | ---: |
| Stock | 88 | 6 | 86 |
| Direction change alone | 103 | 6 | 101 |
| Both changes | 0 | 0 | 0 |

Every label matched the independent reference across 927,358 tiles in all six variants. Land partitions differed between the two movement rules on 32 maps, but only **8 of 23,539** starting truck and oil pairs changed, all four trucks against the two Roughness pockets. Five scripted maps were excluded.

From this folder, point the commands below at a 4.7.0 Git checkout containing both commit objects. The checks need Python 3.10+, Git and a C++17 compiler.

```sh
python3 lab/terrain.py /path/to/warzone2100 --all
python3 lab/check_cpp.py /path/to/warzone2100
```

This is a candidate change to terrain connectivity. Dynamic blockers, campaign scroll changes, special destination handling and live network games need separate coverage. Region numbers may change. Since [orders also use this check](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/order.cpp#L1398-L1412), test offline or with matching builds. Please try the four rotations on Linux, especially the two edge checks.

Assisted by OpenAI Codex

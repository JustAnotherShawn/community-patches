# Oil orders in Cobra, Nexus and SemperFi

These two candidate fixes address separate decisions in the skirmish AI scripts. Each patch can be applied independently. Neither changes movement, construction or the duration of a cooldown.

## Distinct sites sharing one cooldown

All three bots key a 50-second cooldown by `y * mapWidth * x`. On 4c-cockpit, both (4, 8) and (8, 4) produce 4096. Ordering a derrick at one suppresses the other even when another truck is available. [oil-cooldown.patch](oil-cooldown.patch) uses `y * mapWidth + x`, which assigns each in-bounds tile its own key.

The 39 static 4.7.0 skirmish maps contain 1,666 oil sites. The old expression collides for 134 distinct pairs across 15 maps. The new one has zero collisions. Roughness has no such pair. Map counts describe possible conflicts, not their frequency in matches. This test skips scripted maps.

## SemperFi reusing a previous candidate

When oil A is cooling down, the selected truck and distance can carry over to oil B. SemperFi may order a truck to B even if no truck can reach it or B is unsafe. With two eligible trucks it can also choose the farther one. [semperfi-target.patch](semperfi-target.patch) makes the candidate and distance local to each site.

## Reproduce

Use Node.js 18 or newer and a local Warzone 2100 Git checkout containing [4.7.0](https://github.com/Warzone2100/warzone2100/commit/7d3d8e51a61ceee89e6bf672a41337e1a9cd7392) and [the tested development revision](https://github.com/Warzone2100/warzone2100/commit/39fd717a8e1f26f63d5e31e7c1f5e57a1db6e4e1). Run from this directory.

```sh
node check.js /path/to/warzone2100
```

The checker reads pinned files with Git and applies candidate patches to temporary copies. It runs each original selector and cooldown function with controlled game API responses. It checks stock behaviour, each fix alone and both together on both revisions. Every colliding pair is replayed with a second truck available. The same-site control checks 49,999 and 50,000 ms, and the SemperFi cases vary reachability, danger and truck distance.

These scripted checks cover issued orders. A successful order alone cannot establish that a truck arrived or a derrick was completed.

## Live check on Cockpit

In [six controlled 4.7.0 skirmishes](live/), each of the three bundled selectors completed one derrick with the original key and both with just the cooldown patch. Both oils were reachable by both trucks. Repeats stayed blocked through 49.9 seconds and became eligible at 50 seconds. The live test isolates the collision. The separate SemperFi candidate selection fix is covered by the scripted tests above.

Assisted by OpenAI Codex

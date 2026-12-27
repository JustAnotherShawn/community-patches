# Warzone 2100 · From picking an oil site to finishing the derrick

A truck can get a positive reachability answer, receive an order and still fail to build. These three investigations isolate different decisions in that sequence.

| Question | Finding | Evidence |
| --- | --- | --- |
| [Can a truck reach the oil?](4957/) | The terrain cache linked two cliff pockets on Roughness. Fixing the diagonal rule exposed a second issue at the map edge. | [32 skirmishes](4957/results.csv) and 39 static maps |
| [Which truck claims it?](build-orders/) | The first foundation wins. Repeating a build every 100 ms could cycle through 62 foundations on one tile. A quick change of target exposed a separate cancellation bug. | [60 trials](build-orders/results.csv) and a [local interactive replay](build-orders/replay.html) |
| [Why did the AI skip another oil?](ai-oil/) | Three bots can share a cooldown between unrelated sites. SemperFi can also carry a truck choice across sites. | [Six controlled games](ai-oil/live/) and [selector tests](ai-oil/check.js) |

Thanks to [duckfood and hiSandog on #4957](https://github.com/Warzone2100/warzone2100/issues/4957) for the original terrain case and suggestion to match the starting conditions. The order and AI behaviours turned up in follow-up experiments. Only the first folder addresses the reported terrain issue.

## Try a change

Each folder includes its own tests and patch files. The links below target [4.7.0](https://github.com/Warzone2100/warzone2100/commit/7d3d8e51a61ceee89e6bf672a41337e1a9cd7392) or [development commit 39fd717](https://github.com/Warzone2100/warzone2100/commit/39fd717a8e1f26f63d5e31e7c1f5e57a1db6e4e1).

| Change | 4.7.0 | Development |
| --- | --- | --- |
| Terrain | [release.patch](4957/changes/release.patch) | [master.patch](4957/changes/master.patch) |
| Build orders, test both together | [Preserve work](build-orders/release-order.patch) and [reset stale target](build-orders/release-redirect.patch) | [Preserve work](build-orders/master-order.patch) and [reset stale target](build-orders/master-redirect.patch) |
| AI cooldown | [Oil key](ai-oil/oil-cooldown.patch) | Same patch |
| SemperFi selection | [Per-site choice](ai-oil/semperfi-target.patch) | Same patch |

Use a clean matching Warzone checkout. From its root, run `git apply --check /absolute/path/to/change.patch`, then `git apply /absolute/path/to/change.patch`. Rebuild for C++ changes. Refresh the packaged multiplayer data when changing built-in bot scripts. The tests can also stage temporary mods without replacing installed data.

These are candidate fixes. The full game runs used 4.7.0 built locally for Apple Silicon. Both revisions passed patch application checks. Development coverage is detailed in each folder. Use offline test games and matching versions. No game assets, compiled binaries or user profiles are included.

Assisted by OpenAI Codex

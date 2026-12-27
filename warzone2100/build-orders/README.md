# What happens when several trucks want one oil?

[Interactive replay of the retry test](replay.html) · [All 60 trial results](results.csv) · [Test cases](stage.py)

An order does not reserve oil. On Roughness (36,10), the **first truck to place a foundation** claimed it. We saw at most one foundation there at a time. Friendly trucks shared construction. A rival could arrive after an earlier request and still claim the oil if its truck got into position first.

## Who wins and who helps?

These are game seconds from first observed foundation to completion on a local 4.7.0 build. The ordinary truck uses the stock construction turret. Sampling resolution is 100 ms.

| Condition | Observed result |
| --- | --- |
| 1 / 2 / 3 / 4 / 8 adjacent friendly builders | 10.0 / 5.0 / 3.4 / 2.5 / 1.3 seconds |
| One friendly neighbour with no order | Joined in the next tick, 5.1 seconds total |
| Idle helper five tiles away, then six | 7.4 seconds at five, 10.0 at six |
| Two allied players | One player owned the derrick, both worked on it, 5.0 seconds |
| Rival trucks already adjacent and ordered on the same tick | Slot 0 won all three arrangements, including reversed creation order and swapped sides |
| Slot 0 ordered first from five tiles away, slot 1 ordered 0.5 seconds later from beside the oil | Slot 1 won |
| Only builder removed 1.5 seconds after placement | The partly built foundation decayed and oil returned |
| Builder removed, adjacent friendly truck left idle | It finished the same foundation |
| Rival ordered while the abandoned foundation still existed | The rival went idle. It did not automatically claim the oil after it reappeared |

The [player update loop](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/loop.cpp#L561-L585) explains the controlled same-tick result. The [building action](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/action.cpp#L1490-L1602) checks the structure currently on site. Idle constructors can [select nearby friendly work](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/order.cpp#L293-L338). The spare truck above still reported order 0 while its action changed to 2 (building). Checking only the order can miss a working truck.

## Two separate failure modes

**Identical order sent again.** The script API compared the action position with a [tile corner and queued the centre](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/wzapi.cpp#L387-L393). During a busy sequence the next request could also be in flight before the first became active. A location-only change at the sender still produced two distinct foundations in our fastest test. At the receiving end, a repeat used to put the truck back into the move-to-build action.

| Repeat interval | Original result measured from first foundation | With both construction changes |
| --- | --- | --- |
| 100 ms | 62 successive foundation IDs and no completed derrick | 1 ID, 10.0 s |
| 200 ms | 22.3 s | 1 ID, 10.0 s |
| 500 ms | 12.9 s | 1 ID, 10.0 s |
| 1 s | 11.5 s | 1 ID, 10.0 s |

The scripted requests started at 1.5 s and stopped when complete or after game time 20 s. The 100 ms stock test issued 185 requests. A foundation could disappear before any construction points were added. The test ran to game time 35 s.

The order patch removes the mismatched script check and keeps an active build when the same truck receives a matching build type, structure, world position and facing against a live target. It leaves queue processing intact. Repeated calls can still generate messages. Line builds, help orders and actual changes of target are separate cases.

**A different build target.** A second request for (33,7) two seconds after the first worked. Just 100 ms after the first, the truck drove to the second site but failed to build. The [action cleanup](https://github.com/Warzone2100/warzone2100/blob/4.7.0/src/action.cpp#L630-L665) could cancel the new action when the old foundation died. The redirect patch sets the new action target when movement to a build begins. Both timing cases then completed the second derrick.

Test the two changes together. The order change alone fixed identical retries but left the rapid redirect broken. The redirect change alone let the 100 ms trial finish after retries stopped, but we counted 93 distinct foundations in that run. The combined result kept one. These intermediate experiments were separate from the 60 comparison runs.

| Source | Preserve active work | Reset stale action target |
| --- | --- | --- |
| [4.7.0](https://github.com/Warzone2100/warzone2100/commit/7d3d8e51a61ceee89e6bf672a41337e1a9cd7392) | [release-order.patch](release-order.patch) | [release-redirect.patch](release-redirect.patch) |
| [39fd717](https://github.com/Warzone2100/warzone2100/commit/39fd717a8e1f26f63d5e31e7c1f5e57a1db6e4e1) | [master-order.patch](master-order.patch) | [master-redirect.patch](master-redirect.patch) |

## Run offline

Use Python 3.10+ and the original 4.7.0 map and game data. From this folder, set `WZ` to the game executable and `DATA` to the data directory. The test adds identical basic trucks in an isolated local skirmish. Never run this test mod in network play.

```sh
case_name=repeat
run="$(mktemp -d)/oil"
python3 stage.py "$run" "$case_name"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$WZ" \
  --configdir="$run" --datadir="$DATA" --headless --nosound --autogame \
  --skirmish=reach4957.json --mod_mp=Reach4957.wz --gametimelimit=5 \
  --portmapping=0 >"$run/output" 2>&1
python3 check.py "$case_name" "$run/output"
```

Use `python3 check.py --help` to list scenarios and add `--expect-fixed` when checking the patched run. The 30 scenarios ran on a macOS arm64 source build with the stock game logic and again with both construction changes plus the [terrain fix](../4957/). Both used the same headless setup described there. These fixtures test one site with scripted orders, no combat and ordinary trucks. They do not measure game balance. The development patches are application-checked only. Human controls, other structures, queued commands, network synchronisation and saved games deserve wider testing.

In the CSV, requests count the initial and repeated build or help calls for the first site. A redirect is tracked separately. Owner is the final owner at the first site. Elapsed time in milliseconds starts at the first observed foundation and stays empty if that site never finished. The replay uses captured state transitions at the same sampling interval. Open it in a local browser.

Assisted by OpenAI Codex

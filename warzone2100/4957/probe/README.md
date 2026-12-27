# Reproduce the Roughness result

Run an offline skirmish with Python 3.10+ and Warzone 2100 4.7.0, using the original maps. Both players run the same probe. The host uses the skirmish extra script. The other player loads the AI from a temporary mod. Game assets and PeacemakerAI are not bundled.

## One run

From this folder, set `WZ` to the executable and `DATA` to its data folder containing base.wz and mp.wz. Use a new directory for every run. Capture stderr as shown.

```sh
run="$(mktemp -d)/roughness"
python3 stage.py "$run" --rotate 2 --seconds 180 --derricks --clear-gap
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$WZ" \
  --configdir="$run" --datadir="$DATA" --headless --nosound --autogame \
  --skirmish=reach4957.json --mod_mp=Reach4957.wz --gametimelimit=5 \
  --portmapping=0 >"$run/output" 2>&1
python3 summarize.py "$run/output"
```

Add `--expect-fixed` to the last command on a patched build. It checks all four targets and 32 oils from every start, the edge cases, suppressed orders and, in construction mode at 180 seconds or longer, completed derricks. A stock build should fail those assertions.

## Recreate the 32 matches

Run both builds with rotations 0 through 3 for each of the four rows below. Specify `--seconds 180` every time. Rotations change which truck gets each order. All four trucks still query every target before orders start.

| Mode | Additional staging flags |
| --- | --- |
| Move, original map | None |
| Move, three trees removed | `--clear-gap` |
| Build, original map | `--derricks` |
| Build, three trees removed | `--derricks --clear-gap` |

The original issue’s move targets are left (27,55), centre (67,37), control (65,80) and right (89,40). For the build runs the actual oils are (27,56), (67,38), (60,75) and (89,41) respectively. The open control for construction is a different tile because the original control has no oil.

The optional clearing test removes TreeSnow1 (82,46), TreeSnow2 (85,48) and TreeSnow3 (84,41) from the running match. It verifies that every other tree ID, position and type remains unchanged. The map on disk is untouched.

For the path comparisons in the build rows add `--peacemaker /path/to/PeacemakerAI/multiplay/skirmish/PeacemakerAI_includes/map.js` to staging. Use [this exact revision](https://github.com/duckfood/PeacemakerAI/tree/f5d6cf8a085fdd86720a6b353e9c8b71a1875ead). The adapter loads that file locally after checking its digest, builds its feature overlay and calls its unmodified pathfinder. Keep generated mods and game logs local. The comparison runs the pathfinder only, with the same four start tiles and propulsion types, independently of the rest of the bot.

## Read the results

The [CSV](../results.csv) contains one row per ordered truck. In the logs each `WZ4957` line contains one JSON record. The host triggers a synthetic game over after both players finish the measurements.

- `cleared` is 1 when the three trees were removed. `oils_both_yes` counts oil centres accepted by both APIs. `api_bits` is the paired answer for the named movement target. The same answer was checked for its oil in the build data. A value of 3 means both APIs accepted it, 0 means neither, 1 means only propulsionCanReach, 2 means only droidCanReach.
- Each truck queries 3×3 grids around all 32 oils, NW to SE in row order. There are 1,152 paired grid queries per run. Blocked endpoints may be moved to nearby open tiles. The APIs share a starting tile, though one gets the droid’s precise position and the other takes tile coordinates.
- `path_no_clear` and `path_allow_clear` give PeacemakerAI step counts to the named **movement target**, including on build rows. Empty cells mean the comparison was not run.
- `saw_order` records whether the requested order became active. `left_start`, final coordinates and closest distance in tiles are sampled every 100 game milliseconds. `built` requires a finished extractor owned by the issuing player on the exact ordered tile. In the cleared condition the right-hand move got within one tile and the separate build test succeeded.
- Two edge tests ask whether (94,49) connects to (94,79) or (52,94). The probe counts zero region labels on playable interior land and on hover terrain separately.

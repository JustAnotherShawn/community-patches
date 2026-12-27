# Two oil sites on Cockpit

This is a controlled test of oil selection in Warzone 2100 4.7.0. It needs a local 4.7.0 game and source checkout, Python 3.10+ and the candidate `oil-cooldown.patch`. It uses the game's QuickJS runtime. No game assets or bot sources are bundled here.

## Results

In [six isolated runs](results.json) on a local 4.7.0 build, Cobra, Nexus and SemperFi each completed one derrick on stock scripts at (4,8). With the cooldown patch alone, each completed both derricks. In all six matches the selectors rejected immediate repeat assignments and requests at 49.9 seconds, then accepted requests at 50 seconds.

## Run a pair

Run from this directory. Set `WZ` to the local game executable, `DATA` to its data directory and `SOURCE` to the root of a clean 4.7.0 checkout. Set `PATCH` to the path of `oil-cooldown.patch`. Use a fresh directory for every match.

```sh
run_oil_pair() {
  bot="$1"
  for variant in stock patched; do
    dir="$(mktemp -d)/cockpit"
    set --
    if [ "$variant" = patched ]; then set -- --patched; fi
    python3 stage.py "$dir" "$SOURCE" --patch "$PATCH" --dispatch "$bot" "$@" || return 1
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$WZ" \
      --configdir="$dir" --datadir="$DATA" --headless --nosound --autogame \
      --skirmish=reach4957.json --mod_mp=Reach4957.wz --gametimelimit=5 \
      --portmapping=0 >"$dir/output" 2>&1 || return 1
    python3 check.py "$dir/output" "$@" || return 1
  done
}
run_oil_pair cobra
run_oil_pair nexus
run_oil_pair semperfi
```

Staging extracts the relevant JS functions from the supplied local game sources. The patched variant changes only the oil cooldown expression in memory. The checkout stays unchanged. Keep staged directories private because they contain local copies of the bot code and engine logs.

## What the test measures

The host on Sk-cockpit places both starting construction trucks in one group. Each instance of the original oil selector sees only the real oil features at (4,8) and (8,4). We check both trucks at (9,7) and (10,7) are healthy and that the engine reports both sites reachable from both trucks. The selectors use live engine functions for distance, threat checks, group membership, reachability and caller-specific cooldown storage. Cobra's repair decision is held off for these healthy trucks. The opponent remains idle.

All three selectors run in separate closures. At the first call, an immediate repeat and 49.9 seconds, the test records requests without forwarding them. At 50 seconds it forwards the selected bot's requests to the engine. Cobra returns after one order, so it gets a second call one second later to let the engine apply the first order. The test checks completed derricks 45 seconds after dispatch. Omit `--dispatch BOT` for a selection-only run. The fixture isolates the cooldown behaviour. Full matches also depend on bot scheduling and other oil sites, so it cannot establish how often this happens in a match.

An order record holds truck ID, x, y and the engine return value. A null return indicates an observed request, deliberately withheld. With 128 columns, the shared stock key is `oil4096`. The candidate assigns `oil1028` and `oil520` to the two tiles. The time window remains 50 seconds.

Assisted by OpenAI Codex

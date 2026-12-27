"""Stage a 4.7.0 Cockpit test from the supplied local Warzone sources."""
import argparse
import json
import re
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

HERE = Path(__file__).resolve().parent
AI = Path("data/mp/multiplay/skirmish")
BOTS = {
    "cobra": ("lookForOil", {"build": "conCanHelp", "miscFunctions": "isDefined distanceToBase isUnsafeEnemyObject",
                             "performance": "stopExecution"}),
    "nexus": ("buildDerrick", {"build": "conCanHelp", "misc": "defined throttleThis sortByDistToBase threatInRange secondsToMilliseconds"}),
    "semperfi": ("lookForOil", {"miscFunctions": "defined sortByDistToBase isUnsafeEnemyObject",
                                "performance": "ThrottleThis"}),
}


def extract(folder, file, name):
    source = (folder / f"{file}.js").read_text(encoding="utf-8")
    match = re.findall(rf"^function {name}\([^\n]*\)\s*\{{.*?^\}}", source, re.M | re.S)
    if len(match) != 1:
        raise ValueError(f"Expected exactly one top-level function {name} in {folder.name}/{file}.js")
    return match[0]


def selector(root, bot, patch):
    folder = root / AI / f"{bot}_includes"
    name, deps = BOTS[bot]
    selector_code = extract(folder, "build", name)
    if patch:
        # Apply only the one cooldown-line edit for this selector, in memory.
        marker = f"+++ b/{AI}/{folder.name}/build.js\n"
        section = patch.split(marker, 1)[1].split("--- ", 1)[0].splitlines()
        old, = [s[1:] for s in section if s.startswith("-")]
        new, = [s[1:] for s in section if s.startswith("+")]
        if selector_code.count(old) != 1 or '"oil"' not in old or '"oil"' not in new:
            raise ValueError(f"{bot} cooldown patch does not match this source")
        selector_code = selector_code.replace(old, new)
    parts = [extract(folder, f, n) for f, names in deps.items() for n in names.split()]
    parts.extend([extract(folder, "build", "skipOilGrabIfEasy"), selector_code])
    wrapper = (HERE / "selector.js").read_text(encoding="utf-8")
    return wrapper.replace("__BOT__", bot).replace("__FUNCTIONS__", "\n".join(parts)).replace("__SELECT__", name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fresh_dir", type=Path)
    parser.add_argument("checkout", type=Path)
    parser.add_argument("--patched", action="store_true", help="apply cooldown patch in memory to stock selectors")
    parser.add_argument("--patch", type=Path, default=HERE.parent / "oil-cooldown.patch")
    parser.add_argument("--dispatch", choices=BOTS, help="send one bot's orders to the game after the cooldown test")
    args = parser.parse_args()
    patch = args.patch.read_text(encoding="utf-8") if args.patched else None
    selectors = [selector(args.checkout, bot, patch) for bot in BOTS]
    source = (HERE / "probe.js").read_text(encoding="utf-8").replace("__DISPATCH__", json.dumps(args.dispatch))
    source += "\n" + "\n".join(selectors)
    dest = args.fresh_dir.resolve()
    dest.mkdir(parents=True, exist_ok=False)
    tests = dest / "tests"
    tests.mkdir()
    (tests / "reach4957.js").write_text(source, encoding="utf-8")
    settings = {
        "challenge": {"name": "Cockpit oil cooldown", "map": "Sk-cockpit", "maxPlayers": 4, "version": 2,
                      "techLevel": 1, "powerLevel": 1, "bases": 1, "scavengers": 0, "alliances": 0},
        "scripts": {"extra": "reach4957.js"},
        "player_0": {"position": 0, "team": 0, "ai": "reach4957.js"},
        "player_1": {"position": 1, "team": 1, "ai": "reach4957.js", "difficulty": "Medium"},
        "player_2": {"position": 2, "team": 2, "closed": True},
        "player_3": {"position": 3, "team": 3, "closed": True},
    }
    (tests / "reach4957.json").write_text(json.dumps(settings, indent=2), encoding="utf-8")
    mods = dest / "mods/4.7.0/multiplay"
    mods.mkdir(parents=True)
    with ZipFile(mods / "Reach4957.wz", "x", ZIP_DEFLATED) as z:
        z.writestr("multiplay/skirmish/reach4957.js", "function eventStartLevel() {}\n")
        z.writestr("multiplay/skirmish/reach4957.json", json.dumps({
            "AI": {"name": "Idle control", "js": "reach4957.js", "tip": "Offline test opponent"}}))


if __name__ == "__main__":
    main()

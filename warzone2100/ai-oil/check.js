// Run via node check.js /path/to/warzone2100 with both revisions available locally.
// Only the selectors and cooldowns are real. The game API is a deterministic stub.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const {execFileSync} = require("node:child_process");

assert(process.argv[2], "Pass the Warzone 2100 Git checkout");
const git = (...args) => execFileSync("git", ["-C", process.argv[2], ...args]);
const release = "7d3d8e51a61ceee89e6bf672a41337e1a9cd7392";
const master = "39fd717a8e1f26f63d5e31e7c1f5e57a1db6e4e1";
const bots = ["cobra", "nexus", "semperfi"];
const folder = ai => "data/mp/multiplay/skirmish/" + ai + "_includes/";
const cooldown = "oil-cooldown.patch", target = "semperfi-target.patch";

function collisions() {
    const files = git("ls-tree", "-r", "--name-only", release, "--", "data/mp/multiplay/maps")
        .toString().split("\n").filter(f => f.endsWith("/game.map"));
    const pairs = [];
    let sites = 0, affected = 0;
    for (const file of files) {
        const data = git("show", release + ":" + file);
        assert.equal(data.readUInt32LE(4), 10);
        const width = data.readUInt32LE(8);
        const features = JSON.parse(git("show", release + ":" + path.posix.dirname(file) + "/feature.json"));
        const oldKeys = new Map(), newKeys = new Set();
        const before = pairs.length;
        for (const item of Object.values(features)) {
            if (item.name !== "OilResource") continue;
            const [x, y] = item.position.map(p => Math.floor(p / 128));
            const oldKey = y * width * x, newKey = y * width + x;
            assert(!newKeys.has(newKey), "duplicate oil coordinate or new key collision");
            newKeys.add(newKey);
            const others = oldKeys.get(oldKey) || [];
            for (const other of others) pairs.push({width, a: other, b: {x, y}});
            others.push({x, y});
            oldKeys.set(oldKey, others);
            sites++;
        }
        if (pairs.length > before) affected++;
    }
    assert.deepEqual([files.length, sites, affected, pairs.length], [39, 1666, 15, 134]);
    console.log("4.7.0 static maps: 134 colliding pairs on 15/39 maps, 1666 sites. New key: 0.");
    return pairs;
}

// The pinned files use unindented closing braces for top-level functions.
function extract(source, name) {
    const start = source.indexOf("function " + name + "(");
    const end = source.indexOf("\n}", start);
    assert(start >= 0 && end > start, "missing function " + name);
    return source.slice(start, end + 2);
}

function selector(tmp, ref, ai) {
    const nexus = ai === "nexus", cobra = ai === "cobra";
    const entry = nexus ? "buildDerrick" : "lookForOil";
    const helper = nexus ? "throttleThis" : cobra ? "stopExecution" : "ThrottleThis";
    const source = fs.readFileSync(path.join(tmp, folder(ai), "build.js"), "utf8");
    const support = git("show", ref + ":" + folder(ai) + (nexus ? "misc.js" : "performance.js")).toString();
    const script = new vm.Script([
        support.includes("function callerTable(") ? extract(support, "callerTable") : "",
        extract(support, helper), ai === "semperfi" ? "" : extract(source, "conCanHelp"),
        extract(source, entry)
    ].join("\n"), {filename: ai + ".js"});
    return (width = 128) => {
        const env = {
            mapWidth: width, gameTime: 1000, orders: [], throttleTimes: {},
            oil: [], trucks: [{id: 1, x: 9, y: 7}, {id: 2, x: 10, y: 7}],
            defined: x => x !== undefined, isDefined: x => x !== undefined,
            debugGetCallerFuncObject: () => env[entry], secondsToMilliseconds: t => 1000 * t,
            currently_dead: false, forceDerrickBuildDefense: false, skipOilGrabIfEasy: () => false,
            chance: () => false, highOilMap: () => false, repairDroid: () => false,
            oilGrabberGroup: 0, oilBuilders: 0, groups: {oilBuilders: 0}, ALL_PLAYERS: -1,
            OIL_RES_STAT: 0, __OIL_RES: 0, FEATURE_STATS: {oils: 0}, OIL_THREAT_RADIUS: 6,
            DROID: 1, me: 0, ENEMIES: -2, DORDER_BUILD: 1, DORDER_LINEBUILD: 2,
            DORDER_RECYCLE: 3, DORDER_HELPBUILD: 4, DORDER_RTR: 5, DORDER_DEMOLISH: 6,
            DERRICK_STAT: 0, _STRUCTURES: {derrick: 0}, BASE_STRUCTURES: {derricks: 0},
            enumGroup: () => env.trucks.map(t => ({...t})), enumFeature: () => env.oil.slice(),
            getObject: (_, player, id) => env.trucks.find(t => t.id === id),
            sortByDistToBase: () => 0, distanceToBase: () => 0, // keep the fixture order
            distBetweenTwoPoints: (x, y, u, v) => Math.hypot(u - x, v - y),
            droidCanReach: (_, x) => x !== env.blockedX, threatInRange: x => x === env.dangerX,
            enumRange: x => x === env.dangerX ? [{}] : [], isUnsafeEnemyObject: () => true,
            orderDroidBuild: (truck, order, stat, x, y) => {
                env.orders.push([env.gameTime, truck.id, x, y]);
                return true;
            }
        };
        script.runInNewContext(env);
        return (time, oil, flags = {}) => {
            Object.assign(env, {gameTime: time, oil, orders: []}, flags);
            env[entry]();
            return env.orders;
        };
    };
}

function test(make, pairs, fixedKey, stale) {
    const a = {x: 4, y: 8}, b = {x: 35, y: 9};
    const same = make();
    assert.equal(same(1000, [a]).length, 1);
    assert.equal(same(50999, [a]).length, 0);
    assert.equal(same(51000, [a]).length, 1);
    for (const {width, a, b} of pairs) {
        const run = make(width);
        assert.equal(run(1000, [a]).length, 1);
        const next = run(2100, [b], {trucks: [{id: 2, x: 10, y: 7}]});
        assert.deepEqual(next, fixedKey ? [[2100, 2, b.x, b.y]] : []);
    }
    // A reachable truck is selected for A, but A is cooling down. B must be
    // evaluated from scratch even if every truck fails its eligibility check.
    for (const guard of [{blockedX: b.x}, {dangerX: b.x}]) {
        const run = make();
        assert.deepEqual(run(1000, [a], guard), [[1000, 1, a.x, a.y]]);
        assert.deepEqual(run(2100, [a, b]), stale ? [[2100, 1, b.x, b.y]] : []);
    }
    const control = make();
    assert.equal(control(1000, [a]).length, 1);
    assert.deepEqual(control(2100, [a, b]), [[2100, stale ? 1 : 2, b.x, b.y]]);
}

const pairs = collisions();
for (const ref of [release, master]) {
    const tmp = fs.mkdtempSync(path.join(__dirname, ".oil-test-"));
    try {
        const originals = bots.map(ai => {
            const file = folder(ai) + "build.js";
            fs.mkdirSync(path.dirname(path.join(tmp, file)), {recursive: true});
            return [file, git("show", ref + ":" + file)];
        });
        for (const patches of [[], [cooldown], [target], [cooldown, target]]) {
            for (const [file, data] of originals) fs.writeFileSync(path.join(tmp, file), data);
            for (const patch of patches) {
                execFileSync("git", ["apply", path.join(__dirname, patch)], {
                    cwd: tmp, env: {...process.env, GIT_CEILING_DIRECTORIES: __dirname}
                });
            }
            for (const ai of bots) {
                test(selector(tmp, ref, ai), pairs, patches.includes(cooldown),
                     ai === "semperfi" && !patches.includes(target));
            }
            console.log(ref.slice(0, 8), patches.join(" + ") || "stock", "matched expectations");
        }
    } finally {
        fs.rmSync(tmp, {recursive: true, force: true});
    }
}

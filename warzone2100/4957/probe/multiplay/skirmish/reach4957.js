// Original offline regression probe for Warzone 2100 issue #4957.
// Feed identical tile coordinates to the two APIs before issuing any orders.
var probeBuild = false;
var probeOil = {left: [27, 56], centre: [67, 38], control: [60, 75], right: [89, 41]};
var probeRotation = 0;
var probeDuration = 120000;
var probeClearGap = false;
var probeTreesKept = [];
var probeStart = 0;
var probeJobs = [];
var probeGoals = [
    {name: "left", x: 27, y: 55},
    {name: "centre", x: 67, y: 37},
    {name: "control", x: 65, y: 80},
    {name: "right", x: 89, y: 40}
];

function probeLog(kind, fields) {
    fields.kind = kind;
    fields.p = me;
    fields.t = gameTime;
    debug("WZ4957 " + JSON.stringify(fields));
}

function probeQuery(truck, x, y) {
    var a = droidCanReach(truck, x, y);
    var b = propulsionCanReach(truck.propulsion, truck.x, truck.y, x, y);
    return (a ? 2 : 0) + (b ? 1 : 0);
}

function probeGrid(truck, x, y) {
    var s = "";
    for (var dy = -1; dy <= 1; ++dy) {
        for (var dx = -1; dx <= 1; ++dx) {
            s += probeQuery(truck, x + dx, y + dy);
        }
    }
    return s;
}

function probeSort(a, b) {
    return a.y - b.y || a.x - b.x || a.id - b.id;
}

// In the optional treatment, open only the gap suggested by the static terrain test.
// The map file is never edited. Removal takes effect on a later game tick.
var probeGap = [["TreeSnow1", 82, 46], ["TreeSnow2", 85, 48], ["TreeSnow3", 84, 41]];

function probeTrees() {
    var names = ["Tree1", "Tree2", "Tree3", "TreeSnow1", "TreeSnow2", "TreeSnow3"];
    var rows = [];
    names.forEach(function (type) {
        enumFeature(ALL_PLAYERS, type).forEach(function (f) {
            rows.push({type: type, f: f});
        });
    });
    return rows.sort(function (a, b) { return a.f.id - b.f.id; });
}

function probeTreeKey(row) {
    return [row.type, row.f.x, row.f.y, row.f.id];
}

function probeOpenGap() {
    var trees = probeTrees(), selected = [];
    probeGap.forEach(function (item) {
        var matches = trees.filter(function (row) {
            return row.type === item[0] && row.f.x === item[1] && row.f.y === item[2];
        });
        if (matches.length === 1) selected.push(matches[0]);
    });
    if (selected.length !== probeGap.length) {
        probeLog("invalid", {reason: "Could not identify all three trees uniquely"});
        return;
    }
    probeTreesKept = trees.filter(function (row) { return selected.indexOf(row) < 0; }).map(probeTreeKey);
    selected.forEach(function (row) {
        if (!removeObject(row.f, false)) probeLog("invalid", {reason: "Tree removal was rejected"});
    });
}

function probeCheckGap() {
    var after = probeTrees().map(probeTreeKey);
    if (JSON.stringify(after) !== JSON.stringify(probeTreesKept)) {
        probeLog("invalid", {reason: "Tree inventory does not match the requested three removals"});
        return;
    }
    probeLog("cleared", {trees: probeGap, retained: after.length});
    probeTreesKept = [];
}

function probeEdges(truck) {
    var land = [], hover = [];
    if (mapWidth !== 96 || mapHeight !== 96) {
        probeLog("invalid", {reason: "Expected 96 by 96 Roughness"});
        return;
    }
    for (var y = 1; y <= mapHeight - 2; ++y) {
        for (var x = 1; x <= mapWidth - 2; ++x) {
            var tile = MapTiles[y][x];
            if (tile.terrainType === TER_CLIFFFACE) continue;
            if (tile.hoverContinent === 0) hover.push([x, y]);
            if (tile.terrainType !== TER_WATER && tile.limitedContinent === 0) land.push([x, y]);
        }
    }
    var edge = propulsionCanReach(truck.propulsion, 94, 49, 94, 79);
    probeLog("edges", {zeroLand: land, zeroHover: hover, connected: edge,
                       across: propulsionCanReach(truck.propulsion, 94, 49, 52, 94),
                       acrossLabels: [MapTiles[49][94].limitedContinent, MapTiles[94][52].limitedContinent],
                       labels: [MapTiles[49][94].limitedContinent, MapTiles[79][94].limitedContinent]});
}

function probeObserve(j, d) {
    var dx = d.x - j.site[0], dy = d.y - j.site[1];
    var d2 = dx * dx + dy * dy;
    if (j.d2 === null || d2 < j.d2) {
        j.d2 = d2;
        j.near = [d.x, d.y, gameTime];
        if (d2 === 0) j.arrive = gameTime;
    }
    if ((d.x !== j.origin[0] || d.y !== j.origin[1]) && j.departed === null) {
        j.departed = gameTime;
    }
    if (d.order === (probeBuild ? DORDER_BUILD : DORDER_MOVE) && j.active === null) j.active = gameTime;
    if (d.order !== j.order) {
        j.order = d.order;
        j.changed = gameTime;
    }
    j.end = [d.x, d.y];
}

function probeRun() {
    probeStart = gameTime;
    var trucks = enumDroid(me, DROID_CONSTRUCT).sort(probeSort);
    var oils = enumFeature(ALL_PLAYERS, "OilResource").sort(probeSort);
    probeLog("start", {trucks: trucks.length, oils: oils.length, rotation: probeRotation, clearGap: probeClearGap,
                       duration: probeDuration, build: probeBuild, compare: typeof probePaths === "function"});
    if (trucks.length !== 2 || oils.length !== 32) {
        probeLog("invalid", {reason: "Expected two construction trucks per player and 32 oils"});
        if (me === 0) queue("probeStop", 1000);
        return;
    }
    if (me === 0 && probeClearGap) probeCheckGap();
    if (me === 0) probeEdges(trucks[0]);
    if (typeof probePaths === "function") probePaths(trucks);
    trucks.forEach(function (d, i) {
        var g = probeGoals[(2 * me + i + probeRotation) % 4];
        var job = {id: d.id, goal: g, origin: [d.x, d.y], prop: d.propulsion,
                   site: probeBuild ? probeOil[g.name] : [g.x, g.y],
                   d2: null, arrive: null, active: null, departed: null, lost: false};
        probeObserve(job, d);
        probeJobs.push(job);
        var checks = probeGoals.map(function (target) {
            return probeQuery(d, target.x, target.y);
        });
        probeLog("targets", {id: d.id, origin: job.origin, prop: d.propulsion, answers: checks});
        for (var k = 0; k < oils.length; k += 8) {
            var grids = oils.slice(k, k + 8).map(function (o) {
                return [o.x, o.y, probeGrid(d, o.x, o.y)];
            });
            probeLog("grids", {id: d.id, grids: grids});
        }
    });
    // Both players complete their checks before either sends an order.
    queue("probeDispatch", 500);
}

function probeDispatch() {
    var trucks = enumDroid(me, DROID_CONSTRUCT).sort(probeSort);
    probeJobs.forEach(function (j, i) {
        var d = trucks[i];
        if (!d || d.id !== j.id || d.x !== j.origin[0] || d.y !== j.origin[1]) {
            probeLog("invalid", {id: j.id, reason: "Truck moved before dispatch"});
            return;
        }
        j.answer = probeQuery(d, j.site[0], j.site[1]);
        if (probeBuild) {
            j.issued = orderDroidBuild(d, DORDER_BUILD, "A0ResourceExtractor", j.site[0], j.site[1]);
        } else {
            j.issued = orderDroidLoc(d, DORDER_MOVE, j.goal.x, j.goal.y);
        }
        probeLog("dispatch", {id: j.id, goal: j.goal, site: j.site, answer: j.answer, issued: j.issued});
    });
    probeStart = gameTime;
    setTimer("probeSample", 100);
}

function probeSample() {
    var trucks = enumDroid(me, DROID_CONSTRUCT);
    var finished = gameTime - probeStart >= probeDuration;
    probeJobs.forEach(function (j) {
        var d = trucks.filter(function (t) { return t.id === j.id; })[0];
        if (d) probeObserve(j, d);
        else j.lost = true;
        if (finished && probeBuild) {
            j.built = enumStruct(me, "A0ResourceExtractor").some(function (s) {
                return s.x === j.site[0] && s.y === j.site[1] && s.status === BUILT;
            });
        }
        if (finished) probeLog("end", j);
    });
    if (finished) {
        removeTimer("probeSample");
        if (me === 0) queue("probeStop", 1000);
    }
}

function probeStop() {
    probeLog("stop", {});
    gameOverMessage(true);
}

function eventStartLevel() {
    if (me === 0 && probeClearGap) queue("probeOpenGap", 500);
    queue("probeRun", 1000);
}

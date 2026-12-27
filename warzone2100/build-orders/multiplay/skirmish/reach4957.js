// Offline test only. Do not load in network play.
var scenario = __CASE__;
var site = scenario.site || [36, 10];
var oilName = "A0ResourceExtractor";
var previous = "", frameAt = 0, spawned = [], orders = [], dropped = false, switched = false;
function record(event, v) {
    debug("WZRACE " + JSON.stringify({event: event, t: gameTime, p: me, v: v}));
}
function atSite(s) { return s.x === site[0] && s.y === site[1]; }
function structures() { return enumStruct(0, oilName).concat(enumStruct(1, oilName)).filter(atSite); }
function getTruck(j) {return enumDroid(j[0], DROID_CONSTRUCT).filter(function (d) {
    return d.x === site[0] + j[1] && d.y === site[1] + j[2];
})[0];}
function createTest() {
    if (me === 0) {
        if (scenario.allied) setAlliance(0, 1, true);
        if (!enumFeature(ALL_PLAYERS, "OilResource").some(atSite)) record("invalid", "missing oil");
        scenario.trucks.forEach(function (j) {
            var d = addDroid(j[0], site[0]+j[1], site[1]+j[2], "Lab", "Body1REC", "wheeled01", "", "", "Spade1Mk1");
            if (!d || !getTruck(j)) record("invalid", "failed to stage");
            else spawned.push([d.player, d.id]);
        });
        record("setup", {ids:spawned, scenario:scenario, status:BUILT, build:DORDER_BUILD, help:DORDER_HELPBUILD});
    }
    setTimer("runRace", 100);
}
function runRace() {
    var frames = structures();
    scenario.trucks.forEach(function(j, i) {
        if (me !== j[0] || gameTime < 1500 + j[3]) return;
        if (orders[i] && (!scenario.repeat || gameTime - orders[i] < scenario.repeat ||
            gameTime > 20000 || (frames.length && frames[0].status === BUILT))) return;
        var truck = getTruck(j);
        orders[i] = gameTime;
        if (!truck) { record("invalid", ["cannot order", i]); return; }
        var request;
        if ((j[4] === "help" || scenario.repeatHelp) && frames.length === 1) request = orderDroidObj(truck,DORDER_HELPBUILD,frames[0]);
        else if (j[4] === "help") record("invalid", "missing foundation");
        else request = orderDroidBuild(truck, DORDER_BUILD, oilName, site[0], site[1]);
        record("request", {id:truck.id, ok:request, type:scenario.repeatHelp && frames.length ? "help" : j[4]||"build"});
    });
    if (me !== 0) return;
    var trucks = enumDroid(0,DROID_CONSTRUCT).concat(enumDroid(1,DROID_CONSTRUCT));
    var states = spawned.map(function(pair) {
        var d = trucks.filter(function(t) {return t.player === pair[0] && t.id === pair[1];})[0];
        return d ? [d.order, d.x, d.y, d.action] : null;
    });
    var state = {s:frames.map(function(s) {return [s.player,s.id,s.status];}),d:states,oil:enumFeature(ALL_PLAYERS,"OilResource").some(atSite)};
    if (JSON.stringify(state) !== previous) {
        previous = JSON.stringify(state);
        record("change", state);
    }
    if (frames.length && !frameAt) frameAt = gameTime;
    if (scenario.drop && !dropped && frameAt && gameTime - frameAt >= 1500) {
        dropped = true;
        var builder = trucks.filter(function(t) {return t.player === spawned[0][0] && t.id === spawned[0][1];})[0];
        record("drop", {id:builder.id, ok:removeObject(builder, false)});
    }
    if (scenario.switchAt && gameTime >= scenario.switchAt && !switched) {
        switched = true;
        var d = trucks.filter(function (x) {return x.player === 0 && x.id === spawned[0][1];})[0];
        var ok = orderDroidBuild(d, DORDER_BUILD, oilName, 33, 7);
        record("switch", {requested:ok, id:d.id, from:d.order});
    }
    if (gameTime >= (scenario.end || 20000)) {
        if (scenario.switchAt) state.secondBuilt = enumStruct(0,oilName).some(function(s) {
            return s.x === 33 && s.y === 7 && s.status === BUILT;
        });
        record("end",state);
        removeTimer("runRace");
        gameOverMessage(true);
    }
}
function eventStartLevel() {queue("createTest",500);}

// Offline selection test. All selector instances observe the same two idle trucks.
var oilDispatch = __DISPATCH__;
var oilTests;
var oilOrders;
var oilActive = false;
var oilTime;

function oilTarget(o) {
    return (o.x === 4 && o.y === 8) || (o.x === 8 && o.y === 4);
}

function oilLog(fields) {
    fields.ms = gameTime - oilTime;
    debug("OILCHECK " + JSON.stringify(fields));
}

function oilReport(bot, d, order, stat, x, y) {
    var issue = oilActive && bot === oilDispatch;
    oilOrders.push([d.id, x, y, issue ? orderDroidBuild(d, order, stat, x, y) : null]);
    return true;
}

function oilPass(stage) {
    Object.keys(oilTests).forEach(function (bot) {
        var selector = oilTests[bot];
        oilOrders = [];
        selector();
        // Cobra returns after one order. A second call lets it reach the other site.
        if (bot === "cobra" && !(oilActive && oilDispatch === bot)) selector();
        oilLog({stage: stage, bot: bot, orders: oilOrders, keys: Object.keys(selector.throttleTimes || {})});
    });
}

function oilStart() {
    oilTime = gameTime;
    var trucks = enumDroid(me, DROID_CONSTRUCT);
    var oil = enumFeature(ALL_PLAYERS, "OilResource").filter(oilTarget);
    var group = newGroup();
    var origins = trucks.map(function (d) {
        groupAdd(group, d);
        return [d.id, d.x, d.y, d.health, oil.map(function (o) { return droidCanReach(d, o.x, o.y); })];
    });
    oilLog({stage: "fixture", width: mapWidth, sites: oil.map(function (o) {return [o.x, o.y];}),
            trucks: origins, dispatch: oilDispatch});
    if (trucks.length !== 2 || oil.length !== 2 || origins.some(function (a) {
        return a[3] !== 100 || a[4].indexOf(false) !== -1;
    })) {
        oilLog({stage: "invalid"});
        gameOverMessage(true);
        return;
    }
    oilTests = {
        cobra: oilFactory_cobra(group, enumFeature, oilReport),
        nexus: oilFactory_nexus(group, enumFeature, oilReport),
        semperfi: oilFactory_semperfi(group, enumFeature, oilReport)
    };
    oilPass("initial");
    oilPass("repeat");
    queue("oilEarly", 49900);
    queue("oilExpiry", 50000);
}

function oilEarly() { oilPass("early"); }
function oilExpiry() {
    oilActive = true;
    oilPass("expiry");
    if (oilDispatch === "cobra") queue("oilSecondCobra", 1000);
    queue("oilEnd", oilDispatch ? 45000 : 500);
}

function oilSecondCobra() {
    // Wait for the first truck's queued order before selecting a second one.
    var selector = oilTests.cobra;
    oilOrders = [];
    selector();
    oilLog({stage: "second", bot: "cobra", orders: oilOrders, keys: Object.keys(selector.throttleTimes || {})});
}

function oilEnd() {
    var built = enumStruct(me, "A0ResourceExtractor").filter(oilTarget)
        .filter(function (s) { return s.status === BUILT; }).map(function (s) { return [s.x, s.y]; });
    oilLog({stage: "end", built: built});
    gameOverMessage(true);
}

function eventStartLevel() { queue("oilStart", 1000); }

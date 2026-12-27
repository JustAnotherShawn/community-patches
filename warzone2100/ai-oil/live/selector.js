// A fresh closure keeps the bot's caller-function cooldown table between passes.
function oilFactory___BOT__(group, realFeatures, report) {
    const BASE = startPositions[me], _MY_BASE = BASE;
    const OIL_RES_STAT = "OilResource", __OIL_RES = OIL_RES_STAT;
    const DERRICK_STAT = "A0ResourceExtractor", OIL_THREAT_RADIUS = 7;
    const BASE_STRUCTURES = {derricks: DERRICK_STAT}, FEATURE_STATS = {oils: OIL_RES_STAT};
    const _STRUCTURES = {derrick: DERRICK_STAT};
    const oilGrabberGroup = group, oilBuilders = group, groups = {oilBuilders: group};
    const currently_dead = false;
    let forceDerrickBuildDefense = false;
    // The fixture checks that the real starting trucks are healthy.
    function repairDroid() { return false; }
    function enumFeature(player, type) { return realFeatures(player, type).filter(oilTarget); }
    function orderDroidBuild(droid, order, stat, x, y) {
        return report("__BOT__", droid, order, stat, x, y);
    }
    __FUNCTIONS__
    return __SELECT__;
}

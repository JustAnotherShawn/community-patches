// Adapter for the reporter's map.js. See PeacemakerAI_includes/wzapi.js and timers.js.
const PROP_WHEEL = "wheeled01", PROP_HOVER = "hover01", TERRAIN_WATER = 7, TERRAIN_CLIFF = 8;
const DEBUGEX = false;
var MapTilesFeatures;
function logFile(reason) {
    probeLog("invalid", {reason: reason});
}

function probePaths(trucks) {
    var features = enumFeature(ALL_PLAYERS).filter(function (f) {
        return f.stattype !== OIL_DRUM && f.stattype !== ARTIFACT;
    });
    MapTilesFeatures = loadFeaturesIntoTiles(features, MapTiles);
    trucks.forEach(function (truck) {
        var results = probeGoals.map(function (g) {
            return [false, true].map(function (allow) {
                var result = findShortestPath(truck, g, truck.propulsion, allow);
                return result ? result.distance : null;
            });
        });
        probeLog("paths", {id: truck.id, origin: [truck.x, truck.y], distances: results});
    });
}

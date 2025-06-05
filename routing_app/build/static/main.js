let map = L.map('map').setView([48.7758, 9.1829], 13);  // Default: Stuttgart

L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
    attribution: '&copy; OSM contributors'
}).addTo(map);

let nodeMarkers = {};
let edgeLines = [];
let pathLine = null;

async function calculateRoute() {
    const source = document.getElementById("sourceNode").value;
    const target = document.getElementById("targetNode").value;
    if (!source || !target) {
        alert("Please enter both source and target node IDs.");
        return;
    }

    const res = await fetch(`/route?source=${source}&target=${target}`);
    const data = await res.json();

    if (!data.found) {
        alert("No route found!");
        return;
    }

    // Draw path
    if (pathLine) {
        map.removeLayer(pathLine);
    }

    const latlngs = data.path_nodes.map(n => [n.lat, n.lon]);
    pathLine = L.polyline(latlngs, { color: 'red', weight: 4 }).addTo(map);

    map.fitBounds(pathLine.getBounds());
}

loadGraph();
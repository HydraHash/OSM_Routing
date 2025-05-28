const map = L.map('map').setView([48.7758, 9.1829], 13); // Stuttgart as default center

L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
  maxZoom: 19
}).addTo(map);

// Load graph
fetch('/graph')
  .then(res => res.json())
  .then(data => {
    const nodeMap = {};
    data.nodes.forEach(n => {
      nodeMap[n.id] = L.circleMarker([n.lat, n.lon], {radius: 2}).addTo(map);
    });
    data.edges.forEach(e => {
      const s = data.nodes.find(n => n.id === e.source);
      const t = data.nodes.find(n => n.id === e.target);
      if (s && t) {
        L.polyline([[s.lat, s.lon], [t.lat, t.lon]], {color: '#999'}).addTo(map);
      }
    });
  });

// Sample route request
const source = 1, target = 50;
fetch(`/route?source=${source}&target=${target}`)
  .then(res => res.json())
  .then(data => {
    if (!data.found) return;
    const path = data.path_nodes.map(n => [n.lat, n.lon]);
    L.polyline(path, {color: 'red', weight: 5}).addTo(map);
  });

#include <iostream>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <queue>
#include <string>
#include <cmath>
#include <random>
#include <algorithm>
#include <map>

using namespace std;

using Graph = vector<vector<pair<int, double>>>;

struct Node {
    int id;
    double latitude;
    double longitude;
};

struct Edge {
    int source_id;
    int target_id;
    double distance;
};

int num_nodes = 0;
int num_edges = 0;

uint64_t computeZOrder(double lat, double lon) {
    auto scale = [](double x) -> uint32_t {
        return static_cast<uint32_t>((x + 90.0) * 10000); // lat [-90,90], lon [-180,180]
    };

    uint32_t x = scale(lon);
    uint32_t y = scale(lat);

    auto part1by1 = [](uint32_t n) {
        n = (n | (n << 8)) & 0x00FF00FF;
        n = (n | (n << 4)) & 0x0F0F0F0F;
        n = (n | (n << 2)) & 0x33333333;
        n = (n | (n << 1)) & 0x55555555;
        return n;
    };

    return (static_cast<uint64_t>(part1by1(y)) << 1) | part1by1(x);
}

// Parse sparse-format FMI file
pair<unordered_map<int, Node>, unordered_map<int, vector<pair<int, double>>>> parseFMIFile_sparse(const string& filePath) {
    ifstream file(filePath);
    if (!file.is_open()) {
        cerr << "Failed to open file: " << filePath << endl;
        return {{}, {}};
    }

    unordered_map<int, Node> nodeMap;
    unordered_map<int, vector<pair<int, double>>> sparseAdjList;
    string line;

    while (getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        num_nodes = stoi(line);
        break;
    }

    while (getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        num_edges = stoi(line);
        break;
    }

    int nodes_read = 0;
    while (nodes_read < num_nodes && getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        istringstream iss(line);
        Node n;
        iss >> n.id >> n.latitude >> n.longitude;
        nodeMap[n.id] = n;
        nodes_read++;
    }

    int edges_read = 0;
    while (edges_read < num_edges && getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        istringstream iss(line);
        int source_id, target_id;
        double distance;
        iss >> source_id >> target_id >> distance;
        sparseAdjList[source_id].emplace_back(target_id, distance);
        edges_read++;
    }

    file.close();
    return {nodeMap, sparseAdjList};
}

// Renumber using spatial clustering and BFS
unordered_map<int, int> renumberSpatialThenBFS(const unordered_map<int, Node>& nodeMap,
                                               const unordered_map<int, vector<pair<int, double>>>& sparseAdjList) {
    vector<pair<uint64_t, int>> zOrderList;
    for (const auto& [id, node] : nodeMap)
        zOrderList.emplace_back(computeZOrder(node.latitude, node.longitude), id);

    sort(zOrderList.begin(), zOrderList.end());

    const size_t clusterSize = 1000;
    unordered_map<int, int> newIDs;
    unordered_map<int, bool> visited;
    int newId = 0;

    for (size_t i = 0; i < zOrderList.size(); i += clusterSize) {
        size_t end = min(i + clusterSize, zOrderList.size());
        queue<int> q;

        for (size_t j = i; j < end; ++j) {
            int id = zOrderList[j].second;
            if (!visited[id]) {
                q.push(id);
                visited[id] = true;
                while (!q.empty()) {
                    int u = q.front(); q.pop();
                    newIDs[u] = newId++;

                    if (newId % 10000 == 0)
                        cout << "Z-Order + BFS Renumbering: processed " << newId << " nodes" << endl;

                    for (auto [v, _] : sparseAdjList.at(u)) {
                        if (!visited[v] && sparseAdjList.count(v)) {
                            visited[v] = true;
                            q.push(v);
                        }
                    }
                }
            }
        }
    }
    return newIDs;
}

// Convert to dense Graph vector structure
Graph buildDenseGraph(const unordered_map<int, vector<pair<int, double>>>& sparseAdjList,
                      const unordered_map<int, int>& idMap) {
    int newSize = idMap.size();
    Graph denseGraph(newSize);

    for (const auto& [oldU, neighbors] : sparseAdjList) {
        if (!idMap.count(oldU)) continue;
        int newU = idMap.at(oldU);
        for (auto [v, dist] : neighbors) {
            if (!idMap.count(v)) continue;
            int newV = idMap.at(v);
            denseGraph[newU].emplace_back(newV, dist);
        }
    }

    return denseGraph;
}

// Optional: Update nodeMap with new IDs
unordered_map<int, Node> rebuildNodeMap(const unordered_map<int, int>& idMap,
                                        const unordered_map<int, Node>& oldMap) {
    unordered_map<int, Node> newMap;
    for (const auto& [oldId, newId] : idMap) {
        const Node& n = oldMap.at(oldId);
        newMap[newId] = Node{newId, n.latitude, n.longitude};
    }
    return newMap;
}

void writeFMIFile(const string& outputPath, const unordered_map<int, Node>& nodeMap, const Graph& adjList) {
    ofstream out(outputPath);
    if (!out.is_open()) {
        cerr << "Failed to open output file: " << outputPath << endl;
        return;
    }

    // Write header
    out << "# Renumbered FMI file\n";
    out << nodeMap.size() << "\n";

    size_t edgeCount = 0;
    for (const auto& neighbors : adjList)
        edgeCount += neighbors.size();
    out << edgeCount << "\n";

    // Write nodes in order of new ID
    for (size_t i = 0; i < adjList.size(); ++i) {
        if (nodeMap.count(i)) {
            const Node& node = nodeMap.at(i);
            out << node.id << " " << node.latitude << " " << node.longitude << "\n";
        } else {
            cerr << "Warning: Missing node " << i << " in nodeMap!\n";
        }
    }

    // Write edges
    for (int u = 0; u < adjList.size(); ++u) {
        for (const auto& [v, dist] : adjList[u]) {
            out << u << " " << v << " " << dist << "\n";
        }
    }

    out.close();
    cout << "Wrote renumbered graph to " << outputPath << endl;
}


void writeGeoJSONNodes(const unordered_map<int, Node>& nodes, const string& outputPath) {
    ofstream geojson_out(outputPath);
    if (!geojson_out.is_open()) {
        cerr << "Failed to open GeoJSON output file: " << outputPath << endl;
        return;
    }

    geojson_out << "{\n";
    geojson_out << R"(  "type": "FeatureCollection",)" << "\n";
    geojson_out << R"(  "features": [)" << "\n";

    bool first = true;
    for (const auto& [id, node] : nodes) {
        if (!first) geojson_out << ",\n";
        first = false;

        geojson_out << "    { \"type\": \"Feature\", \"geometry\": { \"type\": \"Point\", \"coordinates\": ["
                    << node.longitude << ", " << node.latitude << "] }, "
                    << "\"properties\": { \"id\": " << node.id << " } }";
    }

    geojson_out << "\n  ]\n";
    geojson_out << "}\n";
    geojson_out.close();

    cout << "Exported " << nodes.size() << " nodes to " << outputPath << endl;
}


// MAIN: Run everything
int main() {
    string fmiInput = "subgraph_caribbean.fmi";
    string fmiOutput = "renumbered_caribbean.fmi";

    // Step 1: Load sparse data
    auto [nodeMap, sparseAdjList] = parseFMIFile_sparse(fmiInput);

    // Step 2: Renumber
    auto idMap = renumberSpatialThenBFS(nodeMap, sparseAdjList);
    auto newNodeMap = rebuildNodeMap(idMap, nodeMap);
    auto denseGraph = buildDenseGraph(sparseAdjList, idMap);

    cout << "Dense graph has " << denseGraph.size() << " nodes\n";

    writeFMIFile(fmiOutput, newNodeMap, denseGraph);

    writeGeoJSONNodes(newNodeMap, "renumbered_carribean.json");

    // Now denseGraph and newNodeMap are ready for use
    // You can plug them into TNR computation etc.

    return 0;
}

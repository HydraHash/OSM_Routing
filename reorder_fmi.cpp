#include <iostream>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <queue>
#include <string>
#include <cmath>
#include <random>
#include <algorithm>
#include <map>

using namespace std;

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


pair<unordered_map<int, Node>, vector<vector<pair<int, double>>>> parseFMIFile(const string& filePath){
    ifstream file(filePath);
    if (!file.is_open()){
        cerr << "Failed to open File: " << filePath << endl;
        return {{}, {}};
    }

    unordered_map<int, Node> nodeMap;
    vector<vector<pair<int, double>>> adjList;
    string line;

    while (getline(file, line)){
        if (line.empty() || line[0] == '#') continue;
        num_nodes = stoi(line);
        break;
    }

    while (getline(file, line)){
        if (line.empty() || line[0] == '#') continue;
        num_edges = stoi(line);
        break;
    }

    adjList.resize(num_nodes + 1); // assuming node IDs are 0..num_nodes-1 or 1..num_nodes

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

        adjList[source_id].emplace_back(target_id, distance);

        edges_read++;
    }
    file.close();
    return {nodeMap, adjList};
}


// Z-order (Morton) encoding
uint64_t computeZOrder(double lat, double lon) {
    auto scale = [](double x) -> uint32_t {
        return static_cast<uint32_t>((x + 90.0) * 10000); // map lat [-90,90], lon [-180,180]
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

// BFS renumbering from a random start node
unordered_map<int, int> renumberWithBFS(const unordered_map<int, Node>& nodeMap,
                                        const vector<vector<pair<int, double>>>& adjList) {
    unordered_map<int, bool> visited;
    unordered_map<int, int> newIDs;
    queue<int> q;

    // random start
    vector<int> ids;
    for (const auto& [id, _] : nodeMap) ids.push_back(id);
    random_device rd;
    mt19937 gen(rd());
    uniform_int_distribution<> dis(0, ids.size() - 1);
    int start = ids[dis(gen)];

    q.push(start);
    visited[start] = true;

    int newId = 0;
    while (!q.empty()) {
        int u = q.front(); q.pop();
        newIDs[u] = newId++;

        if (newId % 10000 == 0)
            cout << "BFS Renumbering: processed " << newId << " nodes" << endl;

        for (auto [v, _] : adjList[u]) {
            if (!visited[v]) {
                visited[v] = true;
                q.push(v);
            }
        }
    }
    return newIDs;
}

unordered_map<int, int> renumberSpatialThenBFS(const unordered_map<int, Node>& nodeMap,
                                               const vector<vector<pair<int, double>>>& adjList) {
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

                    for (auto [v, _] : adjList[u]) {
                        if (!visited[v]) {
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


// Apply renumbering and write to new FMI file
void writeRenumberedFMI(const string& outputPath,
                        const unordered_map<int, int>& idMap,
                        const unordered_map<int, Node>& nodeMap,
                        const vector<vector<pair<int, double>>>& adjList) {
    ofstream out(outputPath);
    if (!out.is_open()) {
        cerr << "Failed to open output file: " << outputPath << endl;
        return;
    }

    out << "# Renumbered FMI\n";
    out << nodeMap.size() << "\n";

    size_t edgeCount = 0;
    for (const auto& neighbors : adjList)
        edgeCount += neighbors.size();
    out << edgeCount << "\n";

    // Write nodes in new ID order
    map<int, Node> newNodes;
    for (const auto& [oldId, node] : nodeMap) {
        auto it = idMap.find(oldId);
        if (it == idMap.end()) continue;  // Skip unvisited/renumbered nodes

        int newId = it->second;
        newNodes[newId] = Node{newId, node.latitude, node.longitude};
    }

    for (const auto& [newId, node] : newNodes)
        out << newId << " " << node.latitude << " " << node.longitude << "\n";

    // Write edges
    for (size_t oldU = 0; oldU < adjList.size(); ++oldU) {
        if (idMap.find(static_cast<int>(oldU)) == idMap.end()) continue;

        int newU = idMap.at(static_cast<int>(oldU));
        for (const auto& [v, dist] : adjList[oldU]) {
            if (idMap.find(v) != idMap.end()) {
                int newV = idMap.at(v);
                out << newU << " " << newV << " " << dist << "\n";
            }
        }
    }

    out.close();
}


int main(){
    auto [nodeMap, adjList] = parseFMIFile("graph_output_fixed.fmi");

    // Choose one renumbering method
    //unordered_map<int, int> idMap = renumberWithBFS(nodeMap, adjList);
    // or
    auto idMap = renumberSpatialThenBFS(nodeMap, adjList);

    writeRenumberedFMI("renumbered_z.fmi", idMap, nodeMap, adjList);
}
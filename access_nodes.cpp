#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <queue>
#include <limits>
#include <utility>
#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <unordered_set>
#include <omp.h>
#include <mutex>

using namespace std;

using Graph = vector<vector<pair<int, double>>>;

struct Node {
    int id;
    double latitude;
    double longitude;
};

struct hash_pair{
    size_t operator()(const pair<int, int>& p) const {
        auto h1 = hash<int>{}(p.first);
        auto h2 = hash<int>{}(p.second);
        return h1 ^ (h2 << 1); // or use boost::hash_combine
    }
};

int num_nodes = 0;
int num_edges = 0;
mutex io_mutex;
unordered_map<pair<int, int>, vector<int>, hash_pair> transitGrid;


pair<unordered_map<int, Node>, Graph> parseFMIFile(const string& filePath) {
    ifstream file(filePath);
    if (!file.is_open()) {
        cerr << "Failed to open File: " << filePath << endl;
        return {{}, {}};
    }

    unordered_map<int, Node> nodeMap;
    Graph adjList;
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

    adjList.resize(num_nodes);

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


unordered_set<int> loadTransitNodes(const string& filename) {
    unordered_set<int> transit_nodes;
    ifstream file(filename);
    if (!file.is_open()) {
        cerr << "Failed to open transit node file: " << filename << endl;
        return {};
    }
    int id;
    while (file >> id) {
        transit_nodes.emplace(id);
    }
    file.close();
    return transit_nodes;
}


pair<int, int> getCell(double lat, double lon, double cellSize = 2.0){
    int latIdx = static_cast<int>(lat/cellSize);
    int lonIdx = static_cast<int>(lon/cellSize);
    return {latIdx, lonIdx};
}


Graph reverseGraph(const Graph& graph) {
    int n = graph.size();
    Graph rev(n);
    for (int u = 0; u < n; ++u) {
        for (auto [v, w] : graph[u]) {
            rev[v].emplace_back(u, w);
        }
    }
    return rev;
}


int getSeedFromCell(const pair<int, int>& cell,
                    const unordered_map<int, Node>& nodeMap,
                    const unordered_map<pair<int,int>, vector<int>, hash_pair>& cellToNodes){
    const auto& nodes = cellToNodes.at(cell);
    if (nodes.empty()){return -1;}

    //Compute geographic centroid
    double latSum = 0.0, lonSum = 0.0;
    for (int id : nodes){
        const Node& n = nodeMap.at(id);
        latSum += n.latitude;
        lonSum += n.longitude;
    }
    double centerLat = latSum / nodes.size();
    double centerLon = lonSum / nodes.size();

    //Compute nearest Node
    int bestNode = -1;
    double bestDist = numeric_limits<double>::infinity();
    for (int id : nodes){
        const Node& n = nodeMap.at(id);
        double dLat = n.latitude - centerLat;           //TODO: change square distance to haversine distance
        double dLon = n.longitude - centerLon;
        double dist = dLat*dLat + dLon*dLon;
        if (dist < bestDist){
            bestNode = id;
            bestDist = dist;
        }
    }
    return bestNode;
}


unordered_map<int, vector<int>> dijkstraCollectPaths(int source, const Graph& graph, const unordered_set<int>& targets){
    unordered_map<int, vector<int>> paths;
    if (targets.empty()) return paths;

    int n = graph.size();
    vector<double> dist(n, numeric_limits<double>::infinity());
    vector<int> prev(n, -1);
    vector<bool> visited(n, false);

    // Min-heap priority queue: (distance, node)
    priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;
    dist[source] = 0.0;
    pq.emplace(0.0, source);

    // Track remaining targets
    unordered_set<int> remaining = targets;

    while (!pq.empty() && !remaining.empty()) {
        auto [d, u] = pq.top();
        pq.pop();

        if (visited[u]) continue;
        visited[u] = true;

        // If this node is a target, reconstruct its path
        if (remaining.count(u)) {
            remaining.erase(u);

            // Reconstruct path from source → u
            vector<int> path;
            for (int curr = u; curr != -1; curr = prev[curr]) {
                path.push_back(curr);
            }
            reverse(path.begin(), path.end());
            paths[u] = std::move(path);

            // If all targets reached → stop early
            if (remaining.empty()) break;
        }

        // Standard Dijkstra relaxation
        for (const auto& [v, w] : graph[u]) {
            double nd = d + w;
            if (nd < dist[v]) {
                dist[v] = nd;
                prev[v] = u;
                pq.emplace(nd, v);
            }
        }
    }
    return paths;
}


unordered_map<pair<int, int>, vector<int>, hash_pair> accessNodesPerCell(const Graph& graph, const unordered_map<int, Node>& nodeMap, double cellSize){
    unordered_map<pair<int, int>, vector<int>, hash_pair> cellToNodes;
    unordered_map<pair<int, int>, vector<int>, hash_pair> cellAccessNodes;

    for (const auto& [id, node] : nodeMap) {
        auto cell = getCell(node.latitude, node.longitude);
        cellToNodes[cell].push_back(id);
    }

    for (const auto& [cell, _] : cellToNodes){
        int seed = getSeedFromCell(cell, nodeMap, cellToNodes);
        if (seed < 0){
            cellToNodes.erase(cell);
            continue;
        }
        const auto& nodesInCell = cellToNodes.at(cell);
        unordered_set<int> inBoundaryNodes = getInnerBoundaryNodes(nodesInCell, nodeMap, cell, cellSize);
        unordered_set<int> outBoundaryNodes = getOuterBoundaryNodes(cell, cellToNodes, nodeMap);
        auto paths = dijkstraCollectPaths(seed, graph, outBoundaryNodes);

        vector<int> currentAccessNodes;
        for (const auto& [target, path] : paths) {
            for (int p : path){
                if (inBoundaryNodes.find(p) != inBoundaryNodes.end()){
                    currentAccessNodes.emplace_back(p);
                }
            }
        }
        cellAccessNodes.emplace(cell, currentAccessNodes);
        currentAccessNodes.clear();
    }
    return cellAccessNodes;
}


double bidirectionalDijkstra_distance(const Graph& graph, const Graph& reverseGraph, int source, int target, vector<double>& dist_fwd, vector<double>& dist_bwd, vector<bool>& visited_fwd, vector<bool>& visited_bwd) {
    int n = graph.size();
    fill(dist_fwd.begin(), dist_fwd.end(), numeric_limits<double>::infinity());
    fill(dist_bwd.begin(), dist_bwd.end(), numeric_limits<double>::infinity());
    fill(visited_fwd.begin(), visited_fwd.end(), false);
    fill(visited_bwd.begin(), visited_bwd.end(), false);

    using PQElem = pair<double, int>;
    priority_queue<PQElem, vector<PQElem>, greater<>> pq_fwd, pq_bwd;

    dist_fwd[source] = 0.0;
    dist_bwd[target] = 0.0;
    pq_fwd.emplace(0.0, source);
    pq_bwd.emplace(0.0, target);

    double mu = numeric_limits<double>::infinity();

    while (!pq_fwd.empty() || !pq_bwd.empty()) {
        // Forward step
        if (!pq_fwd.empty()) {
            auto [du, u] = pq_fwd.top(); pq_fwd.pop();
            if (du > dist_fwd[u]) continue;
            visited_fwd[u] = true;

            if (visited_bwd[u]) {
                mu = min(mu, dist_fwd[u] + dist_bwd[u]);
            }

            for (auto [v, w] : graph[u]) {
                if (dist_fwd[u] + w < dist_fwd[v]) {
                    dist_fwd[v] = dist_fwd[u] + w;
                    pq_fwd.emplace(dist_fwd[v], v);
                }
            }
        }

        // Backward step
        if (!pq_bwd.empty()) {
            auto [du, u] = pq_bwd.top(); pq_bwd.pop();
            if (du > dist_bwd[u]) continue;
            visited_bwd[u] = true;

            if (visited_fwd[u]) {
                mu = min(mu, dist_fwd[u] + dist_bwd[u]);
            }

            for (auto [v, w] : reverseGraph[u]) {
                if (dist_bwd[u] + w < dist_bwd[v]) {
                    dist_bwd[v] = dist_bwd[u] + w;
                    pq_bwd.emplace(dist_bwd[v], v);
                }
            }
        }

        double fwd_min = pq_fwd.empty() ? numeric_limits<double>::infinity() : pq_fwd.top().first;
        double bwd_min = pq_bwd.empty() ? numeric_limits<double>::infinity() : pq_bwd.top().first;

        if (fwd_min + bwd_min >= mu) {
            break;
        }
    }

    return mu < numeric_limits<double>::infinity() ? mu : -1.0; // -1.0 signals unreachable
}


vector<pair<int, double>> unidirectionalDijkstra(const Graph& graph, int source, const unordered_set<int>& targets, int k) {
    int n = graph.size();
    vector<double> dist(n, numeric_limits<double>::infinity());
    dist[source] = 0.0;
    priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;
    pq.emplace(0.0, source);
    unordered_set<int> visited;
    vector<pair<int, double>> result;

    while (!pq.empty() && result.size() < k) {
        auto [du, u] = pq.top(); pq.pop();
        if (visited.count(u)) continue;
        visited.insert(u);
        if (targets.count(u)) result.emplace_back(u, du);
        for (auto [v, w] : graph[u]) {
            if (du + w < dist[v]) {
                dist[v] = du + w;
                pq.emplace(dist[v], v);
            }
        }
    }
    return result;
}


unordered_set<int> getInnerBoundaryNodes(const vector<int>& cellNodes, const unordered_map<int, Node>& nodeMap, const pair<int, int>& cell, double cellSize) {
    // Return nodes in a margin band within the cell
    unordered_set<int> boundary;
    double latMin = cell.first * cellSize;
    double lonMin = cell.second * cellSize;
    double latMax = latMin + cellSize;
    double lonMax = lonMin + cellSize;
    double margin = 0.05 * cellSize;

    for (int nodeId : cellNodes) {
        const Node& node = nodeMap.at(nodeId);
        if (node.latitude - latMin < margin || latMax - node.latitude < margin ||
            node.longitude - lonMin < margin || lonMax - node.longitude < margin) {
            boundary.emplace(nodeId);
        }
    }
    return boundary;
}


unordered_set<int> getOuterBoundaryNodes(const pair<int, int>& cell, const unordered_map<pair<int, int>, vector<int>, hash_pair>& cellToNodes, const unordered_map<int, Node>& nodeMap) {
    unordered_set<int> outerNodes;
    for (int di = -2; di <= 2; ++di) {
        for (int dj = -2; dj <= 2; ++dj) {
            if (abs(di) <= 1 && abs(dj) <= 1) continue;  // skip inner 3×3 neighborhood
            pair<int, int> neighborCell = {cell.first + di, cell.second + dj};
            if (cellToNodes.count(neighborCell)) {
                const auto& nodes = cellToNodes.at(neighborCell);
                outerNodes.emplace(outerNodes.end(), nodes.begin(), nodes.end());
            }
        }
    }
    return outerNodes;
}


/*unordered_map<int, vector<pair<int, double>>> computeAccessNodesPerCell(const Graph& graph, const unordered_map<int, Node>& nodeMap, const unordered_map<pair<int, int>, vector<int>, hash_pair>& cellToNodes,
    double cellSize, const unordered_set<int>& transitNodes) {

    unordered_map<int, vector<pair<int, double>>> accessMap;
    vector<pair<int, int>> cellKeys;
    for (const auto& [cell, _] : cellToNodes) {
        cellKeys.push_back(cell);
    }

    int numCells = cellKeys.size();

    #pragma omp parallel for schedule(dynamic)
    for (int c = 0; c < numCells; ++c) {
        auto cell = cellKeys[c];
        const auto& nodesInCell = cellToNodes.at(cell);
        vector<int> innerBoundary = getInnerBoundaryNodes(nodesInCell, nodeMap, cell, cellSize);
        vector<int> outerBoundary = getOuterBoundaryNodes(cell, cellToNodes, nodeMap);
        unordered_set<int> outerSet(outerBoundary.begin(), outerBoundary.end());

        unordered_set<int> cellAccess;

        for (int src : innerBoundary) {
            int n = graph.size();
            vector<double> dist(n, numeric_limits<double>::infinity());
            vector<int> previous(n, -1);
            dist[src] = 0.0;
            priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;
            pq.emplace(0.0, src);

            while (!pq.empty()) {
                auto [d, u] = pq.top(); pq.pop();
                if (dist[u] < d) continue;
                if (outerSet.count(u)) {
                    int curr = u;
                    while (curr != -1) {
                        if (transitNodes.count(curr)) {
                            cellAccess.insert(curr);
                        }
                        curr = previous[curr];
                    }
                }
                for (auto [v, w] : graph[u]) {
                    if (dist[u] + w < dist[v]) {
                        dist[v] = dist[u] + w;
                        previous[v] = u;
                        pq.emplace(dist[v], v);
                    }
                }
            }
        }

        unordered_map<int, vector<pair<int, double>>> localAccess;

        for (int nodeID : nodesInCell) {
            vector<pair<int, double>> accessList;
            for (int accessID : cellAccess) {
                vector<double> dist(graph.size(), numeric_limits<double>::infinity());
                vector<int> prev(graph.size(), -1);
                dist[nodeID] = 0.0;
                priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;
                pq.emplace(0.0, nodeID);

                while (!pq.empty()) {
                    auto [du, u] = pq.top(); pq.pop();
                    if (u == accessID) break;
                    if (du > dist[u]) continue;
                    for (auto [v, w] : graph[u]) {
                        if (du + w < dist[v]) {
                            dist[v] = du + w;
                            pq.emplace(dist[v], v);
                        }
                    }
                }

                if (dist[accessID] < numeric_limits<double>::infinity()) {
                    accessList.emplace_back(accessID, dist[accessID]);
                }
            }
            localAccess[nodeID] = accessList;
        }

        // Merge into global map
        #pragma omp critical
        {
            for (const auto& [v, list] : localAccess) {
                accessMap[v] = list;
            }
            static int count = 0;
            if (++count % 10 == 0) {
                cout << "Processed " << count << " / " << numCells << " grid cells\n";
            }
        }
    }

    return accessMap;
}*/


unordered_map<int, unordered_map<int, double>> computeTransitNodeDistances(const Graph& graph, const Graph& reverseGraph, const vector<int>& transitNodes) {
    int n = graph.size();
    unordered_map<int, unordered_map<int, double>> result;

    #pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < transitNodes.size(); ++i) {
        int source = transitNodes[i];
        vector<double> dist_fwd(n), dist_bwd(n);
        vector<bool> visited_fwd(n), visited_bwd(n);

        unordered_map<int, double> localDistances;

        for (int j = 0; j < transitNodes.size(); ++j) {
            int target = transitNodes[j];
            double d = (source == target) ? 0.0 :
                bidirectionalDijkstra_distance(graph, reverseGraph, source, target, dist_fwd, dist_bwd, visited_fwd, visited_bwd);
            localDistances[target] = d;
        }

        #pragma omp critical
        {
            result[source] = std::move(localDistances);
            static int completed = 0;
            if (++completed % 100 == 0) {
                cout << "Computed distances for " << completed << " / " << transitNodes.size() << " transit nodes\n";
            }
        }
    }

    return result;
}


void saveAccessNodeTableBinary(const unordered_map<int, vector<pair<int, double>>>& accessMap, const string& filename) {
    ofstream out(filename, ios::binary);
    if (!out) {
        cerr << "Error opening file for writing: " << filename << endl;
        return;
    }

    uint32_t mapSize = accessMap.size();
    out.write(reinterpret_cast<char*>(&mapSize), sizeof(mapSize));

    for (const auto& [node, accessList] : accessMap) {
        out.write(reinterpret_cast<const char*>(&node), sizeof(node));

        uint32_t accessCount = accessList.size();
        out.write(reinterpret_cast<char*>(&accessCount), sizeof(accessCount));

        for (const auto& [a, d] : accessList) {
            out.write(reinterpret_cast<const char*>(&a), sizeof(a));
            out.write(reinterpret_cast<const char*>(&d), sizeof(d));
        }
    }
    out.close();
}


void saveTransitDistanceTableBinary(const unordered_map<int, unordered_map<int, double>>& Tdist, const string& filename) {
    ofstream out(filename, ios::binary);
    if (!out) {
        cerr << "Error opening file for writing: " << filename << endl;
        return;
    }

    uint32_t totalPairs = 0;
    for (const auto& [src, row] : Tdist) {
        totalPairs += row.size();
    }

    out.write(reinterpret_cast<char*>(&totalPairs), sizeof(totalPairs));

    for (const auto& [src, row] : Tdist) {
        for (const auto& [tgt, dist] : row) {
            out.write(reinterpret_cast<const char*>(&src), sizeof(src));
            out.write(reinterpret_cast<const char*>(&tgt), sizeof(tgt));
            out.write(reinterpret_cast<const char*>(&dist), sizeof(dist));
        }
    }

    out.close();
}


int main(int argc, char* argv[]) {
    if (argc < 5) {
        cerr << "Usage: " << argv[0] << " <graph_file> <transitfile> <access_output> <tt_output>" << endl;
        return 1;
    }

    string graphFile = argv[1];
    string transitFile = argv[2];
    string accessOut = argv[3];
    string tdistOut = argv[4];

    double cellSize = 2.0;

    auto [nodeMap, graph] = parseFMIFile(graphFile);
    cout << "Finished parsing FMI File." << &endl;
    auto reverse = reverseGraph(graph);
    cout << "Finished reversing Graph File." << &endl;

    unordered_set<int> allTransitNodes = loadTransitNodes(transitFile);
    cout << "Finished loading Transit Nodes. Starting with computation of Access Nodes." << &endl;
    //auto accessMap = computeAccessNodesPerCell(graph, nodeMap, cellToNodes, 2.0, allTransitNodes);

    cout << "Finished computing access nodes. Starting computation of Transit Distances." << &endl;
    vector<int> transitNodes(allTransitNodes.begin(), allTransitNodes.end());
    auto Tdist = computeTransitNodeDistances(graph, reverse, transitNodes);

    cout << "Finished computing Transit distances. Starting Output." << &endl;
    //saveAccessNodeTableBinary(accessMap, accessOut);
    //saveTransitDistanceTableBinary(Tdist, tdistOut);

    cout << "Finished computing access nodes and T x T distances." << endl;
    return 0;
}
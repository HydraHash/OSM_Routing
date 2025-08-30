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


pair<int, int> getCell(double lat, double lon, double cellSize){
    int latIdx = static_cast<int>(lat/cellSize);
    int lonIdx = static_cast<int>(lon/cellSize);
    return {latIdx, lonIdx};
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


unordered_set<int> getInnerBoundaryNodes(const vector<int>& cellNodes, const unordered_map<int, Node>& nodeMap, const pair<int, int>& cell, double cellSize, const Graph& graph) {
    // Return nodes in a margin band within the cell
    unordered_set<int> boundary;
    double latMin = cell.first * cellSize;
    double lonMin = cell.second * cellSize;
    double latMax = latMin + cellSize;
    double lonMax = lonMin + cellSize;
    double eps = 1e-12;
    double margin = 0.2 * cellSize + eps;

    for (int nodeId : cellNodes) {
        const Node& node = nodeMap.at(nodeId);
        const auto& connectedNodesList = graph.at(nodeId);

        if (node.latitude - latMin <= margin || latMax - node.latitude <= margin ||
            node.longitude - lonMin <= margin || lonMax - node.longitude <= margin) {
            boundary.emplace(nodeId);
            //bool outside = false;
            //Check if nodeId has at least one neighbor outside its own cell
            /*for (const auto& [neighbor, dist] : connectedNodesList){
                auto idN = nodeMap.find(neighbor);
                if (idN == nodeMap.end()) continue;
                auto nCell = getCell(idN->second.latitude, idN->second.longitude, cellSize);
                if (nCell != cell){outside = true; break;}
            }
            if (outside) boundary.emplace(nodeId);*/
        }
    }
    return boundary;
}


unordered_set<int> getOuterBoundaryNodes(const pair<int, int>& cell, const unordered_map<pair<int, int>, vector<int>, hash_pair>& cellToNodes, 
                                         const unordered_map<int, Node>& nodeMap, double cellSize) {
    unordered_set<int> outerNodes;
    double eps = 1e-12;
    double margin = 0.2 * cellSize + eps;

    for (int di = -2; di <= 2; ++di) {
        for (int dj = -2; dj <= 2; ++dj) {
            if (abs(di) <= 1 && abs(dj) <= 1) continue;  // skip inner 3×3 neighborhood
            pair<int, int> neighborCell = {cell.first + di, cell.second + dj};
            auto it = cellToNodes.find(neighborCell);
            if (it == cellToNodes.end()) continue;
            double nLatMin = neighborCell.first * cellSize;
            double nLonMin = neighborCell.second * cellSize;
            double nLatMax = nLatMin + cellSize;
            double nLonMax = nLonMin + cellSize;

            // For each candidate node, check if it is near the side facing the center cell
            for (int nodeId : it->second) {
                const Node& node = nodeMap.at(nodeId);
                bool nearFacingSide = false;

                // if neighbor is above center (di = +2), nodes near its bottom side (toward center)
                if (di > 0 && abs(di) == 2) {
                    if ((node.latitude - nLatMin) <= margin || (nLatMax - node.latitude) <= margin) {
                        nearFacingSide = true;
                    }
                }
                // if neighbor is below center (di = -2)
                if (di < 0 && abs(di) == 2) {
                    if ((node.latitude - nLatMin) <= margin || (nLatMax - node.latitude) <= margin) {
                        nearFacingSide = true;
                    }
                }
                // horizontal facing checks (dj)
                if (dj > 0 && abs(dj) == 2) {
                    if ((node.longitude - nLonMin) <= margin || (nLonMax - node.longitude) <= margin) {
                        nearFacingSide = true;
                    }
                }
                if (dj < 0 && abs(dj) == 2) {
                    if ((node.longitude - nLonMin) <= margin || (nLonMax - node.longitude) <= margin) {
                        nearFacingSide = true;
                    }
                }
                if (nearFacingSide) outerNodes.insert(nodeId);
            }
        }
    }
    return outerNodes;
}


unordered_map<pair<int, int>, vector<int>, hash_pair> computeCellToNodes(const unordered_map<int, Node>& nodeMap, double cellSize){
    unordered_map<pair<int, int>, vector<int>, hash_pair> cellToNodes;
    for (const auto& [id, node] : nodeMap) {
        auto cell = getCell(node.latitude, node.longitude, cellSize);
        cellToNodes[cell].push_back(id);
    }
    return cellToNodes;
}


unordered_map<pair<int, int>, vector<int>, hash_pair> accessNodesPerCell(const Graph& graph, const unordered_map<int, Node>& nodeMap, 
            double cellSize, unordered_map<pair<int, int>, vector<int>, hash_pair> cellToNodes){
    unordered_map<pair<int, int>, vector<int>, hash_pair> cellAccessNodes;

    //Create vector of cells for openMP parallelizatino
    vector<pair<pair<int,int>, vector<int>>> cellList;
    cellList.reserve(cellAccessNodes.size());
    for (const auto &kv : cellToNodes){
        cellList.emplace_back(kv.first, kv.second);
    }

    #pragma omp parallel for schedule(dynamic)
    for(int i=0; i<(int)cellList.size(); ++i){
        const auto cell = cellList[i].first;
        const auto nodesInCell = cellList[i].second;

        int seed = getSeedFromCell(cell, nodeMap, cellToNodes);
        if (seed < 0){
            continue;
        }
        const auto& nodesInCell = cellToNodes.at(cell);
        unordered_set<int> inBoundaryNodes = getInnerBoundaryNodes(nodesInCell, nodeMap, cell, cellSize, graph);
        unordered_set<int> outBoundaryNodes = getOuterBoundaryNodes(cell, cellToNodes, nodeMap, cellSize);
        auto paths = dijkstraCollectPaths(seed, graph, outBoundaryNodes);

        unordered_set<int> currentAccessNodes;
        for (const auto& [target, path] : paths) {
            for (int p : path){
                if (inBoundaryNodes.find(p) != inBoundaryNodes.end()){
                    currentAccessNodes.emplace(p);
                }
            }
        }
        /*if (currentAccessNodes.size() < 3){
            cout << "[DEBUG] Cell (" << cell.first << "," << cell.second << ")"
            << " -> Nodes: " << nodesInCell.size()
            << ", AccessNodes: " << currentAccessNodes.size() << endl;
        }  */
       #pragma omp critical
       {
        cellAccessNodes.emplace(cell, move(currentAccessNodes));
       }  
    }
    return cellAccessNodes;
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


unordered_map<pair<int,int>, unordered_map<int, vector<pair<int,double>>, hash_pair>, hash_pair>distancePerCell(const Graph& graph, const Graph& rGraph,
        const unordered_map<pair<int,int>, vector<int>, hash_pair>& cellToNodes, const unordered_map<pair<int,int>, vector<int>, hash_pair>& cellAccessNodes){
    const int gSize = (int)graph.size();
    
    unordered_map<pair<int,int>, unordered_map<int, vector<pair<int,double>>, hash_pair>, hash_pair> result;

    //Create vector of cells for openMP parallelizatino    
    vector<pair<pair<int,int>, vector<int>>> cellList;
    cellList.reserve(cellToNodes.size());
    for (const auto& kv : cellToNodes){
        cellList.emplace_back(kv.first, kv.second);
    }

    #pragma omp parallel for schedule(dynamic)
    for (int i=0; i < (int)cellList.size(); ++i){
        const auto currentCell = cellList[i].first;
        unordered_set<int> nodesInCell(cellList[i].second.begin(), cellList[i].second.end());
        unordered_map<int, vector<pair<int,double>>> perCellMap;
        auto currentAN = cellAccessNodes.find(currentCell);
        //if no AN for this cell, just place empty map
        if (currentAN == cellAccessNodes.end() || currentAN->second.empty()){
            #pragma omp critical
            {
                result.emplace(currentCell, perCellMap);
            }
            continue;
        }
        const vector<int> accessList = currentAN->second;
        size_t numNodesInCell = nodesInCell.size();

        //For each AN run Dijkstra on revGraph until all Nodes in Cell were found
        for (int a : accessList) {
            // standard Dijkstra arrays
            const double INF = numeric_limits<double>::infinity();
            vector<double> dist(gSize, INF);
            vector<char> visited(gSize, 0);

            using PQE = pair<double,int>;
            priority_queue<PQE, vector<PQE>, greater<PQE>> pq;

            dist[a] = 0.0;
            pq.emplace(0.0, a);

            size_t settled_count = 0;

            while (!pq.empty() && settled_count < numNodesInCell) {
                auto [d,u] = pq.top(); pq.pop();
                if (d != dist[u]) continue;
                if (visited[u]) continue;
                visited[u] = 1;

                // If u is a node in this cell, record dist[u] as distance from u->a in original graph
                if (nodesInCell.find(u) != nodesInCell.end()) {
                    perCellMap[u].emplace_back(a, d);
                    ++settled_count;
                    if (settled_count >= numNodesInCell) break;
                }

                // relax neighbors in revGraph (edges u -> v in revGraph correspond to v -> u in original)
                for (const auto& vw : rGraph[u]) {
                    int v = vw.first;
                    double w = vw.second;
                    double nd = d + w;
                    if (nd < dist[v]) {
                        dist[v] = nd;
                        pq.emplace(nd, v);
                    }
                }
            } // end single-source Dijkstra from access a
        } // end for each access

        #pragma omp critical
        {
            result.emplace(currentCell, move(perCellMap));
        }
    }
    return result;
}


unordered_map<int, unordered_map<int,double>> distanceBetweenCells(const Graph& graph, const unordered_map<pair<int,int>, vector<int>, hash_pair>& cellAccessNodes){
    const int gSize = (int)graph.size();
    unordered_map<int, unordered_map<int,double>> transitDistMap;

    // 1) collect unique access node IDs into a vector (indexable)
    unordered_set<int> accessNodeSet;
    accessNodeSet.reserve(1024);
    for (const auto& kv : cellAccessNodes) {
        for (int nodeId : kv.second) accessNodeSet.insert(nodeId);
    }

    vector<int> accessList;
    accessList.reserve(accessNodeSet.size());
    for (int id : accessNodeSet) accessList.push_back(id);

    const int ANcount = (int)accessList.size();
    if (ANcount == 0) return transitDistMap;

    // 2) prepare fast membership lookup (dense vector) for targets
    vector<char> isTarget(gSize, 0);
    for (int id : accessList) {
        if (id >= 0 && id < gSize) isTarget[id] = 1;
    }

    // 3) per-source result rows (indexed by source index i)
    vector<unordered_map<int,double>> rows;
    rows.resize(ANcount);

    // 4) parallel loop over sources (index-based)
    #pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < ANcount; ++i) {
        int src = accessList[i];

        // Dijkstra local arrays
        const double INF = numeric_limits<double>::infinity();
        vector<double> dist(gSize, INF);
        vector<char> visited(gSize, 0);

        using PQE = pair<double,int>;
        priority_queue<PQE, vector<PQE>, greater<PQE>> pq;

        dist[src] = 0.0;
        pq.emplace(0.0, src);

        int remaining = ANcount;

        while (!pq.empty() && remaining > 0) {
            auto [d,u] = pq.top(); pq.pop();
            if (d != dist[u]) continue;
            if (visited[u]) continue;
            visited[u] = 1;

            if (u >= 0 && u < gSize && isTarget[u]) {
                rows[i].emplace(u, d);
                --remaining;
                if (remaining == 0) break;
            }

            // relax neighbors
            for (const auto& vw : graph[u]) {
                int v = vw.first;
                double w = vw.second;
                double nd = d + w;
                if (nd < dist[v]) {
                    dist[v] = nd;
                    pq.emplace(nd, v);
                }
            }
        } // end Dijkstra for source
    } // end parallel for

    // 5) merge rows into transitDistMap keyed by actual access node ids
    for (int i = 0; i < ANcount; ++i) {
        int src = accessList[i];
        transitDistMap.emplace(src, std::move(rows[i]));
    }
    return transitDistMap;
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


void saveDistancePerCell(
    const unordered_map<pair<int,int>, unordered_map<int, vector<pair<int,double>>, hash_pair>, hash_pair>& distancePerCell,
    const string& filename)
{
    ofstream out(filename, ios::binary);
    if (!out.is_open()) {
        cerr << "saveDistancePerCellBinary: cannot open file '" << filename << "' for writing\n";
        return;
    }

    // Header
    const char magic[4] = {'D','P','C','1'}; // Distance Per Cell v1
    out.write(magic, 4);
    uint32_t version = 1;
    out.write(reinterpret_cast<const char*>(&version), sizeof(version));

    uint32_t numCells = static_cast<uint32_t>(distancePerCell.size());
    out.write(reinterpret_cast<const char*>(&numCells), sizeof(numCells));

    for (const auto& cellEntry : distancePerCell) {
        int32_t cellLat = cellEntry.first.first;
        int32_t cellLon = cellEntry.first.second;
        out.write(reinterpret_cast<const char*>(&cellLat), sizeof(cellLat));
        out.write(reinterpret_cast<const char*>(&cellLon), sizeof(cellLon));

        const auto& nodeMap = cellEntry.second;
        uint32_t nodeCount = static_cast<uint32_t>(nodeMap.size());
        out.write(reinterpret_cast<const char*>(&nodeCount), sizeof(nodeCount));

        for (const auto& nodeEntry : nodeMap) {
            int32_t nodeID = nodeEntry.first;
            out.write(reinterpret_cast<const char*>(&nodeID), sizeof(nodeID));

            const auto& vec = nodeEntry.second;
            uint32_t k = static_cast<uint32_t>(vec.size());
            out.write(reinterpret_cast<const char*>(&k), sizeof(k));

            for (const auto& p : vec) {
                int32_t accessID = static_cast<int32_t>(p.first);
                double dist = p.second;
                out.write(reinterpret_cast<const char*>(&accessID), sizeof(accessID));
                out.write(reinterpret_cast<const char*>(&dist), sizeof(dist));
            }
        }
    }

    out.close();
}


void saveDistanceBetweenCells(
    const unordered_map<int, unordered_map<int,double>>& distanceBetweenCells,
    const string& filename)
{
    ofstream out(filename, ios::binary);
    if (!out.is_open()) {
        cerr << "saveDistanceBetweenCellsBinary: cannot open file '" << filename << "' for writing\n";
        return;
    }

    const char magic[4] = {'D','B','C','1'}; // Dist Between Cells v1
    out.write(magic, 4);
    uint32_t version = 1;
    out.write(reinterpret_cast<const char*>(&version), sizeof(version));

    uint32_t numSources = static_cast<uint32_t>(distanceBetweenCells.size());
    out.write(reinterpret_cast<const char*>(&numSources), sizeof(numSources));

    for (const auto& row : distanceBetweenCells) {
        int32_t src = static_cast<int32_t>(row.first);
        out.write(reinterpret_cast<const char*>(&src), sizeof(src));
        const auto& mapRow = row.second;
        uint32_t rowSize = static_cast<uint32_t>(mapRow.size());
        out.write(reinterpret_cast<const char*>(&rowSize), sizeof(rowSize));
        for (const auto& kv : mapRow) {
            int32_t tgt = static_cast<int32_t>(kv.first);
            double dist = kv.second;
            out.write(reinterpret_cast<const char*>(&tgt), sizeof(tgt));
            out.write(reinterpret_cast<const char*>(&dist), sizeof(dist));
        }
    }

    out.close();
}


int main(int argc, char* argv[]) {
    if (argc < 4) {
        cerr << "Usage: " << argv[0] << " <graph_file> <access_output> <tt_output>" << endl;
        return 1;
    }

    string graphFile = argv[1];
    string accessOut = argv[2];
    string tdistOut = argv[3];

    double cellSize = 3.0;

    auto [nodeMap, graph] = parseFMIFile(graphFile);
    cout << "Finished parsing FMI File. Computing cellToNodes..." << &endl;

    Graph rGraph = reverseGraph(graph);

    auto cellToNodes = computeCellToNodes(nodeMap, cellSize);
    cout << "Finished computing cellToNodes. Starting computation of Access Nodes per Cell." << &endl;

    auto accessMap = accessNodesPerCell(graph, nodeMap, cellSize, cellToNodes);
    // Print the count of keys for each value
    int lowest = 99999;
    int highest = 0;
    int total = 0;
    for (const auto& pair : accessMap) {
        const auto& key_pair = pair.first;
        const auto& value_set = pair.second;
        
        if (value_set.size() < lowest) lowest = value_set.size();
        if (value_set.size() > highest) highest = value_set.size();
        total += value_set.size();
    }
    double avg = total / accessMap.size();
    cout << "Total count of key-value pairs in the map: " << accessMap.size() << endl;
    cout << "Average number of AccessNodes per Cell: " << avg << endl;
    cout << "Highest number of AccessNodes per Cell: " << highest << " and lowest: " << lowest << endl;

    cout << "Finished computing access nodes per Cell. Starting computation of per Cell distances." << &endl;
    auto distancesPerCell = distancePerCell(graph, rGraph, cellToNodes, accessMap);
    
    cout << "Finished computation of Distances per cell. Starting computation of distances between cells." << &endl;
    auto distancesBetweenCells = distanceBetweenCells(graph, accessMap);

    cout << "Finished computation of Distances between cells. Writing binary information." << &endl;
    saveDistancePerCell(distancesPerCell, "perCellDistances");
    saveDistanceBetweenCells(distancesBetweenCells, "betweenCellDistance");

    cout << "Finished." << &endl;

    return 0;
}
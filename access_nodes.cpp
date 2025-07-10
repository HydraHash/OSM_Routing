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

vector<int> loadTransitNodes(const string& filename) {
    vector<int> transit_nodes;
    ifstream file(filename);
    if (!file.is_open()) {
        cerr << "Failed to open transit node file: " << filename << endl;
        return {};
    }
    int id;
    while (file >> id) {
        transit_nodes.push_back(id);
    }
    file.close();
    return transit_nodes;
}

pair<int, int> getCell(double lat, double lon, double cellSize = 2.0){
    int latIdx = static_cast<int>(lat/cellSize);
    int lonIdx = static_cast<int>(lon/cellSize);
    return {latIdx, lonIdx};
}

vector<int> getNearbyTransits(double lat, double lon, int radiusCells = 1){
    vector<int> nearby;
    auto [latIdx, lonIdx] = getCell(lat, lon);

    for (int dLat = -radiusCells; dLat <= radiusCells; ++dLat){
        for (int dLon = -radiusCells; dLon <= radiusCells; ++dLon){
            pair<int, int> cell = {latIdx + dLat, lonIdx + dLon};
            if (transitGrid.count(cell)){
                nearby.insert(nearby.end(), transitGrid[cell].begin(), transitGrid[cell].end());
            }
        }
    }
    return nearby;
}

vector<double> bidirectionalDijkstra(const Graph& graph, const Graph& reverseGraph, int source, const vector<int>& targets) {
    int n = graph.size();
    vector<double> dist_fwd(n, numeric_limits<double>::infinity());
    vector<double> dist_bwd(n, numeric_limits<double>::infinity());
    dist_fwd[source] = 0.0;

    unordered_set<int> targetSet(targets.begin(), targets.end());

    using PQElem = pair<double, int>;
    priority_queue<PQElem, vector<PQElem>, greater<>> pq_fwd, pq_bwd;
    pq_fwd.emplace(0.0, source);

    for (int t : targets) {
        dist_bwd[t] = 0.0;
        pq_bwd.emplace(0.0, t);
    }

    unordered_set<int> visited_fwd, visited_bwd;
    double best = numeric_limits<double>::infinity();

    while (!pq_fwd.empty() || !pq_bwd.empty()) {
        if (!pq_fwd.empty()) {
            auto [d, u] = pq_fwd.top(); pq_fwd.pop();
            if (d > dist_fwd[u]) continue;
            visited_fwd.insert(u);

            for (auto [v, w] : graph[u]) {
                if (dist_fwd[u] + w < dist_fwd[v]) {
                    dist_fwd[v] = dist_fwd[u] + w;
                    pq_fwd.emplace(dist_fwd[v], v);
                }
            }
        }

        if (!pq_bwd.empty()) {
            auto [d, u] = pq_bwd.top(); pq_bwd.pop();
            if (d > dist_bwd[u]) continue;
            visited_bwd.insert(u);

            for (auto [v, w] : reverseGraph[u]) {
                if (dist_bwd[u] + w < dist_bwd[v]) {
                    dist_bwd[v] = dist_bwd[u] + w;
                    pq_bwd.emplace(dist_bwd[v], v);
                }
            }
        }

        for (int v : visited_fwd) {
            if (visited_bwd.count(v)) {
                best = min(best, dist_fwd[v] + dist_bwd[v]);
            }
        }
    }

    vector<double> results(targets.size(), numeric_limits<double>::infinity());
    for (size_t i = 0; i < targets.size(); ++i) {
        int t = targets[i];
        results[i] = dist_fwd[t];
    }
    return results;
}

vector<pair<int, double>> unidirectionalDijkstra(const Graph& graph, int source, const unordered_set<int>& targetSet, int k) {
    int n = graph.size();
    vector<double> dist(n, numeric_limits<double>::infinity());
    dist[source] = 0.0;

    using PQElem = pair<double, int>;
    priority_queue<PQElem, vector<PQElem>, greater<>> pq;
    pq.emplace(0.0, source);

    vector<pair<int, double>> access;
    unordered_set<int> found;

    while (!pq.empty() && found.size() < k) {
        auto [d, u] = pq.top(); pq.pop();
        if (targetSet.count(u) && !found.count(u)) {
            access.emplace_back(u, d);
            found.insert(u);
        }

        for (auto [v, w] : graph[u]) {
            if (dist[u] + w < dist[v]) {
                dist[v] = dist[u] + w;
                pq.emplace(dist[v], v);
            }
        }
    }

    sort(access.begin(), access.end(), [](auto& a, auto& b) { return a.second < b.second; });
    return access;
}

unordered_map<int, vector<pair<int, double>>> computeAccessNodes(const Graph& graph, const unordered_map<int, Node>& nodeMap, int k) {
    int n = graph.size();
    unordered_map<int, vector<pair<int, double>>> access_nodes;
    int node_count = 0;

    #pragma omp parallel for schedule(dynamic)
    for (int v = 0; v < n; ++v) {
        const Node& node = nodeMap.at(v);
        vector<int> localTransits = getNearbyTransits(node.latitude, node.longitude, 4);
        node_count += localTransits.size();
        unordered_set<int> targetSet(localTransits.begin(), localTransits.end());
        if (targetSet.empty()) continue;

        vector<pair<int, double>> topK = unidirectionalDijkstra(graph, v, targetSet, k);

        #pragma omp critical
        {
            access_nodes[v] = topK;
            if (v % 10000 == 0)
                cout << "Processed node " << v << " / " << n << endl;
        }
    }
    node_count = node_count / n;
    cout << "Average Number of Transit Nodes in Grid region: " << node_count << endl;
    return access_nodes;
}

void saveAccessNodesToFile(const unordered_map<int, vector<pair<int, double>>>& accessMap, const string& filename) {
    ofstream out(filename);
    if (!out.is_open()) {
        cerr << "Failed to open access node output file: " << filename << endl;
        return;
    }
    for (const auto& [node, access] : accessMap) {
        out << node;
        for (const auto& [t, d] : access) {
            out << " " << t << ":" << d;
        }
        out << "\n";
    }
    out.close();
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

int main(int argc, char* argv[]) {
    if (argc < 5) {
        cerr << "Usage: " << argv[0] << " <graph_file> <transit_nodes_file> <num_access_nodes> <output_file>" << endl;
        return 1;
    }

    string graphFile = argv[1];
    string transitFile = argv[2];
    int numAccessNodes = stoi(argv[3]);
    string outputFile = argv[4];

    auto [nodeMap, graph] = parseFMIFile(graphFile);
    auto reverse = reverseGraph(graph);
    vector<int> transitNodes = loadTransitNodes(transitFile);
    cout << "Loaded " << transitNodes.size() << " transit nodes.\n";

    for (int t: transitNodes){
        const Node& node = nodeMap[t];
        auto cell = getCell(node.latitude, node.longitude, 5.0);
        transitGrid[cell].push_back(t);
    }

    cout << "Computing top " << numAccessNodes << " access nodes for every graph node \n";
    auto start = chrono::high_resolution_clock::now();
    auto accessMap = computeAccessNodes(graph, nodeMap, numAccessNodes);
    auto end = chrono::high_resolution_clock::now();
    chrono::duration<double> elapsed = end - start;
    cout << "Access node computation complete. Saving to file...\n";

    saveAccessNodesToFile(accessMap, outputFile);
    cout << "Access nodes written to '" << outputFile << "'.\n";
    cout << "computation finised in " << elapsed.count() << endl;

    return 0;
}
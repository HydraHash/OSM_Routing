#include <iostream>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <limits>
#include <queue>
#include <cmath>
#include <chrono>

using namespace std;

using Graph = vector<vector<pair<int, double>>>;
using AccessMap = unordered_map<int, vector<pair<int, double>>>;
using TransitDistMap = unordered_map<int, unordered_map<int, double>>;

struct Node {
    int id;
    double lat;
    double lon;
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
        iss >> n.id >> n.lat >> n.lon;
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


pair<int, int> getCell(double lat, double lon, double cellSize = 2.0) {
    int latIdx = static_cast<int>(lat / cellSize);
    int lonIdx = static_cast<int>(lon / cellSize);
    return {latIdx, lonIdx};
}


int gridDistance(pair<int, int> a, pair<int, int> b) {
    return max(abs(a.first - b.first), abs(a.second - b.second));
}


vector<pair<int, int>> read_tuples_from_file(const string& filename) {
    ifstream file(filename);
    if (!file.is_open()) {
        cerr << "Error: Could not open file '" << filename << "'." << endl;
        return {};
    }

    vector<pair<int, int>> result;
    string line;
    int source, target;
    char comma;

    while (getline(file, line)) {
        istringstream iss(line);
        if (iss >> source >> comma >> target && comma == ',') {
            result.emplace_back(source, target);
        } else {
            cerr << "Warning: Invalid line format in file: " << line << endl;
        }
    }

    file.close();
    return result;
}


AccessMap loadAccessNodeTable(const string& filename) {
    AccessMap accessMap;
    ifstream in(filename);
    string line;
    while (getline(in, line)) {
        istringstream iss(line);
        int node;
        iss >> node;
        vector<pair<int, double>> access;
        string token;
        while (iss >> token) {
            size_t sep = token.find(':');
            int aid = stoi(token.substr(0, sep));
            double dist = stod(token.substr(sep + 1));
            access.emplace_back(aid, dist);
        }
        accessMap[node] = access;
    }
    return accessMap;
}


TransitDistMap loadTransitDistanceTable(const string& filename) {
    TransitDistMap distMap;
    ifstream in(filename);
    int src, tgt;
    double dist;
    while (in >> src >> tgt >> dist) {
        distMap[src][tgt] = dist;
    }
    return distMap;
}


double dijkstra(const Graph& graph, int src, int tgt) {
    int n = graph.size();
    vector<double> dist(n, numeric_limits<double>::infinity());
    priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;

    dist[src] = 0.0;
    pq.emplace(0.0, src);

    while (!pq.empty()) {
        auto [du, u] = pq.top(); pq.pop();
        if (u == tgt) return du;
        if (du > dist[u]) continue;

        for (auto [v, w] : graph[u]) {
            if (du + w < dist[v]) {
                dist[v] = du + w;
                pq.emplace(dist[v], v);
            }
        }
    }
    return -1.0; // unreachable
}


bool dijkstra_early_exit(int source, int target, const vector<vector<pair<int, double>>>& adjList, vector<double>& distances, vector<int>& previous) {
    int n = adjList.size();
    distances.assign(n, numeric_limits<double>::infinity());
    previous.assign(n, -1);

    priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;

    distances[source] = 0.0;
    pq.emplace(0.0, source);

    while (!pq.empty()){
        auto [dist_u, u] = pq.top();
        pq.pop();

        //Stops when the shortest path to target is found
        if (u == target) return true;

        if (dist_u > distances[u]) continue;

        for (const auto& [v, weight] : adjList[u]){
            double newDist = distances[u] + weight;
            if (newDist < distances[v]){
                distances[v] = newDist;
                previous[v] = u;
                pq.emplace(newDist, v);
            }
        }
    }
    return false;
}


double tnrQuery(int source, int target, const Graph& graph, const AccessMap& accessMap, const TransitDistMap& Tdist, int gdist, vector<double> distance, vector<int>previous) {

    if (gdist < 4) {
        return dijkstra_early_exit(source, target, graph, distance, previous);
    }

    const auto& srcAccess = accessMap.at(source);
    const auto& tgtAccess = accessMap.at(target);
    double best = numeric_limits<double>::infinity();

    for (auto [srcTransit, d1] : srcAccess) {
        for (auto [tgtTransit, d3] : tgtAccess) {
            if (Tdist.count(srcTransit) && Tdist.at(srcTransit).count(tgtTransit)) {
                double d2 = Tdist.at(srcTransit).at(tgtTransit);
                best = min(best, d1 + d2 + d3);
            }
        }
    }
    return (best == numeric_limits<double>::infinity()) ? -1.0 : best;
}

double tnrQueryDebug(int source, int target, const unordered_map<int, vector<pair<int, double>>>& accessMap, const unordered_map<int, unordered_map<int, double>>& Tdist, const Graph& graph, const unordered_map<int, Node>& nodeMap, double gridThreshold = 4.0) {
    // Step 1: Check grid distance
    auto cellSrc = getCell(nodeMap.at(source).lat, nodeMap.at(source).lon, gridThreshold);
    auto cellTgt = getCell(nodeMap.at(target).lat, nodeMap.at(target).lon, gridThreshold);
    int dx = abs(cellSrc.first - cellTgt.first);
    int dy = abs(cellSrc.second - cellTgt.second);

    if (dx <= 4 && dy <= 4) {
        cout << "[TNR] Short-range query, falling back to Dijkstra: " << source << " → " << target << "\n";
        vector<double> dist;
        vector<int> prev;
        if (dijkstra_early_exit(source, target, graph, dist, prev))
            return dist[target];
        else
            return -1.0;
    }

    // Step 2: Lookup access nodes
    auto srcIt = accessMap.find(source);
    auto tgtIt = accessMap.find(target);

    if (srcIt == accessMap.end() || tgtIt == accessMap.end()) {
        cout << "[DEBUG] Missing access nodes for source or target\n";
        return -1.0;
    }

    const auto& A = srcIt->second;
    const auto& B = tgtIt->second;

    if (A.empty() || B.empty()) {
        cout << "[DEBUG] No access nodes available for ";
        if (A.empty()) cout << "source ";
        if (B.empty()) cout << "target ";
        cout << "\n";
        return -1.0;
    }

    cout << "[DEBUG] Source: " << source << ", Access nodes:";
    for (const auto& [a, d] : A) cout << " " << a << "(" << d << ")";
    cout << "\n";

    cout << "[DEBUG] Target: " << target << ", Access nodes:";
    for (const auto& [b, d] : B) cout << " " << b << "(" << d << ")";
    cout << "\n";

    double best = numeric_limits<double>::infinity();
    int bestA = -1, bestB = -1;

    for (const auto& [a, da] : A) {
        for (const auto& [b, db] : B) {
            if (Tdist.count(a) && Tdist.at(a).count(b)) {
                double total = da + Tdist.at(a).at(b) + db;
                if (total < best) {
                    best = total;
                    bestA = a;
                    bestB = b;
                }
            } else {
                cout << "[DEBUG] No T-T entry: " << a << " → " << b << "\n";
            }
        }
    }

    if (best == numeric_limits<double>::infinity()) {
        cout << "[DEBUG] No valid access-access path found between any access node pairs.\n";
        cout << "--------------------------------------------------------------------------\n";
        cout << "--------------------------------------------------------------------------\n";
        return -1.0;
    }

    cout << "[DEBUG] Found path via access nodes: " << bestA << " → " << bestB
         << " with cost: " << best << "\n";
    cout << "--------------------------------------------------------------------------\n";
    cout << "--------------------------------------------------------------------------\n";
    return best;
}


int main(int argc, char* argv[]) {
    if (argc < 5) {
        cerr << "Usage: " << argv[0] << " <access_nodes.txt> <transit_distances.txt> <fmi_file> <tuple_file>\n";
        return 1;
    }

    string accessFile = argv[1];
    string tdistFile = argv[2];
    string fmiFile = argv[3];
    string tuplesFile = argv[4];

    vector<double> distances;
    vector<int> previous;
    chrono::microseconds total_duration(0);
    int number = 0;
    int not_found = 0;
    int found = 0;
    cout << "Parsing FMI file" << &endl;
    auto [nodeMap, graph] = parseFMIFile(fmiFile);

    cout << "Loading AccessNodeTable" << &endl;
    auto accessMap = loadAccessNodeTable(accessFile);

    cout << "Loading TransitDistanceTable" << &endl;
    auto Tdist = loadTransitDistanceTable(tdistFile);

    vector<pair<int, int>> tuples = read_tuples_from_file("tuples_caribbean.txt");

    cout << "Starting to compute dijkstras..." << &endl;
    for (const auto& [source, target] : tuples){
        if (number % 10 == 0){
            cout << "Number of already computed dijkstras: " << number << endl;
        }
        const Node& srcNode = nodeMap.at(source);
        const Node& tgtNode = nodeMap.at(target);

        auto cellSrc = getCell(srcNode.lat, srcNode.lon, 2.0);
        auto cellTgt = getCell(tgtNode.lat, tgtNode.lon, 2.0);
        int gdist = gridDistance(cellSrc, cellTgt);

        auto start = chrono::high_resolution_clock::now();
        //double dist = tnrQuery(source, target, graph, accessMap, Tdist, gdist, distances, previous);
        double dist = tnrQueryDebug(source, target, accessMap, Tdist, graph, nodeMap);
        auto stop = chrono::high_resolution_clock::now();
        auto duration = chrono::duration_cast<chrono::microseconds>(stop-start);

        if (dist < 0){
            not_found++;
        } else {
            total_duration += duration;
            found++;
        }
        number++;
        distances.clear();
        previous.clear();
    }
    cout << "Computed in total: " << number << "  Not found: " << not_found << "  found: " << found << &endl;
    cout << "Execution time: " << (total_duration/found).count() << " microseconds" << endl;
    return 0;
}


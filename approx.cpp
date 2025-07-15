#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <queue>
#include <limits>
#include <utility>
#include <iterator>
#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <random>
#include <mutex>
#include <thread>
#include <atomic>
#include <omp.h>

using namespace std;
using Graph = vector<vector<pair<int, double>>>;

struct Node {
    int id;
    double latitude;
    double longitude;
};

int num_nodes = 0;
int num_edges = 0;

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

struct CentralityResult {
    vector<double> centrality;
    CentralityResult(int n) : centrality(n, 0.0) {}
};

void dijkstraWithPathCount(const Graph& graph, int source,
                            vector<double>& dist, vector<int>& path_count,
                            vector<vector<int>>& preds) {
    int n = graph.size();
    dist.assign(n, numeric_limits<double>::infinity());
    path_count.assign(n, 0);
    preds.assign(n, {});
    dist[source] = 0.0;
    path_count[source] = 1;

    using PQElem = pair<double, int>;
    priority_queue<PQElem, vector<PQElem>, greater<>> pq;
    pq.emplace(0.0, source);

    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();
        if (d > dist[u]) continue;

        for (auto [v, weight] : graph[u]) {
            double alt = dist[u] + weight;
            if (alt < dist[v]) {
                dist[v] = alt;
                path_count[v] = path_count[u];
                preds[v] = {u};
                pq.emplace(alt, v);
            } else if (abs(alt - dist[v]) < 1e-9) {
                path_count[v] += path_count[u];
                preds[v].push_back(u);
            }
        }
    }
}

void accumulateDependencies(const vector<vector<int>>& preds, const vector<int>& path_count,
                            const vector<double>& dist, int source, vector<double>& delta) {
    int n = preds.size();
    vector<int> order(n);
    iota(order.begin(), order.end(), 0);
    sort(order.begin(), order.end(), [&](int a, int b) {
        return dist[a] > dist[b];
    });

    for (int w : order) {
        for (int v : preds[w]) {
            double coeff = ((double)path_count[v] / path_count[w]) * (1.0 + delta[w]);
            coeff *= dist[v] / dist[w];  // Linear scaling factor
            delta[v] += coeff;
        }
    }
}

CentralityResult approximateBetweennessCentrality(const Graph& graph, int num_samples) {
    int n = graph.size();
    CentralityResult result(n);

    vector<int> pivots;
    mt19937 rng(random_device{}());
    uniform_int_distribution<> dist(0, n - 1);
    int counter_piv = 0;
    for (int i = 0; i < num_samples; ++i)
        pivots.push_back(dist(rng));

    #pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < num_samples; ++i) {
        int source = pivots[i];
        vector<double> dist;
        vector<int> path_count;
        vector<vector<int>> preds;
        vector<double> delta(n, 0.0);

        dijkstraWithPathCount(graph, source, dist, path_count, preds);
        accumulateDependencies(preds, path_count, dist, source, delta);

        #pragma omp critical
        {
            for (int v = 0; v < n; ++v) {
                if (v != source)
                    result.centrality[v] += delta[v];
            }
            counter_piv++;
            if (counter_piv % 10 == 0){
                cout << "Finished in total " << counter_piv << " pivots from " << num_samples << ", source: " << source << endl;
            }
        }
    }

    for (double& c : result.centrality) c /= num_samples;
    return result;
}

void computeExactBetweennessForNodes(const Graph& graph, const string& inputFile, const string& outputFile, int topK) {
    int n = graph.size();
    vector<int> targetNodes;
    ifstream in(inputFile);
    if (!in.is_open()) {
        cerr << "Failed to open input file: " << inputFile << endl;
        return;
    }

    int id;
    while (in >> id) {
        targetNodes.push_back(id);
    }
    in.close();

    vector<double> centrality(n, 0.0);
    int counter_bc = 0;

    #pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < targetNodes.size(); ++i) {
        int source = targetNodes[i];
        vector<double> dist;
        vector<int> path_count;
        vector<vector<int>> preds;
        vector<double> delta(n, 0.0);

        dijkstraWithPathCount(graph, source, dist, path_count, preds);
        accumulateDependencies(preds, path_count, dist, source, delta);

        #pragma omp critical
        {
            for (int v = 0; v < n; ++v) {
                if (v != source)
                    centrality[v] += delta[v];
            }
            counter_bc++;
            if (counter_bc % 10 == 0){
                cout << "Finished exact betweenness from node " << source << " (" << counter_bc << "/" << targetNodes.size() << ")" << endl;
            }
        }
    }

    // Output top-K nodes by exact betweenness
    vector<pair<int, double>> ranked;
    for (int i = 0; i < n; ++i) {
        if (centrality[i] > 0.0) ranked.emplace_back(i, centrality[i]);
    }
    sort(ranked.begin(), ranked.end(), [](auto& a, auto& b) { return a.second > b.second; });

    ofstream out(outputFile);
    if (!out.is_open()) {
        cerr << "Failed to open output file: " << outputFile << endl;
        return;
    }

    for (int i = 0; i < topK && i < ranked.size(); ++i) {
        out << ranked[i].first << "\n";
    }
    out.close();

    cout << "Top " << topK << " nodes by exact betweenness written to '" << outputFile << "'." << endl;
}


int main(int argc, char* argv[]) {
    if (argc < 5) {
        cerr << "Usage: " << argv[0] << " <graph_file>" << "  num_samples" << "  num_approximation " << "  num_betweenness " << endl;
        return 1;
    }

    auto [nodeMap, graph] = parseFMIFile(argv[1]);
    int num_samples = stoi(argv[2]);
    int num_apporox = stoi(argv[3]);
    int num_betweenness = stoi(argv[4]);

    auto start = chrono::high_resolution_clock::now();
    auto result = approximateBetweennessCentrality(graph, num_samples);
    auto end = chrono::high_resolution_clock::now();
    chrono::duration<double> elapsed = end - start;
    cout << "Betweenness approximation completed in " << elapsed.count() << " seconds.\n";

    vector<pair<int, double>> ranked;
    for (int i = 0; i < result.centrality.size(); ++i)
        ranked.emplace_back(i, result.centrality[i]);
    sort(ranked.begin(), ranked.end(), [](auto& a, auto& b) { return a.second > b.second; });

    ofstream outFile("transit_nodes.txt");
    if (!outFile.is_open()) {
        cerr << "Failed to open output file for writing transit nodes." << endl;
    } else {
        for (int i = 0; i < 10000 && i < ranked.size(); ++i){
            outFile << ranked[i].first << "\n";
        }
        outFile.close();
        cout << "Transit nodes written to 'transit_nodes.txt'.\n";
    }
    computeExactBetweennessForNodes(graph, "transit_nodes.txt", "final_transit_nodes.txt", num_betweenness);

    return 0;
}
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
//#include "crow/app.h"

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

//Sequentally goes through the FMI File Lines and extracts all information
pair<vector<Node>, vector<Edge>> parseFMIFile(const string& filePath){
    ifstream file(filePath);
    if (!file.is_open()){
        cerr << "Failed to open File: " << filePath << endl;
        return {{}, {}};
    }

    vector<Node> nodes;
    vector<Edge> edges;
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


    // Read nodes based on given number
    int nodes_read = 0;
    while (nodes_read < num_nodes && getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        istringstream iss(line);
        Node n;
        iss >> n.id >> n.latitude >> n.longitude;
        nodes.push_back(n);
        nodes_read++;
    }

    // Read edges based on given number
    int edges_read = 0;
    while (edges_read < num_edges && getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        istringstream iss(line);
        Edge e;
        iss >> e.source_id >> e.target_id >> e.distance;
        edges.push_back(e);
        edges_read++;
    }
    file.close();
    return {nodes, edges};
};

//Dijkstra logic with priority_queue
bool dijkstra_early_exit(int source, int target, const vector<vector<pair<int, double>>>& adjList, vector<double>& distances, vector<int>& previous) {
    int n = adjList.size();
    distances.assign(n, numeric_limits<double>::infinity());
    previous.assign(n, -1);

    priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;
    vector<bool> visited(n, false);

    distances[source] = 0.0;
    pq.emplace(0.0, source);

    while (!pq.empty()){
        auto [dist_u, u] = pq.top();
        pq.pop();

        if (visited[u]) continue;

        //Stops when the shortest path to target is found
        if (u == target) return true;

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

//Stores all nodes which are along the shortest path
vector<int> reconstruct_path(int source, int target, const vector<int>& previous){
    vector<int> path;
    for (int at = target; at != -1; at = previous[at]){
        path.push_back(at);
    }
    reverse(path.begin(), path.end());
    if (path[0] == source){
        return path;
    }
    return {};
}

int main(int argc, char* argv[]){
    // Start timing
    auto start = chrono::high_resolution_clock::now();

    if (argc != 4){
        cerr << "Wrong Usage! Necessary: " << argv[0] << " <input_file> <source_node_id> <target_node_id>" << endl;
        return 1;
    }
    string filePath = argv[1];
    int source = stoi(argv[2]);
    int target = stoi(argv[3]);

    auto [nodes, edges] = parseFMIFile(filePath);
    if (nodes.empty() || edges.empty()){
        cerr << "Error reading graph data from file: No Nodes or Edges found." << endl;
    }

    vector<double> distances;
    vector<int> previous;

    int max_id = 0;
    for (const auto& n : nodes) max_id = max(max_id, n.id);

    vector<vector<pair<int, double>>> adjList(max_id + 1);
    
    for (const auto& e: edges){
        adjList[e.source_id].emplace_back(e.target_id, e.distance);
        adjList[e.target_id].emplace_back(e.source_id, e.distance);
    }

    bool found = dijkstra_early_exit(source, target, adjList, distances, previous);

    if (found) {
        cout << "Shortest distance from " << source << " to " << target << ": " << distances[target] << endl;
        /*auto path = reconstruct_path(source, target, previous);
        cout << "Path: ";
        for (int node : path) {
            cout << node << " ";
        }
        cout << endl;*/
    } else {
        cout << "No path from " << source << " to " << target << " exists." << endl;
    }

    // Stop timing
    auto stop = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(stop - start);

    cout << "Execution time: " << duration.count() << " microseconds" << endl;

    return 0;
}
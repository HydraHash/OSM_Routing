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
    if (argc != 2){
        cerr << "Wrong Usage! Necessary: " << argv[0] << " <input_file> <source_node_id> <target_node_id>" << endl;
        return 1;
    }
    string filePath = argv[1];
    //int source = stoi(argv[2]);
    //int target = stoi(argv[3]);

    auto [nodeMap, adjList] = parseFMIFile(filePath);
    if (nodeMap.empty() || adjList.empty()){
        cerr << "Error reading graph data from file: No Nodes or Edges found." << endl;
    }

    vector<pair<int, int>> tuples = read_tuples_from_file("tuples_4m.txt");

    vector<double> distances;
    vector<int> previous;
    chrono::milliseconds total_duration(0);
    int number = 0;

    cout << "Starting to compute dijkstras..." << endl;
    for (const auto& [source, target] : tuples){
        if (number % 10 == 0){
            cout << "Number of already computed dijkstras: " << number << endl;
        }
        auto start = chrono::high_resolution_clock::now();
        bool found = dijkstra_early_exit(source, target, adjList, distances, previous);
        auto stop = chrono::high_resolution_clock::now();
        auto duration = chrono::duration_cast<chrono::milliseconds>(stop - start);

        if (found == false){
            cout << "Route between source node " << source << " and target node " << target << " has not been found!" << endl;
        }
        else {
            total_duration += duration;
            number++;
        }
        distances.clear();
        previous.clear();
    }

    /*// Start timing
    auto start = chrono::high_resolution_clock::now();

    bool found = dijkstra_early_exit(source, target, adjList, distances, previous);

    // Stop timing
    auto stop = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(stop - start);

    if (found) {
        cout << "Shortest distance from " << source << " to " << target << ": " << distances[target] << endl;
        auto path = reconstruct_path(source, target, previous);
        cout << "Path: ";
        for (int node : path) {
            cout << node << " ";
        }
        cout << endl;
    } else {
        cout << "No path from " << source << " to " << target << " exists." << endl;
    }*/

    cout << "Execution time: " << (total_duration/1000).count() << " milliseconds" << endl;

    return 0;
}
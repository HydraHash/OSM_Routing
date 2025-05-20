#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>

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


    // Read nodes
    int nodes_read = 0;
    while (nodes_read < num_nodes && getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        istringstream iss(line);
        Node n;
        iss >> n.id >> n.latitude >> n.longitude;
        nodes.push_back(n);
        nodes_read++;
    }

    // Read edges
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

int main(){
    string filePath = "/home/patrick/Documents/FaPraOSM/libosmium/graph_ring_expansion.fmi";
    auto [nodes, edges] = parseFMIFile(filePath);

    cout << "Nodes: " << num_nodes << endl;
    int i = 0;
    for (const auto& node: nodes){
        if (i <= 10){
            cout << "Node ID: " << node.id << " Latitude: " << node.latitude << " Longitude: " << node.longitude << endl;
        }
        i++;
    }

    i = 0;
    cout << "Edges:" << num_edges << endl;
    for (const auto& edge: edges){
        if (i <= 10){
            cout << "Source Node ID: " << edge.source_id << " Target Node ID: " << edge.target_id << " Distance between Nodes: " << edge.distance <<endl;
        }
        i++;
    }
}
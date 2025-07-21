#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <utility>
#include <omp.h>

using namespace std;

struct Node {
    int id;
    double latitude;
    double longitude;
};

using Edge = pair<int, double>;
using Graph = vector<vector<Edge>>;

// Reuse from your code
pair<unordered_map<int, Node>, Graph> parseFMIFile(const string& filePath) {
    ifstream file(filePath);
    if (!file.is_open()) {
        cerr << "Failed to open File: " << filePath << endl;
        return {{}, {}};
    }

    unordered_map<int, Node> nodeMap;
    Graph adjList;
    string line;

    int num_nodes = 0;
    int num_edges = 0;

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

// Function to extract a subgraph based on lat/lon bounds and write it to a new file
unordered_map<int, Node> extractSubgraph(const string& inputPath, const string& outputPath, double minLat, double maxLat, double minLon, double maxLon) {
    auto [nodeMap, fullGraph] = parseFMIFile(inputPath);

    unordered_map<int, Node> filteredNodes;
    unordered_set<int> filteredIds;

    // Filter nodes in bounding box
    for (const auto& [id, node] : nodeMap) {
        if (node.latitude >= minLat && node.latitude <= maxLat &&
            node.longitude >= minLon && node.longitude <= maxLon) {
            filteredNodes[id] = node;
            filteredIds.insert(id);
        }
    }
    cout << "Finished fitering nodes in bounding box." << &endl;

    // Create adjacency list and count edges
    Graph subGraph;
    subGraph.resize(nodeMap.size()); // Keep index alignment
    vector<tuple<int, int, double>> filteredEdges;

    for (int source = 0; source < fullGraph.size(); ++source) {
        if (!filteredIds.count(source)) continue;
        for (const auto& [target, distance] : fullGraph[source]) {
            if (filteredIds.count(target)) {
                subGraph[source].emplace_back(target, distance);
                filteredEdges.emplace_back(source, target, distance);
            }
        }
    }
    cout << "Finished creating adjacency list." << &endl;

    // Write to output file
    ofstream outFile(outputPath);
    if (!outFile.is_open()) {
        cerr << "Failed to write to file: " << outputPath << endl;
        return filteredNodes;
    }

    outFile << filteredNodes.size() << "\n";
    outFile << filteredEdges.size() << "\n";

    for (const auto& [id, node] : filteredNodes) {
        outFile << id << " " << node.latitude << " " << node.longitude << "\n";
    }

    for (const auto& [source, target, dist] : filteredEdges) {
        outFile << source << " " << target << " " << dist << "\n";
    }

    outFile.close();

    cout << "Extracted " << filteredNodes.size() << " nodes and "
         << filteredEdges.size() << " edges to " << outputPath << endl;

    return filteredNodes;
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

int main(int argc, char* argv[]) {
    if (argc < 4) {
        cerr << "Usage: " << argv[0] << " <graph_file> <output_file.fmi> <output_file.json" << endl;
        return 1;
    }

    string graphFile = argv[1];
    string outFile = argv[2];
    string outfileJson = argv[3];
    double minLat = 5.0;
    double maxLat = 40.0;
    double minLon = -65.0;
    double maxLon = -10.0;

    auto nodes = extractSubgraph(graphFile, outFile, minLat, maxLat, minLon, maxLon);
    writeGeoJSONNodes(nodes, outfileJson);

    return 0;
}
//Crow was installed via vcpkg package manager
//./vcpkg install crow 
//Change path in CMakeLists.txt to path where vcpkg is installed
//Create a build folder inside routing_app and execute the following commands inside build folder
//cmake .. -DCMAKE_TOOLCHAIN_FILE={your_path_to}/vcpkg/scripts/buildsystems/vcpkg.cmake
//cmake --build .
#include "routing.hpp"
#include "crow.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <unordered_map>
#include <queue>
#include <limits>
#include <algorithm>

using namespace std;

unordered_map<int, Node> nodeMap;
vector<vector<pair<int, double>>> adjList;

// Optimized parser — directly using your latest version
pair<unordered_map<int, Node>, vector<vector<pair<int, double>>>> parseFMIFile(const string& filePath) {
    ifstream file(filePath);
    if (!file.is_open()) {
        cerr << "Failed to open File: " << filePath << endl;
        return {{}, {}};
    }

    unordered_map<int, Node> nodeMap;
    vector<vector<pair<int, double>>> adjList;
    string line;
    int num_nodes = 0, num_edges = 0;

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

    adjList.resize(num_nodes + 1);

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

bool dijkstra_early_exit(int source, int target, const vector<vector<pair<int, double>>>& adjList, vector<double>& distances, vector<int>& previous) {
    int n = adjList.size();
    distances.assign(n, numeric_limits<double>::infinity());
    previous.assign(n, -1);

    priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> pq;

    distances[source] = 0.0;
    pq.emplace(0.0, source);

    while (!pq.empty()) {
        auto [dist_u, u] = pq.top();
        pq.pop();

        if (u == target) return true;

        if (dist_u > distances[u]) continue;

        for (const auto& [v, weight] : adjList[u]) {
            double newDist = distances[u] + weight;
            if (newDist < distances[v]) {
                distances[v] = newDist;
                previous[v] = u;
                pq.emplace(newDist, v);
            }
        }
    }
    return false;
}

vector<int> reconstruct_path(int source, int target, const vector<int>& previous) {
    vector<int> path;
    for (int at = target; at != -1; at = previous[at]) {
        path.push_back(at);
    }
    reverse(path.begin(), path.end());
    return path.front() == source ? path : vector<int>{};
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Usage: " << argv[0] << " <input_file.fmi>" << endl;
        return 1;
    }

    string fmi_file = argv[1];
    auto [parsedNodeMap, parsedAdjList] = parseFMIFile(fmi_file);
    if (parsedNodeMap.empty() || parsedAdjList.empty()) {
        cerr << "Error reading graph data from file: No Nodes or Edges found." << endl;
        return 1;
    }

    nodeMap = move(parsedNodeMap);
    adjList = move(parsedAdjList);

    crow::SimpleApp app;

    app.route_dynamic("/")
    .methods("GET"_method)
    ([](const crow::request&, crow::response& res){
        ifstream file("static/index.html");
        stringstream buffer;
        buffer << file.rdbuf();
        res.set_header("Content-Type", "text/html");
        res.write(buffer.str());
        res.end();
    });

    CROW_ROUTE(app, "/route")
    .methods("GET"_method)
    ([](const crow::request& req){
        auto source_str = req.url_params.get("source");
        auto target_str = req.url_params.get("target");

        crow::json::wvalue result;

        if (!source_str || !target_str) {
            result["found"] = false;
            return crow::response{result};
        }

        int source = stoi(source_str);
        int target = stoi(target_str);

        if (nodeMap.find(source) == nodeMap.end() || nodeMap.find(target) == nodeMap.end()) {
            result["found"] = false;
            return crow::response{result};
        }

        vector<double> distances;
        vector<int> previous;

        bool found = dijkstra_early_exit(source, target, adjList, distances, previous);

        if (!found) {
            result["found"] = false;
            return crow::response{result};
        }

        auto path = reconstruct_path(source, target, previous);
        result["found"] = true;

        vector<crow::json::wvalue> path_nodes;
        for (int id : path) {
            const auto& n = nodeMap[id];
            crow::json::wvalue jn;
            jn["id"] = id;
            jn["lat"] = n.latitude;
            jn["lon"] = n.longitude;
            path_nodes.push_back(jn);
        }

        result["path_nodes"] = move(path_nodes);

        return crow::response{result};
    });

    CROW_ROUTE(app, "/<string>")
    ([](const crow::request&, crow::response& res, string filename) {
        string path = "static/" + filename;
        ifstream file(path);
        if (!file) {
            res.code = 404;
            res.end();
            return;
        }

        stringstream buffer;
        buffer << file.rdbuf();
        if (filename.find(".css") != string::npos) {
            res.set_header("Content-Type", "text/css");
        } else if (filename.find(".js") != string::npos) {
            res.set_header("Content-Type", "application/javascript");
        }
        res.write(buffer.str());
        res.end();
    });

    app.port(18080).multithreaded().run();
    return 0;
}
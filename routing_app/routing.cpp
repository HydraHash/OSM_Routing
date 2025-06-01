//Crow was installed via vcpkg package manager
//./vcpkg install crow 
//Change path in CMakeLists.txt to path where vcpkg is installed
//Create a build folder inside routing_app and execute the following commands inside build folder
//cmake .. -DCMAKE_TOOLCHAIN_FILE={your_path_to}/vcpkg/scripts/buildsystems/vcpkg.cmake
//cmake --build .
#include "routing.hpp"
#include "crow.h"
#include <fstream>

std::vector<Edge> edges;
std::unordered_map<int, Node> nodeMap;
std::vector<std::vector<std::pair<int, double>>> adjList;

std::pair<std::vector<Node>, std::vector<Edge>> parseFMIFile(const std::string& filePath) {
    std::ifstream file(filePath);
    if (!file.is_open()) {
        std::cerr << "Failed to open file: " << filePath << std::endl;
        return {{}, {}};
    }

    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::string line;
    int num_nodes = 0, num_edges = 0;

    while (getline(file, line)) {
        if (!line.empty() && line[0] != '#') {
            num_nodes = std::stoi(line);
            break;
        }
    }

    while (getline(file, line)) {
        if (!line.empty() && line[0] != '#') {
            num_edges = std::stoi(line);
            break;
        }
    }

    int read_nodes = 0;
    while (read_nodes < num_nodes && getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        Node n;
        iss >> n.id >> n.latitude >> n.longitude;
        nodes.push_back(n);
        read_nodes++;
    }

    int read_edges = 0;
    while (read_edges < num_edges && getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        Edge e;
        iss >> e.source_id >> e.target_id >> e.distance;
        edges.push_back(e);
        read_edges++;
    }

    return {nodes, edges};
}

bool dijkstra_early_exit(int source, int target, const std::vector<std::vector<std::pair<int, double>>>& adjList, std::vector<double>& distances, std::vector<int>& previous) {
    int n = adjList.size();
    distances.assign(n, std::numeric_limits<double>::infinity());
    previous.assign(n, -1);
    std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<>> pq;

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

std::vector<int> reconstruct_path(int source, int target, const std::vector<int>& previous) {
    std::vector<int> path;
    for (int at = target; at != -1; at = previous[at]) {
        path.push_back(at);
    }
    std::reverse(path.begin(), path.end());
    return path.front() == source ? path : std::vector<int>{};
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " <input_file.fmi>" << std::endl;
        return 1;
    }

    std::string fmi_file = argv[1];
    auto [nodes, edge_data] = parseFMIFile(fmi_file);
    edges = edge_data;

    // Build lookup and adjacency list
    int max_id = 0;
    for (const auto& n : nodes) {
        nodeMap[n.id] = n;
        max_id = std::max(max_id, n.id);
    }

    adjList.resize(max_id + 1);
    for (const auto& e : edges) {
        adjList[e.source_id].emplace_back(e.target_id, e.distance);
        adjList[e.target_id].emplace_back(e.source_id, e.distance);
    }

    crow::SimpleApp app;

    app.route_dynamic("/")
    .methods("GET"_method)
    ([](const crow::request&, crow::response& res){
        std::ifstream file("static/index.html");
        std::stringstream buffer;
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

        int source = std::stoi(source_str);
        int target = std::stoi(target_str);

        if (nodeMap.find(source) == nodeMap.end() || nodeMap.find(target) == nodeMap.end()) {
            result["found"] = false;
            return crow::response{result};
        }

        std::vector<double> distances;
        std::vector<int> previous;

        if (!dijkstra_early_exit(source, target, adjList, distances, previous)) {
            result["found"] = false;
            return crow::response{result};
        }

        auto path = reconstruct_path(source, target, previous);
        result["found"] = true;

        std::vector<crow::json::wvalue> path_nodes;
        for (int id : path) {
            const auto& n = nodeMap[id];
            crow::json::wvalue jn;
            jn["id"] = id;
            jn["lat"] = n.latitude;
            jn["lon"] = n.longitude;
            path_nodes.push_back(jn);
        }

        result["path_nodes"] = std::move(path_nodes);

        return crow::response{result};
    });

    CROW_ROUTE(app, "/<string>")
    ([](const crow::request&, crow::response& res, std::string filename) {
        std::string path = "static/" + filename;
        std::ifstream file(path);
        if (!file) {
            res.code = 404;
            res.end();
            return;
        }

        std::stringstream buffer;
        buffer << file.rdbuf();
        if (filename.find(".css") != std::string::npos) {
            res.set_header("Content-Type", "text/css");
        } else if (filename.find(".js") != std::string::npos) {
            res.set_header("Content-Type", "application/javascript");
        }
        res.write(buffer.str());
        res.end();
    });

    app.port(18080).multithreaded().run();
    return 0;
}
#pragma once

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <queue>
#include <limits>
#include <utility>
#include <algorithm>
#include <unordered_map>

// Data structures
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

// Global data
extern std::unordered_map<int, Node> nodeMap;
extern std::vector<std::vector<std::pair<int, double>>> adjList;

// Functions
std::pair<std::unordered_map<int, Node>, std::vector<std::vector<std::pair<int, double>>>> parseFMIFile(const std::string& filePath);

bool dijkstra_early_exit(int source, int target, const std::vector<std::vector<std::pair<int, double>>>& adjList,
                         std::vector<double>& distances, std::vector<int>& previous);

std::vector<int> reconstruct_path(int source, int target, const std::vector<int>& previous);

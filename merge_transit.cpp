#include <iostream>
#include <fstream>
#include <unordered_set>
#include <vector>
#include <string>

using namespace std;

// Read IDs from a single file into a set
unordered_set<int> loadTransitNodes(const string& filename) {
    unordered_set<int> transit_nodes;
    ifstream file(filename);
    if (!file.is_open()) {
        cerr << "Failed to open transit node file: " << filename << endl;
        return {};
    }
    int id;
    while (file >> id) {
        transit_nodes.emplace(id);
    }
    file.close();
    return transit_nodes;
}

// Merge IDs from multiple files
unordered_set<int> loadAllTransitNodes(const vector<string>& filenames) {
    unordered_set<int> all_nodes;
    for (const auto& filename : filenames) {
        auto nodes = loadTransitNodes(filename);
        all_nodes.insert(nodes.begin(), nodes.end());
    }
    return all_nodes;
}

// Write unique IDs to a file
void writeTransitNodesToFile(const unordered_set<int>& nodes, const string& outputFile) {
    ofstream out(outputFile);
    if (!out.is_open()) {
        cerr << "Failed to open output file: " << outputFile << endl;
        return;
    }

    for (int id : nodes) {
        out << id << "\n";
    }

    out.close();
    cout << "Wrote " << nodes.size() << " unique IDs to " << outputFile << endl;
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        cerr << "Usage: " << argv[0] << " <input1.txt> <input2.txt> <input3.txt> ... <output.txt>" << endl;
        return 1;
    }

    vector<string> inputFiles;
    for (int i = 1; i < argc - 1; ++i) {
        inputFiles.push_back(argv[i]);
    }

    string outputFile = argv[argc - 1];

    auto uniqueNodes = loadAllTransitNodes(inputFiles);
    writeTransitNodesToFile(uniqueNodes, outputFile);

    return 0;
}
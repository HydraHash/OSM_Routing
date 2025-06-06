#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <cmath> 
#include <chrono>
#include <vector>
#include <array>
#include <queue>
#include "nlohmann/json.hpp"

using namespace std;

using json = nlohmann::json;

static const int MAX_POINTS = 4; // Maximum number of points in a leaf node before subdivision
const int MAX_DEPTH = 30;       //Prevents infinite recursion
const double MIN_SIZE = 1e-7;   //In radians, about 1cm at the equator

struct Point {
    double x; 
    double y; 
};

class QuadTreeNode {
    public:
        bool isLeaf;
        int depth;
        vector<Point> points;
        QuadTreeNode* topLeft;
        QuadTreeNode* topRight;
        QuadTreeNode* bottomLeft;
        QuadTreeNode* bottomRight;

        QuadTreeNode(double minX, double maxX, double minY, double maxY, int depth = 0)
        : isLeaf(true), bounds{minX, maxX, minY, maxY}, depth(depth),
          topLeft(nullptr), topRight(nullptr), bottomLeft(nullptr), bottomRight(nullptr) {}

    private:
        // Rectangle bounds (minX, maxX, minY, maxY)
        array<double, 4> bounds;

        bool containsPoint(const Point& point) const {
            return point.x >= bounds[0] && point.x <= bounds[1] &&
                point.y >= bounds[2] && point.y <= bounds[3];
        }

        //creates children and sets isLeaf = false
        void subdivide() {
            isLeaf = false;
            double midX = (bounds[0] + bounds[1]) / 2.0;
            double midY = (bounds[2] + bounds[3]) / 2.0;

            topLeft = new QuadTreeNode(bounds[0], midX, midY, bounds[3], depth + 1);
            topRight = new QuadTreeNode(midX, bounds[1], midY, bounds[3], depth + 1);
            bottomLeft = new QuadTreeNode(bounds[0], midX, bounds[2], midY, depth + 1);
            bottomRight = new QuadTreeNode(midX, bounds[1], bounds[2], midY, depth + 1);
        }

        void insertPoint(const Point& point) {
            //if node is not a leaf, delegate to children
            if (!isLeaf) {
                double midX = (bounds[0] + bounds[1]) / 2.0;
                double midY = (bounds[2] + bounds[3]) / 2.0;

                if (point.x < midX) {
                    if (point.y < midY) {
                        bottomLeft->insertPoint(point);
                    } else {
                        topLeft->insertPoint(point);
                    }
                } else {
                    if (point.y < midY) {
                        bottomRight->insertPoint(point);
                    } else {
                        topRight->insertPoint(point);
                    }
                }
                return;
            }

            //Otherwise, add to current node
            points.push_back(point);

            //Check if subdivision is needed
            double width = bounds[1] - bounds[0];
            double height = bounds[3] - bounds[2];

            if (points.size() > MAX_POINTS && width > MIN_SIZE && height > MIN_SIZE && depth < MAX_DEPTH) {
                subdivide();

                //Re-insert points into appropriate children
                vector<Point> oldPoints = move(points);
                points.clear();

                for (const Point& p : oldPoints){
                    insertPoint(p);  //delegates the children now
                }
            }
        }


    public:
        void insert(const Point& point) {
            if (!containsPoint(point)) {
                cerr << "Point is outside the quadtree bounds: " << "x = " << point.x << ", y = " << point.y << endl;
                return;
            }
            insertPoint(point);
        }

        void collectLeaves(vector<QuadTreeNode*>& leaves) {
            if (isLeaf){
                leaves.push_back(this);
            } else {
                if (topLeft) topLeft->collectLeaves(leaves);
                if (topRight) topRight->collectLeaves(leaves);
                if (bottomLeft) bottomLeft->collectLeaves(leaves);
                if (bottomRight) bottomRight->collectLeaves(leaves);
            }
        }
    };

class QuadTree {
    public:
        QuadTree(double minX, double maxX, double minY, double maxY) :
            root(new QuadTreeNode(minX, maxX, minY, maxY)) {}

        void insert(const Point& point) {
            root->insert(point);
        }

        void collectLeaves(vector<QuadTreeNode*>& leaves) const{
            if (root) root->collectLeaves(leaves);
        }

    private:
        QuadTreeNode* root;
};

double degreesToRadians(double degrees) {
    return degrees * (M_PI / 180.0);
}

double haversineDistance(const Point& a, const Point& b) {
    const double R = 6371000.0; // Earth radius in meters

    double dlat = b.y - a.y;
    double dlon = b.x - a.x;
    double sinDlat = sin(dlat / 2.0);
    double sinDlon = sin(dlon / 2.0);

    double aa = sinDlat * sinDlat + cos(a.y) * cos(b.y) * sinDlon * sinDlon;
    double c = 2 * atan2(sqrt(aa), sqrt(1 - aa));

    return R * c;
}


int main() {
    // Start timing
    auto start = chrono::high_resolution_clock::now();

    const double minX = degreesToRadians(-180.0);
    const double maxX = degreesToRadians(180.0);
    const double minY = degreesToRadians(-90.0);
    const double maxY = degreesToRadians(90.0);

    QuadTree qtree(minX, maxX, minY, maxY);

    ifstream input("/home/patrick/Downloads/water_points.geojson");
    if (!input.is_open()) {
        cerr << "Error opening file!" << endl;
        return -1;
    }

    json jsonData;
    try {
        jsonData = json::parse(input);
    } catch (json::parse_error& e) {
        cerr << "JSON parse error: " << e.what() << endl;
        return -1;
    }

    if (jsonData["type"] != "FeatureCollection") {
        cerr << "The JSON is not a FeatureCollection!" << endl;
        return -1;
    }

    unordered_map<string, Point> pointMap;

    for (const auto& feature : jsonData["features"]) {
        if (feature["type"] == "Feature" && feature["geometry"]["type"] == "Point") {
            double x_deg = feature["geometry"]["coordinates"][0].get<double>();
            double y_deg = feature["geometry"]["coordinates"][1].get<double>();

            double x_rad = degreesToRadians(x_deg);
            double y_rad = degreesToRadians(y_deg);

            Point point = {x_rad, y_rad};

            // Optionally, create a unique key for each point (e.g., based on coordinates)
            stringstream ss;
            ss << x_rad << "," << y_rad;
            string key = ss.str();

            pointMap[key] = point;
        }
    }

    input.close();

    for (const auto& pair : pointMap) {
        const string& key = pair.first;
        const Point& point = pair.second;
        qtree.insert(point);
    }

    vector<QuadTreeNode*> leaves;
    qtree.collectLeaves(leaves);

    //Graph data structure for graph construction
    unordered_map<string, vector<string>> graph;

    // Unique ID generator based on coordinates
    auto getId = [](const Point& p) {
        ostringstream ss;
        ss << p.x << "," << p.y;
        return ss.str();
    };

    for (QuadTreeNode* leaf : leaves) {
        for (const Point& point : leaf->points) {
            string pointId = getId(point);

            // Priority queue for the 4 nearest neighbors
            priority_queue<pair<double, string>> maxHeap; // (distance, id)

            // TODO: Search neighbors in this leaf

            // TODO: expand to adjacent leaves if maxHeap.size() < 4 for better precision if a point is near the edge of a leaf, its 4 nearest neighbors might be in adjacent leaves -> need to be considered in this case

            // TODO: Add edges (bidirectional)

            // TODO: Store graph in adjacency array representation (didnt research on that, maybe already at creation?)

            // TODO: Output in FMI File Format (therefore unordered map would be faster i guess)
        }
    }

    // Stop timing
    auto stop = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::microseconds>(stop - start);

    cout << "Execution time: " << duration.count() << " microseconds" << endl;

    return 0;
}
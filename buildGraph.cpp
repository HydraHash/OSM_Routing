#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <cmath> 
#include <chrono>
#include <vector>
#include <array>

#include "nlohmann/json.hpp"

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
        std::vector<Point> points;
        QuadTreeNode* topLeft;
        QuadTreeNode* topRight;
        QuadTreeNode* bottomLeft;
        QuadTreeNode* bottomRight;

        QuadTreeNode(double minX, double maxX, double minY, double maxY, int depth = 0)
        : isLeaf(true), bounds{minX, maxX, minY, maxY}, depth(depth),
          topLeft(nullptr), topRight(nullptr), bottomLeft(nullptr), bottomRight(nullptr) {}

    private:
        // Rectangle bounds (minX, maxX, minY, maxY)
        std::array<double, 4> bounds;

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
                std::vector<Point> oldPoints = std::move(points);
                points.clear();

                for (const Point& p : oldPoints){
                    insertPoint(p);  //delegates the children now
                }
            }
        }


    public:
        void insert(const Point& point) {
            if (!containsPoint(point)) {
                std::cerr << "Point is outside the quadtree bounds: " << "x = " << point.x << ", y = " << point.y << std::endl;
                return;
            }
            insertPoint(point);
        }

        void collectLeaves(std::vector<QuadTreeNode*>& leaves) {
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

        void collectLeaves(std::vector<QuadTreeNode*>& leaves) const{
            if (root) root->collectLeaves(leaves);
        }

    private:
        QuadTreeNode* root;
};

double degreesToRadians(double degrees) {
    return degrees * (M_PI / 180.0);
}


int main() {
    // Start timing
    auto start = std::chrono::high_resolution_clock::now();

    const double minX = degreesToRadians(-180.0);
    const double maxX = degreesToRadians(180.0);
    const double minY = degreesToRadians(-90.0);
    const double maxY = degreesToRadians(90.0);

    QuadTree qtree(minX, maxX, minY, maxY);

    std::ifstream input("/home/patrick/Downloads/water_points.geojson");
    if (!input.is_open()) {
        std::cerr << "Error opening file!" << std::endl;
        return -1;
    }

    json jsonData;
    try {
        jsonData = json::parse(input);
    } catch (json::parse_error& e) {
        std::cerr << "JSON parse error: " << e.what() << std::endl;
        return -1;
    }

    if (jsonData["type"] != "FeatureCollection") {
        std::cerr << "The JSON is not a FeatureCollection!" << std::endl;
        return -1;
    }

    std::unordered_map<std::string, Point> pointMap;

    for (const auto& feature : jsonData["features"]) {
        if (feature["type"] == "Feature" && feature["geometry"]["type"] == "Point") {
            double x_deg = feature["geometry"]["coordinates"][0].get<double>();
            double y_deg = feature["geometry"]["coordinates"][1].get<double>();

            double x_rad = degreesToRadians(x_deg);
            double y_rad = degreesToRadians(y_deg);

            Point point = {x_rad, y_rad};

            // Optionally, create a unique key for each point (e.g., based on coordinates)
            std::stringstream ss;
            ss << x_rad << "," << y_rad;
            std::string key = ss.str();

            pointMap[key] = point;
        }
    }

    input.close();

    for (const auto& pair : pointMap) {
        const std::string& key = pair.first;
        const Point& point = pair.second;
        qtree.insert(point);
    }

    std::vector<QuadTreeNode*> leaves;
    qtree.collectLeaves(leaves);

    // Stop timing
    auto stop = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(stop - start);

    std::cout << "Execution time: " << duration.count() << " microseconds" << std::endl;

    return 0;
}
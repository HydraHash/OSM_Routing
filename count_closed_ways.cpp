//necessary library: libosmium, compiler g++
//compile with g++ extract_ways.cpp -std=c++17 -I./include -I/usr/local/include -lprotobuf -lexpat -lz -lbz2 -llz4 -o osmium_filter
//execute with ./osmium_filter INPUTFILE OUTPUTFILE.json
#include <cstring>
#include <exception>
#include <iostream>
#include <string>
#include <fstream>
#include <osmium/io/any_input.hpp>
#include <osmium/osm/location.hpp>
#include <osmium/osm/way.hpp>
#include <osmium/io/writer.hpp>
#include <osmium/tags/taglist.hpp>
#include <osmium/tags/tags_filter.hpp>
#include <unordered_map>
#include <osmium/handler.hpp>
#include <osmium/visitor.hpp>
#include <osmium/osm/node.hpp>

using namespace std;

int main(int argc, char* argv[]) {
    
    std::string input_file_name = argv[1];
    std::string output_file_name = argv[2];

    try {
        // Initialize Reader
        osmium::io::File input_file{input_file_name, "pbf"};
        osmium::io::Reader reader{input_file};

        unordered_map<osmium::object_id_type, osmium::Location> node_map;
        
        // Open the output file in text mode for JSON
        std::ofstream outfile(output_file_name);
        if (!outfile.is_open()) {
            throw std::runtime_error("Failed to open output file");
        }

        outfile << "[\n";

        // Create a filter for "natural=coastline"
        osmium::TagsFilter filter{false};
        filter.add_rule(true, "natural", "coastline");

        bool first=true;  // To handle commas between JSON objects
        int count = 0;
        while (osmium::memory::Buffer buffer = reader.read()) {
            //Loop over all present nodes and store a copy of the location in the node map: nodeID(key) = Location(Value)
            for (const auto& node : buffer.select<osmium::Node>()) {
                if (node.location()) {
                    node_map[node.id()] = node.location(); // ✅ Safe: copy location
                }
            }
            for (const auto& way : buffer.select<osmium::Way>()) {
                if (osmium::tags::match_any_of(way.tags(), filter)) {
                    if (!way.nodes().empty()) { // Ensure there are nodes in the way
                        const osmium::NodeRef first_node_ref = way.nodes().front();
                        const osmium::NodeRef last_node_ref = way.nodes().back();

                        // Check if the first and last node have the same ID and location
                        auto it_first = node_map.find(first_node_ref.ref());
                        auto it_last = node_map.find(last_node_ref.ref());

                        if (it_first != node_map.end() && it_last != node_map.end()) {
                            const osmium::Location& loc_first = it_first->second;
                            const osmium::Location& loc_last = it_last->second;

                            if (first_node_ref.ref() == last_node_ref.ref() &&
                                loc_first.lat() == loc_last.lat() &&
                                loc_first.lon() == loc_last.lon()) {
                                
                                /*cout << "Way ID: " << way.id()
                                    << " has the same first and last node with ID: "
                                    << first_node_ref.ref() 
                                    << ", Lat: " << loc_first.lat()
                                    << ", Lon: " << loc_first.lon() << endl;*/
                                    count++;
                            }
                        } else {
                            cerr << "Node(s) not found for way " << way.id() << "." << endl;
                        }
                    }

                    if (!first) {
                        outfile << ",\n";
                    }
                    first = false;
                    //Write the JSON object for this way
                    outfile << "{\n";
                    outfile << "  \"id\": " << way.id() << ",\n";
                    outfile << "  \"nodes\": [\n";
                    bool first_node = true;
                    for (const auto& node_ref : way.nodes()) {
                        if (!first_node) {
                            outfile << ", ";
                        }
                        first_node = false;
                        outfile << "{\"id\": " << node_ref.ref() << "}";
                    }

                    outfile << "\n  ]\n";
                    outfile << "}";
                }
            }
        }
        cout << "Number of closed ways: " << count << endl;
        /*
        osmium::object_id_type node_access = 775823878;
        auto it = node_map.find(node_access);
        if (it != node_map.end()) {
            const osmium::Node* node = it->second;
            double latitude = node->location().lat();
            double longitude = node->location().lon();

            std::cout << "Node ID: " << node_access << "\n";
            std::cout << "Latitude: " << latitude << ", Longitude: " << longitude << "\n";
        } else {
            std::cout << "Node with ID " << node_access << " not found.\n";
        }*/

        outfile << "\n]\n";
        outfile.close();
        reader.close();

    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    return 0;
}
//necessary library: libosmium, compiler g++
//compile with g++ extract_polygons.cpp -std=c++17 -I./include -I/usr/local/include -lprotobuf -lexpat -lz -lbz2 -llz4 -o osmium_filter
//execute with ./osmium_filter INPUTFILE OUTPUTFILE.json
#include "osmium_utils.hpp"

using namespace std;
using index_type = osmium::index::map::SparseMemArray<osmium::unsigned_object_id_type, osmium::Location>;
using location_handler_type = osmium::handler::NodeLocationsForWays<index_type>;

struct WayChain {
    deque<osmium::object_id_type> node_ids;
    osmium::object_id_type start() const {return node_ids.front();}
    osmium::object_id_type end() const {return node_ids.back();}
};

int empty_ways = 0;
int closed_ways_previous = 0;
int unclosed_ways_previous = 0;
int closed_ways_after = 0;
int unclosed_ways_after = 0;

int main(int argc, char* argv[]) {

    const char* input_file = argv[1];
    const char* output_file = argv[2];

    try {
        //Initialize Reader for pbf files from osmium
        osmium::io::File infile{input_file, "pbf"};
        index_type index;
        location_handler_type location_handler{index};
        osmium::io::Reader reader{infile};

        std::vector<std::vector<osmium::object_id_type>> closed_ways;
        std::vector<WayChain> unclosed_ways;

        osmium::TagsFilter filter{false};
        filter.add_rule(true, "natural", "coastline");

        //Filter for ways with the coastline=natural tag
        osmium::apply(reader, location_handler, [&](const osmium::Way& way){
            if(osmium::tags::match_any_of(way.tags(), filter)){
                if (way.nodes().empty()){
                    empty_ways++;
                    return;
                };

                vector<osmium::object_id_type> node_ids;
                for (const auto& nr : way.nodes()){
                    if (!nr.location()) return;
                    node_ids.push_back(nr.ref());
                }

                if (node_ids.front() == node_ids.back()){
                    closed_ways_previous++;
                    closed_ways.push_back(move(node_ids));
                } else {
                    unclosed_ways_previous++;
                    WayChain chain;
                    chain.node_ids = deque<osmium::object_id_type>(node_ids.begin(), node_ids.end());
                    unclosed_ways.push_back(move(chain));
                }
            }
        });

        reader.close();

        //Hash Maps to access ways faster
        unordered_map<osmium::object_id_type, size_t> head_map;
        unordered_map<osmium::object_id_type, size_t> tail_map;

        for (size_t i = 0; i < unclosed_ways.size(); ++i) {
            head_map[unclosed_ways[i].start()] = i;
            tail_map[unclosed_ways[i].end()] = i;
        }

        //Loops through the unclosed ways to find identical nodes and merge the ways to polygons
        bool changed = true;
        while (changed) {
            changed = false;
            for (size_t i = 0; i < unclosed_ways.size(); ++i) {
                if (unclosed_ways[i].node_ids.empty()) continue;
                auto& a = unclosed_ways[i];

                auto it = head_map.find(a.end());
                if (it != head_map.end() && it->second != i) {
                    size_t j = it->second;
                    auto& b = unclosed_ways[j];
                    a.node_ids.insert(a.node_ids.end(), ++b.node_ids.begin(), b.node_ids.end());
                    head_map[a.start()] = i;
                    tail_map[a.end()] = i;
                    head_map.erase(b.start());
                    tail_map.erase(b.end());
                    b.node_ids.clear();
                    changed = true;
                    break;
                }

                it = tail_map.find(a.start());
                if (it != tail_map.end() && it->second != i) {
                    size_t j = it->second;
                    auto& b = unclosed_ways[j];
                    a.node_ids.insert(a.node_ids.begin(), b.node_ids.begin(), --b.node_ids.end());
                    head_map[a.start()] = i;
                    tail_map[a.end()] = i;
                    head_map.erase(b.start());
                    tail_map.erase(b.end());
                    b.node_ids.clear();
                    changed = true;
                    break;
                }

                it = head_map.find(a.start());
                if (it != head_map.end() && it->second != i) {
                    size_t j = it->second;
                    auto& b = unclosed_ways[j];
                    std::reverse(b.node_ids.begin(), b.node_ids.end());
                    a.node_ids.insert(a.node_ids.begin(), b.node_ids.begin(), --b.node_ids.end());
                    head_map[a.start()] = i;
                    tail_map[a.end()] = i;
                    head_map.erase(b.start());
                    tail_map.erase(b.end());
                    b.node_ids.clear();
                    changed = true;
                    break;
                }

                it = tail_map.find(a.end());
                if (it != tail_map.end() && it->second != i) {
                    size_t j = it->second;
                    auto& b = unclosed_ways[j];
                    std::reverse(b.node_ids.begin(), b.node_ids.end());
                    a.node_ids.insert(a.node_ids.end(), ++b.node_ids.begin(), b.node_ids.end());
                    head_map[a.start()] = i;
                    tail_map[a.end()] = i;
                    head_map.erase(b.start());
                    tail_map.erase(b.end());
                    b.node_ids.clear();
                    changed = true;
                    break;
                }
            }
        }

        for (auto& chain : unclosed_ways) {
            if (chain.node_ids.empty()) continue;
            if (chain.start() == chain.end()) {
                closed_ways_after++;
                closed_ways.emplace_back(chain.node_ids.begin(), chain.node_ids.end());
            } else {
                unclosed_ways_after++;
            }
        }

        //Generate Output in GeoJSON Format
        std::ofstream geojson_out(output_file);
        geojson_out << "{ \"type\": \"FeatureCollection\", \"features\": [\n";

        osmium::geom::GeoJSONFactory<> geojson_factory;
        bool first = true;

        for (const auto& way_nodes : closed_ways) {
            std::string geojson = "{\"type\": \"Polygon\", \"coordinates\": [[";
            for (size_t i = 0; i < way_nodes.size(); ++i) {
                osmium::Location loc = index.get(way_nodes[i]);
                geojson += "[" + std::to_string(loc.lon()) + "," + std::to_string(loc.lat()) + "]";
                if (i != way_nodes.size() - 1) geojson += ",";
            }
            geojson += "]]}";

            if (!first) geojson_out << ",\n";
            first = false;

            geojson_out << "{ \"type\": \"Feature\", \"geometry\": " << geojson
                        << ", \"properties\": { \"source\": \"custom_merged\" } }";
        }

        geojson_out << "\n] }\n";
        geojson_out.close();

        std::cout << "Exported " << closed_ways.size() << " closed coastline polygons to " << output_file << "\n";

    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    cout << "Empty ways: " << empty_ways << "\nClosed Ways previous: " << closed_ways_previous << "\nUnclosed Ways previous: "
        << unclosed_ways_previous << "\nClosed Ways after: " << closed_ways_after << "\nUnclosed Ways after: " << unclosed_ways_after << endl;
    return 0;
}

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

namespace {
    void print_usage(const char* prgname) {
        std::cerr << "Usage: " << prgname << " [OPTIONS] INFILE OUTFILE\n";
    }
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        print_usage(argv[0]);
        return 1;
    }
    
    std::string input_file_name = argv[1];
    std::string output_file_name = argv[2];

    try {
        // Initialize Reader
        osmium::io::File input_file{input_file_name, "pbf"};
        osmium::io::Reader reader{input_file};
        
        // Open the output file in text mode for JSON
        std::ofstream outfile(output_file_name);
        if (!outfile.is_open()) {
            throw std::runtime_error("Failed to open output file");
        }

        outfile << "[\n";

        // Create a filter for "natural=coastline"
        osmium::TagsFilter filter{false};
        filter.add_rule(true, "natural", "coastline");

        bool first = true;  // To handle commas between JSON objects
        while (osmium::memory::Buffer buffer = reader.read()) {
            for (const auto& way : buffer.select<osmium::Way>()) {
                if (osmium::tags::match_any_of(way.tags(), filter)) {
                    if (!first) {
                        outfile << ",\n";
                    }
                    first = false;

                    // Write the JSON object for this way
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
                    outfile << "\n  ],\n";
                    outfile << "  \"tags\": {\n";
                    bool first_tag = true;
                    for (const auto& tag : way.tags()) {
                        if (!first_tag) {
                            outfile << ", ";
                        }
                        first_tag = false;
                        outfile << "\"" << tag.key() << "\": \"" << tag.value() << "\"";
                    }
                    outfile << "\n  }\n";
                    outfile << "}";
                }
            }
        }

        outfile << "\n]\n";
        outfile.close();
        reader.close();

    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    return 0;
}
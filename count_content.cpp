//compile with g++ count_content.cpp -std=c++17 -I./include -I/usr/local/include -lprotobuf -lexpat -lz -lbz2 -llz4 -o osmium_count
// execute with ./osmium_count INPUTFILE OUTPUTFILE.json
#include <osmium/io/any_input.hpp>
#include <osmium/handler.hpp>
#include <osmium/visitor.hpp>
#include <osmium/tags/tags_filter.hpp>
#include <osmium/osm/object.hpp>
#include <osmium/io/writer.hpp>
#include <iostream>
#include <fstream>

using namespace std;

struct MyHandler : public osmium::handler::Handler{
    ofstream outfile;
    int nodes     = 0;
    int ways      = 0;
    int relations = 0;

    MyHandler(const string &filename){
        outfile.open(filename);
        outfile << "{\n\"type\": \"FeatureCollection\",\n\"features\": [\n";
    }

    ~MyHandler(){
        outfile << "\n]}\n";
        outfile.close();
    }

    /*bool first = true;
    void node(const osmium::Node &node){
        if (node.id()){
            if (!first) {
                outfile << ",\n";
            }
            first = false;
            outfile << "  { \"type\": \"Feature\", "
                << "\"geometry\": { \"type\": \"Point\", \"coordinates\": ["
                << node.location().lon() << ", "
                << node.location().lat() << "] }, "
                << "\"properties\": { \"id\": " << node.id() << " }"
                << " }";
        }
    }*/

    // This callback is called by osmium::apply for each node in the data.
    void node(const osmium::Node& /*node*/) noexcept {
        ++nodes;
    }

    // This callback is called by osmium::apply for each way in the data.
    void way(const osmium::Way& /*way*/) noexcept {
        ++ways;
    }

    // This callback is called by osmium::apply for each relation in the data.
    void relation(const osmium::Relation& /*relation*/) noexcept {
        ++relations;
    }
};

int main(int argc, char *argv[]){
    if (argc < 3){
        cerr << "Usage: " << argv[0] << " <OSMFILE> <output.txt\n";
        return 1;
    }

    osmium::io::Reader reader{argv[1]};
    MyHandler handler(argv[2]);

    try{
        osmium::apply(reader, handler);
        reader.close();
        cout << "Nodes: "     << handler.nodes << "\n";
        cout << "Ways: "      << handler.ways << "\n";
        cout << "Relations: " << handler.relations << "\n";
    }
    catch (const exception &e){
        cerr << e.what() << '\n';
        return 1;
    }
}
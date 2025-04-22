#include <osmium/io/any_input.hpp>
#include <osmium/handler.hpp>
#include <osmium/visitor.hpp>
#include <iostream>
#include <fstream>
using namespace std;

struct MyHandler : public osmium::handler::Handler{
    ofstream outfile;

    MyHandler(const string &filename){
        outfile.open(filename);
        outfile << "{\n\"type\": \"FeatureCollection\",\n\"features\": [\n";
    }

    ~MyHandler(){
        outfile << "\n]}\n";
        outfile.close();
    }

    bool first = true;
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
    }
    catch (const exception &e){
        cerr << e.what() << '\n';
        return 1;
    }
}
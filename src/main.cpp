#include <iomanip>
#include <iostream>
#include "Engine.h"

int main(int argc, char* argv[]) {
    if (argc != 4) {
        std::cout << "usage: dspengine <input.wav or none> <output.wav> <graph.txt>" << std::endl;
        return 1;
    }
    std::cout << std::fixed << std::setprecision(2);

    Engine engine;
    if (!engine.load(argv[3])) return 1;
    if (!engine.run(argv[1], argv[2])) return 1;
    return 0;
}

#pragma once
#include <string>
#include <vector>
#include "AudioBuffer.h"
#include "Block.h"

struct Change {
    double time = 0.0;
    std::string blockName;
    std::string key;
    double value = 0.0;
    bool done = false;
};

class Engine {
public:
    bool load(std::string graphPath);
    bool run(std::string inputPath, std::string outputPath);

private:
    std::vector<Block> blocks;
    std::vector<Change> changes;
    std::vector<std::string> responseNames;
    std::vector<std::string> responseFiles;
    std::string outputName;
    int blockSize = 1024;
    double tailSeconds = 0.0;
    double duration = 5.0;
    int sampleRate = 48000;
    int channels = 2;

    int find(std::string name);
    bool connect();
    void writeResponse(Block& block, std::string fileName);
};

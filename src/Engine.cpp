#include "Engine.h"
#include <cmath>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>
#include "Dsp.h"
#include "WavFile.h"

std::vector<std::string> splitNames(std::string text) {
    std::vector<std::string> names;
    std::string current = "";
    for (int i = 0; i < (int)text.size(); i++) {
        if (text[i] == '+') {
            names.push_back(current);
            current = "";
        } else {
            current = current + text[i];
        }
    }
    names.push_back(current);
    return names;
}

void addInto(AudioBuffer& target, AudioBuffer& source, int frames) {
    for (int c = 0; c < target.channels; c++) {
        for (int i = 0; i < frames; i++) {
            target.data[c][i] = target.data[c][i] + source.data[c][i];
        }
    }
}

int Engine::find(std::string name) {
    for (int i = 0; i < (int)blocks.size(); i++) {
        if (blocks[i].name == name) return i;
    }
    return -1;
}

bool Engine::load(std::string graphPath) {
    std::ifstream file(graphPath);
    if (!file) {
        std::cout << "error: cannot open graph file " << graphPath << std::endl;
        return false;
    }
    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        lineNumber++;
        std::stringstream words(line);
        std::string command = "";
        words >> command;
        if (command == "" || command[0] == '#') continue;

        if (command == "block") {
            std::string name, type, inputList;
            words >> name >> type >> inputList;
            if (!isKnownType(type)) {
                std::cout << "error on line " << lineNumber << ": unknown block type '" << type << "'" << std::endl;
                return false;
            }
            if (find(name) != -1) {
                std::cout << "error on line " << lineNumber << ": block name '" << name << "' is used twice" << std::endl;
                return false;
            }
            Block block;
            block.name = name;
            block.type = type;
            if (inputList != "none") block.inputNames = splitNames(inputList);
            std::string key, value;
            while (words >> key >> value) block.params[key] = value;
            blocks.push_back(block);
        } else if (command == "output") {
            words >> outputName;
        } else if (command == "change") {
            Change c;
            words >> c.time >> c.blockName >> c.key >> c.value;
            changes.push_back(c);
        } else if (command == "response") {
            std::string name, fileName;
            words >> name >> fileName;
            responseNames.push_back(name);
            responseFiles.push_back(fileName);
        } else if (command == "blocksize") {
            words >> blockSize;
        } else if (command == "tail") {
            words >> tailSeconds;
        } else if (command == "duration") {
            words >> duration;
        } else if (command == "samplerate") {
            words >> sampleRate;
        } else if (command == "channels") {
            words >> channels;
        } else {
            std::cout << "error on line " << lineNumber << ": unknown command '" << command << "'" << std::endl;
            return false;
        }
    }
    return true;
}

bool Engine::connect() {
    for (int i = 0; i < (int)blocks.size(); i++) {
        Block& block = blocks[i];
        for (int k = 0; k < (int)block.inputNames.size(); k++) {
            std::string inputName = block.inputNames[k];
            if (inputName == "input") {
                block.inputs.push_back(-1);
                continue;
            }
            int source = -1;
            for (int j = 0; j < i; j++) {
                if (blocks[j].name == inputName) source = j;
            }
            if (source == -1) {
                std::cout << "error: block '" << block.name << "' takes input from '" << inputName
                          << "', which is not defined above it" << std::endl;
                return false;
            }
            block.inputs.push_back(source);
        }
    }
    if (find(outputName) == -1) {
        std::cout << "error: output block '" << outputName << "' not found" << std::endl;
        return false;
    }
    for (int k = 0; k < (int)changes.size(); k++) {
        int b = find(changes[k].blockName);
        if (b == -1) {
            std::cout << "error: change refers to unknown block '" << changes[k].blockName << "'" << std::endl;
            return false;
        }
        if (blocks[b].params.count(changes[k].key) == 0) blocks[b].params[changes[k].key] = "";
    }
    for (int k = 0; k < (int)responseNames.size(); k++) {
        if (find(responseNames[k]) == -1) {
            std::cout << "error: response refers to unknown block '" << responseNames[k] << "'" << std::endl;
            return false;
        }
    }
    return true;
}

void Engine::writeResponse(Block& block, std::string fileName) {
    if (!isLinearFilter(block)) {
        std::cout << "[" << block.name << "] is not a linear filter, so it has no frequency response" << std::endl;
        return;
    }
    std::ofstream file(fileName);
    file << "frequency_hz,magnitude_db,phase_deg\n";
    double top = sampleRate / 2.0;
    int points = 300;
    for (int k = 0; k < points; k++) {
        double freq = 20.0 * std::pow(top / 20.0, (double)k / (points - 1));
        std::complex<double> h = blockResponse(block, freq);
        file << freq << "," << gainToDb(std::abs(h)) << "," << std::arg(h) * 180.0 / PI << "\n";
    }
    std::cout << "[" << block.name << "] frequency response -> " << fileName << std::endl;
}

bool Engine::run(std::string inputPath, std::string outputPath) {
    AudioBuffer input;
    if (inputPath == "none") {
        input.resize(channels, (int)(duration * sampleRate));
    } else {
        if (!readWav(inputPath, input, sampleRate)) {
            std::cout << "error: cannot read " << inputPath << " (needs a PCM or float WAV file)" << std::endl;
            return false;
        }
        channels = input.channels;
    }
    if (!connect()) return false;

    for (int b = 0; b < (int)blocks.size(); b++) {
        blocks[b].sampleRate = sampleRate;
        blocks[b].channels = channels;
        blocks[b].blockSize = blockSize;
        blocks[b].output.resize(channels, blockSize);
        setupBlock(blocks[b]);
    }
    for (int k = 0; k < (int)responseNames.size(); k++) {
        writeResponse(blocks[find(responseNames[k])], responseFiles[k]);
    }

    int totalFrames = input.frames + (int)(tailSeconds * sampleRate);
    AudioBuffer result;
    result.resize(channels, totalFrames);
    AudioBuffer inputBlock;
    inputBlock.resize(channels, blockSize);
    int last = find(outputName);

    int blockCount = 0;
    double slowest = 0.0;
    clock_t startAll = clock();

    for (int pos = 0; pos < totalFrames; pos = pos + blockSize) {
        int frames = blockSize;
        if (pos + frames > totalFrames) frames = totalFrames - pos;

        double now = (double)pos / sampleRate;
        for (int k = 0; k < (int)changes.size(); k++) {
            if (!changes[k].done && changes[k].time <= now) {
                changeBlock(blocks[find(changes[k].blockName)], changes[k].key, changes[k].value);
                changes[k].done = true;
            }
        }

        for (int c = 0; c < channels; c++) {
            for (int i = 0; i < frames; i++) {
                if (pos + i < input.frames) inputBlock.data[c][i] = input.data[c][pos + i];
                else inputBlock.data[c][i] = 0.0;
            }
        }

        clock_t start = clock();
        for (int b = 0; b < (int)blocks.size(); b++) {
            Block& block = blocks[b];
            block.output.clear();
            for (int k = 0; k < (int)block.inputs.size(); k++) {
                int source = block.inputs[k];
                if (source == -1) addInto(block.output, inputBlock, frames);
                else addInto(block.output, blocks[source].output, frames);
            }
            processBlock(block, frames);
        }
        double took = (double)(clock() - start) / CLOCKS_PER_SEC;
        if (took > slowest) slowest = took;
        blockCount++;

        for (int c = 0; c < channels; c++) {
            for (int i = 0; i < frames; i++) {
                result.data[c][pos + i] = blocks[last].output.data[c][i];
            }
        }
    }
    double totalTime = (double)(clock() - startAll) / CLOCKS_PER_SEC;
    if (totalTime < 0.001) totalTime = 0.001;

    for (int b = 0; b < (int)blocks.size(); b++) finishBlock(blocks[b]);

    if (!writeWav(outputPath, result, sampleRate)) {
        std::cout << "error: cannot write " << outputPath << std::endl;
        return false;
    }

    double peak = 0.0;
    for (int c = 0; c < channels; c++) {
        for (int i = 0; i < totalFrames; i++) {
            if (std::fabs(result.data[c][i]) > peak) peak = std::fabs(result.data[c][i]);
        }
    }
    double audioSeconds = (double)totalFrames / sampleRate;
    double budgetMs = 1000.0 * blockSize / sampleRate;
    std::cout << "rendered " << audioSeconds << " s of audio (" << channels << " ch, " << sampleRate
              << " Hz) -> " << outputPath << std::endl;
    std::cout << "processing took " << totalTime << " s = " << audioSeconds / totalTime
              << "x faster than real time" << std::endl;
    std::cout << "block budget " << budgetMs << " ms (" << blockSize << " samples), average "
              << 1000.0 * totalTime / blockCount << " ms, slowest " << 1000.0 * slowest << " ms" << std::endl;
    std::cout << "output peak " << gainToDb(peak) << " dBFS";
    if (peak > 1.0) std::cout << " (clipped to 0 dBFS when saved)";
    std::cout << std::endl;
    return true;
}

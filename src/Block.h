#pragma once
#include <complex>
#include <map>
#include <string>
#include <vector>
#include "AudioBuffer.h"
#include "Dsp.h"
#include "Spectrum.h"

struct Block {
    std::string name;
    std::string type;
    std::vector<std::string> inputNames;
    std::vector<int> inputs;
    std::map<std::string, std::string> params;
    AudioBuffer output;
    double sampleRate = 48000.0;
    int channels = 2;
    int blockSize = 1024;

    std::map<std::string, Smoother> smooth;
    std::vector<Filter> filters;
    std::vector<DelayLine> lines;
    Oscillator osc;
    Envelope env;
    Convolver convolver;
    SpectrumMeter meter;
    std::vector<int> notes;
    long long counter = 0;
    double follower = 0.0;
    double maxReduction = 0.0;
};

bool isKnownType(std::string type);
double number(Block& block, std::string key, double defaultValue);
std::string text(Block& block, std::string key, std::string defaultValue);
void setupBlock(Block& block);
void processBlock(Block& block, int frames);
void changeBlock(Block& block, std::string key, double value);
void finishBlock(Block& block);
bool isLinearFilter(Block& block);
std::complex<double> blockResponse(Block& block, double freq);

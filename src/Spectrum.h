#pragma once
#include <complex>
#include <string>
#include <vector>
#include "AudioBuffer.h"

struct Convolver {
    int blockSize = 1024;
    int fftSize = 2048;
    int parts = 1;
    int irChannels = 1;
    int newest = 0;
    std::vector<std::vector<std::complex<double>>> irParts;
    std::vector<std::vector<std::complex<double>>> history;
    std::vector<std::vector<double>> tail;
    std::vector<std::complex<double>> sum;

    void setup(AudioBuffer& ir, int newBlockSize, int channels);
    void process(AudioBuffer& buffer, int frames, int channels, double mix);
};

struct SpectrumMeter {
    int size = 8192;
    std::vector<double> frame;
    std::vector<double> power;
    std::vector<std::complex<double>> work;
    int filled = 0;
    int frameCount = 0;
    double peak = 0.0;
    double sumSquares = 0.0;
    long long count = 0;

    void setup(int requestedSize);
    void add(AudioBuffer& buffer, int frames, int channels);
    void analyzeFrame();
    void report(std::string name, std::string fileName, double sampleRate);
};

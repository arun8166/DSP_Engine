#pragma once
#include <vector>

struct AudioBuffer {
    int channels = 0;
    int frames = 0;
    std::vector<std::vector<double>> data;

    void resize(int newChannels, int newFrames) {
        channels = newChannels;
        frames = newFrames;
        data.assign(channels, std::vector<double>(frames, 0.0));
    }

    void clear() {
        for (int c = 0; c < channels; c++) {
            for (int i = 0; i < frames; i++) {
                data[c][i] = 0.0;
            }
        }
    }
};

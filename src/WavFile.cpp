#include "WavFile.h"
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

unsigned int readInt(std::ifstream& file, int bytes) {
    unsigned int value = 0;
    for (int b = 0; b < bytes; b++) {
        unsigned int byte = (unsigned char)file.get();
        value = value | (byte << (8 * b));
    }
    return value;
}

void writeInt(std::ofstream& file, int value, int bytes) {
    for (int b = 0; b < bytes; b++) {
        file.put((char)((value >> (8 * b)) & 0xFF));
    }
}

double decodeSample(std::vector<char>& raw, int pos, int format, int bits) {
    int b0 = (unsigned char)raw[pos];
    int b1 = 0;
    int b2 = 0;
    int b3 = 0;
    if (bits >= 16) b1 = (unsigned char)raw[pos + 1];
    if (bits >= 24) b2 = (unsigned char)raw[pos + 2];
    if (bits >= 32) b3 = (unsigned char)raw[pos + 3];

    if (format == 1 && bits == 8) {
        return (b0 - 128) / 128.0;
    }
    if (format == 1 && bits == 16) {
        int s = b0 | (b1 << 8);
        if (s >= 32768) s = s - 65536;
        return s / 32768.0;
    }
    if (format == 1 && bits == 24) {
        int s = b0 | (b1 << 8) | (b2 << 16);
        if (s >= 8388608) s = s - 16777216;
        return s / 8388608.0;
    }
    if (format == 1 && bits == 32) {
        long long s = (long long)b0 | ((long long)b1 << 8) | ((long long)b2 << 16) | ((long long)b3 << 24);
        if (s >= 2147483648LL) s = s - 4294967296LL;
        return s / 2147483648.0;
    }
    float f;
    std::memcpy(&f, &raw[pos], 4);
    return f;
}

bool readWav(std::string path, AudioBuffer& audio, int& sampleRate) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;

    char riff[4];
    char wave[4];
    file.read(riff, 4);
    readInt(file, 4);
    file.read(wave, 4);
    if (std::strncmp(riff, "RIFF", 4) != 0 || std::strncmp(wave, "WAVE", 4) != 0) return false;

    int format = 0;
    int channels = 0;
    int bits = 0;
    char id[4];
    while (file.read(id, 4)) {
        unsigned int size = readInt(file, 4);
        if (std::strncmp(id, "fmt ", 4) == 0) {
            format = readInt(file, 2);
            channels = readInt(file, 2);
            sampleRate = readInt(file, 4);
            readInt(file, 4);
            readInt(file, 2);
            bits = readInt(file, 2);
            unsigned int used = 16;
            if (format == 0xFFFE && size >= 26) {
                readInt(file, 2);
                readInt(file, 2);
                readInt(file, 4);
                format = readInt(file, 2);
                used = 26;
            }
            file.seekg(size - used + size % 2, std::ios::cur);
        } else if (std::strncmp(id, "data", 4) == 0) {
            int bytes = bits / 8;
            bool supported = (format == 1 && bytes >= 1 && bytes <= 4) || (format == 3 && bits == 32);
            if (channels == 0 || !supported) return false;
            std::vector<char> raw(size);
            file.read(raw.data(), size);
            int frames = (int)(file.gcount() / (channels * bytes));
            audio.resize(channels, frames);
            int pos = 0;
            for (int i = 0; i < frames; i++) {
                for (int c = 0; c < channels; c++) {
                    audio.data[c][i] = decodeSample(raw, pos, format, bits);
                    pos = pos + bytes;
                }
            }
            return true;
        } else {
            file.seekg(size + size % 2, std::ios::cur);
        }
    }
    return false;
}

bool writeWav(std::string path, AudioBuffer& audio, int sampleRate) {
    std::ofstream file(path, std::ios::binary);
    if (!file) return false;
    int channels = audio.channels;
    int dataSize = audio.frames * channels * 2;

    file.write("RIFF", 4);
    writeInt(file, 36 + dataSize, 4);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    writeInt(file, 16, 4);
    writeInt(file, 1, 2);
    writeInt(file, channels, 2);
    writeInt(file, sampleRate, 4);
    writeInt(file, sampleRate * channels * 2, 4);
    writeInt(file, channels * 2, 2);
    writeInt(file, 16, 2);
    file.write("data", 4);
    writeInt(file, dataSize, 4);

    for (int i = 0; i < audio.frames; i++) {
        for (int c = 0; c < channels; c++) {
            double v = audio.data[c][i];
            if (v > 1.0) v = 1.0;
            if (v < -1.0) v = -1.0;
            writeInt(file, (int)std::lround(v * 32767.0), 2);
        }
    }
    return true;
}

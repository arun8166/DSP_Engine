#include "Spectrum.h"
#include <cmath>
#include <fstream>
#include <iostream>
#include "Dsp.h"

void Convolver::setup(AudioBuffer& ir, int newBlockSize, int channels) {
    blockSize = newBlockSize;
    fftSize = 2 * blockSize;
    parts = (ir.frames + blockSize - 1) / blockSize;
    irChannels = ir.channels;

    irParts.assign(irChannels * parts, std::vector<std::complex<double>>(fftSize, 0.0));
    for (int c = 0; c < irChannels; c++) {
        for (int p = 0; p < parts; p++) {
            std::vector<std::complex<double>>& part = irParts[c * parts + p];
            for (int i = 0; i < blockSize; i++) {
                int index = p * blockSize + i;
                if (index < ir.frames) part[i] = ir.data[c][index];
            }
            fft(part, false);
        }
    }
    history.assign(channels * parts, std::vector<std::complex<double>>(fftSize, 0.0));
    tail.assign(channels, std::vector<double>(blockSize, 0.0));
    sum.assign(fftSize, 0.0);
    newest = 0;
}

void Convolver::process(AudioBuffer& buffer, int frames, int channels, double mix) {
    newest = (newest + 1) % parts;
    for (int c = 0; c < channels; c++) {
        std::vector<std::complex<double>>& spectrum = history[c * parts + newest];
        for (int i = 0; i < fftSize; i++) {
            if (i < frames) spectrum[i] = buffer.data[c][i];
            else spectrum[i] = 0.0;
        }
        fft(spectrum, false);

        for (int i = 0; i < fftSize; i++) sum[i] = 0.0;
        for (int p = 0; p < parts; p++) {
            int slot = (newest - p + parts) % parts;
            std::vector<std::complex<double>>& x = history[c * parts + slot];
            std::vector<std::complex<double>>& h = irParts[(c % irChannels) * parts + p];
            for (int i = 0; i < fftSize; i++) sum[i] = sum[i] + x[i] * h[i];
        }
        fft(sum, true);

        for (int i = 0; i < frames; i++) {
            double wet = sum[i].real() + tail[c][i];
            buffer.data[c][i] = (1.0 - mix) * buffer.data[c][i] + mix * wet;
        }
        for (int i = 0; i < blockSize; i++) tail[c][i] = sum[i + blockSize].real();
    }
}

void SpectrumMeter::setup(int requestedSize) {
    size = 256;
    while (size < requestedSize && size < 65536) size = size * 2;
    frame.assign(size, 0.0);
    power.assign(size / 2 + 1, 0.0);
    work.assign(size, 0.0);
}

void SpectrumMeter::add(AudioBuffer& buffer, int frames, int channels) {
    for (int i = 0; i < frames; i++) {
        double mono = 0.0;
        for (int c = 0; c < channels; c++) {
            double v = buffer.data[c][i];
            mono = mono + v / channels;
            if (std::fabs(v) > peak) peak = std::fabs(v);
            sumSquares = sumSquares + v * v;
            count++;
        }
        frame[filled] = mono;
        filled++;
        if (filled == size) {
            analyzeFrame();
            filled = 0;
        }
    }
}

void SpectrumMeter::analyzeFrame() {
    for (int i = 0; i < size; i++) {
        double hann = 0.5 - 0.5 * std::cos(2.0 * PI * i / size);
        work[i] = frame[i] * hann;
    }
    fft(work, false);
    for (int k = 0; k <= size / 2; k++) power[k] = power[k] + std::norm(work[k]);
    frameCount++;
}

void SpectrumMeter::report(std::string name, std::string fileName, double sampleRate) {
    if (frameCount == 0) {
        for (int i = filled; i < size; i++) frame[i] = 0.0;
        analyzeFrame();
    }
    int bins = size / 2 + 1;
    double binWidth = sampleRate / size;
    std::vector<double> db(bins);
    std::ofstream file(fileName);
    file << "frequency_hz,level_db\n";
    for (int k = 0; k < bins; k++) {
        double magnitude = std::sqrt(power[k] / frameCount) * 4.0 / size;
        db[k] = gainToDb(magnitude);
        file << k * binWidth << "," << db[k] << "\n";
    }

    double rms = 0.0;
    if (count > 0) rms = std::sqrt(sumSquares / count);
    std::cout << "[" << name << "] rms " << gainToDb(rms) << " dBFS, peak " << gainToDb(peak)
              << " dBFS, spectrum -> " << fileName << std::endl;
    std::cout << "[" << name << "] strongest frequencies (bin width " << binWidth << " Hz):";

    std::vector<bool> taken(bins, false);
    for (int n = 0; n < 5; n++) {
        int best = 0;
        for (int k = 1; k < bins - 1; k++) {
            bool isPeak = db[k] > db[k - 1] && db[k] >= db[k + 1] && db[k] > -100.0;
            if (isPeak && !taken[k] && (best == 0 || db[k] > db[best])) best = k;
        }
        if (best == 0) break;
        taken[best] = true;
        std::cout << " " << best * binWidth << " Hz (" << db[best] << " dB)";
    }
    std::cout << std::endl;
}

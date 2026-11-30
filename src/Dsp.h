#pragma once
#include <complex>
#include <string>
#include <vector>

const double PI = 3.14159265358979323846;

double dbToGain(double db);
double gainToDb(double gain);
double noteToFrequency(int note);

struct Smoother {
    double current = 0.0;
    double target = 0.0;
    double coeff = 1.0;
    void setup(double sampleRate, double timeMs);
    void setTarget(double value);
    double next();
};

struct Filter {
    std::vector<double> b;
    std::vector<double> a;
    std::vector<std::vector<double>> xHistory;
    std::vector<std::vector<double>> yHistory;
    void setCoefficients(std::vector<double> newB, std::vector<double> newA);
    void normalize();
    void reset(int channels);
    double process(double input, int channel);
    std::complex<double> response(double freq, double sampleRate);
};

bool designBiquad(std::string type, double sampleRate, double freq, double q, double gainDb,
                  std::vector<double>& b, std::vector<double>& a);
std::vector<double> designFir(std::string type, double sampleRate, double freq1, double freq2, int taps);
void fft(std::vector<std::complex<double>>& data, bool inverse);

struct Oscillator {
    std::string wave = "sine";
    double phase = 0.0;
    double step = 0.0;
    void setFrequency(double freq, double sampleRate);
    double next();
};

struct Envelope {
    std::string stage = "idle";
    double level = 0.0;
    double attackStep = 0.0;
    double decayStep = 0.0;
    double sustain = 1.0;
    double releaseSamples = 1.0;
    double releaseStep = 0.0;
    void setup(double sampleRate, double attackMs, double decayMs, double sustainLevel, double releaseMs);
    void noteOn();
    void noteOff();
    double next();
};

struct DelayLine {
    std::vector<double> buffer;
    int writePos = 0;
    void setup(int maxSamples);
    void write(double x);
    double read(double delaySamples);
};

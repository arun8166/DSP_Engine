#include "Dsp.h"
#include <cmath>

double dbToGain(double db) {
    return std::pow(10.0, db / 20.0);
}

double gainToDb(double gain) {
    return 20.0 * std::log10(gain + 1e-12);
}

double noteToFrequency(int note) {
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

void Smoother::setup(double sampleRate, double timeMs) {
    coeff = 1.0 - std::exp(-1000.0 / (timeMs * sampleRate));
    current = target;
}

void Smoother::setTarget(double value) {
    target = value;
}

double Smoother::next() {
    current = current + coeff * (target - current);
    return current;
}

void Filter::setCoefficients(std::vector<double> newB, std::vector<double> newA) {
    b = newB;
    a = newA;
    normalize();
}

void Filter::normalize() {
    double a0 = a[0];
    for (int k = 0; k < (int)b.size(); k++) b[k] = b[k] / a0;
    for (int k = 0; k < (int)a.size(); k++) a[k] = a[k] / a0;
}

void Filter::reset(int channels) {
    int length = (int)b.size();
    if ((int)a.size() > length) length = (int)a.size();
    xHistory.assign(channels, std::vector<double>(length, 0.0));
    yHistory.assign(channels, std::vector<double>(length, 0.0));
}

double Filter::process(double input, int channel) {
    std::vector<double>& x = xHistory[channel];
    std::vector<double>& y = yHistory[channel];
    int length = (int)x.size();
    for (int k = length - 1; k > 0; k--) {
        x[k] = x[k - 1];
        y[k] = y[k - 1];
    }
    x[0] = input;
    double output = 0.0;
    for (int k = 0; k < (int)b.size(); k++) output = output + b[k] * x[k];
    for (int k = 1; k < (int)a.size(); k++) output = output - a[k] * y[k];
    y[0] = output;
    return output;
}

std::complex<double> Filter::response(double freq, double sampleRate) {
    double w = 2.0 * PI * freq / sampleRate;
    std::complex<double> top = 0.0;
    std::complex<double> bottom = 0.0;
    for (int k = 0; k < (int)b.size(); k++) top = top + b[k] * std::polar(1.0, -w * k);
    for (int k = 0; k < (int)a.size(); k++) bottom = bottom + a[k] * std::polar(1.0, -w * k);
    return top / bottom;
}

bool designBiquad(std::string type, double sampleRate, double freq, double q, double gainDb,
                  std::vector<double>& b, std::vector<double>& a) {
    double w0 = 2.0 * PI * freq / sampleRate;
    double cosw = std::cos(w0);
    double alpha = std::sin(w0) / (2.0 * q);
    double A = std::pow(10.0, gainDb / 40.0);
    double s = 2.0 * std::sqrt(A) * alpha;

    if (type == "lowpass") {
        b = {(1 - cosw) / 2, 1 - cosw, (1 - cosw) / 2};
        a = {1 + alpha, -2 * cosw, 1 - alpha};
    } else if (type == "highpass") {
        b = {(1 + cosw) / 2, -(1 + cosw), (1 + cosw) / 2};
        a = {1 + alpha, -2 * cosw, 1 - alpha};
    } else if (type == "bandpass") {
        b = {alpha, 0, -alpha};
        a = {1 + alpha, -2 * cosw, 1 - alpha};
    } else if (type == "notch") {
        b = {1, -2 * cosw, 1};
        a = {1 + alpha, -2 * cosw, 1 - alpha};
    } else if (type == "peak") {
        b = {1 + alpha * A, -2 * cosw, 1 - alpha * A};
        a = {1 + alpha / A, -2 * cosw, 1 - alpha / A};
    } else if (type == "lowshelf") {
        b = {A * ((A + 1) - (A - 1) * cosw + s), 2 * A * ((A - 1) - (A + 1) * cosw), A * ((A + 1) - (A - 1) * cosw - s)};
        a = {(A + 1) + (A - 1) * cosw + s, -2 * ((A - 1) + (A + 1) * cosw), (A + 1) + (A - 1) * cosw - s};
    } else if (type == "highshelf") {
        b = {A * ((A + 1) + (A - 1) * cosw + s), -2 * A * ((A - 1) + (A + 1) * cosw), A * ((A + 1) + (A - 1) * cosw - s)};
        a = {(A + 1) - (A - 1) * cosw + s, 2 * ((A - 1) - (A + 1) * cosw), (A + 1) - (A - 1) * cosw - s};
    } else {
        b = {1};
        a = {1};
        return false;
    }
    return true;
}

std::vector<double> lowpassFir(double cutoff, double sampleRate, int taps) {
    std::vector<double> h(taps);
    int middle = taps / 2;
    double fc = cutoff / sampleRate;
    double sum = 0.0;
    for (int n = 0; n < taps; n++) {
        int k = n - middle;
        double sinc;
        if (k == 0) {
            sinc = 2.0 * fc;
        } else {
            sinc = std::sin(2.0 * PI * fc * k) / (PI * k);
        }
        double window = 0.54 - 0.46 * std::cos(2.0 * PI * n / (taps - 1));
        h[n] = sinc * window;
        sum = sum + h[n];
    }
    for (int n = 0; n < taps; n++) h[n] = h[n] / sum;
    return h;
}

std::vector<double> designFir(std::string type, double sampleRate, double freq1, double freq2, int taps) {
    if (taps < 3) taps = 3;
    if (taps % 2 == 0) taps = taps + 1;
    std::vector<double> low1 = lowpassFir(freq1, sampleRate, taps);
    if (type == "lowpass") return low1;

    std::vector<double> h(taps);
    if (type == "highpass") {
        for (int n = 0; n < taps; n++) h[n] = -low1[n];
        h[taps / 2] = h[taps / 2] + 1.0;
        return h;
    }
    if (type == "bandpass") {
        std::vector<double> low2 = lowpassFir(freq2, sampleRate, taps);
        for (int n = 0; n < taps; n++) h[n] = low2[n] - low1[n];
        return h;
    }
    return std::vector<double>();
}

void fft(std::vector<std::complex<double>>& data, bool inverse) {
    int n = (int)data.size();
    int bits = 0;
    while ((1 << bits) < n) bits++;

    for (int i = 0; i < n; i++) {
        int reversed = 0;
        for (int bit = 0; bit < bits; bit++) {
            if (i & (1 << bit)) reversed = reversed | (1 << (bits - 1 - bit));
        }
        if (i < reversed) std::swap(data[i], data[reversed]);
    }

    for (int size = 2; size <= n; size = size * 2) {
        double angle = 2.0 * PI / size;
        if (!inverse) angle = -angle;
        std::complex<double> step = std::polar(1.0, angle);
        for (int start = 0; start < n; start = start + size) {
            std::complex<double> w = 1.0;
            for (int k = 0; k < size / 2; k++) {
                std::complex<double> even = data[start + k];
                std::complex<double> odd = data[start + k + size / 2] * w;
                data[start + k] = even + odd;
                data[start + k + size / 2] = even - odd;
                w = w * step;
            }
        }
    }

    if (inverse) {
        for (int i = 0; i < n; i++) data[i] = data[i] / (double)n;
    }
}

void Oscillator::setFrequency(double freq, double sampleRate) {
    step = freq / sampleRate;
}

double Oscillator::next() {
    double value;
    if (wave == "square") {
        if (phase < 0.5) value = 1.0;
        else value = -1.0;
    } else if (wave == "saw") {
        value = 2.0 * phase - 1.0;
    } else if (wave == "triangle") {
        value = 1.0 - 4.0 * std::fabs(phase - 0.5);
    } else {
        value = std::sin(2.0 * PI * phase);
    }
    phase = phase + step;
    if (phase >= 1.0) phase = phase - 1.0;
    return value;
}

void Envelope::setup(double sampleRate, double attackMs, double decayMs, double sustainLevel, double releaseMs) {
    double attackSamples = attackMs * sampleRate / 1000.0;
    double decaySamples = decayMs * sampleRate / 1000.0;
    releaseSamples = releaseMs * sampleRate / 1000.0;
    if (attackSamples < 1) attackSamples = 1;
    if (decaySamples < 1) decaySamples = 1;
    if (releaseSamples < 1) releaseSamples = 1;
    sustain = sustainLevel;
    attackStep = 1.0 / attackSamples;
    decayStep = (1.0 - sustain) / decaySamples;
}

void Envelope::noteOn() {
    stage = "attack";
}

void Envelope::noteOff() {
    if (stage == "idle") return;
    stage = "release";
    releaseStep = level / releaseSamples;
}

double Envelope::next() {
    if (stage == "attack") {
        level = level + attackStep;
        if (level >= 1.0) {
            level = 1.0;
            stage = "decay";
        }
    } else if (stage == "decay") {
        level = level - decayStep;
        if (level <= sustain) {
            level = sustain;
            stage = "sustain";
        }
    } else if (stage == "release") {
        level = level - releaseStep;
        if (level <= 0.0) {
            level = 0.0;
            stage = "idle";
        }
    }
    return level;
}

void DelayLine::setup(int maxSamples) {
    buffer.assign(maxSamples + 2, 0.0);
    writePos = 0;
}

void DelayLine::write(double x) {
    buffer[writePos] = x;
    writePos = writePos + 1;
    if (writePos == (int)buffer.size()) writePos = 0;
}

double DelayLine::read(double delaySamples) {
    int size = (int)buffer.size();
    if (delaySamples < 1.0) delaySamples = 1.0;
    if (delaySamples > size - 1) delaySamples = size - 1;
    double position = writePos - delaySamples;
    if (position < 0) position = position + size;
    int i0 = (int)position;
    int i1 = i0 + 1;
    if (i1 == size) i1 = 0;
    double frac = position - i0;
    return buffer[i0] * (1.0 - frac) + buffer[i1] * frac;
}

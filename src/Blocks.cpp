#include "Block.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include "WavFile.h"

bool isKnownType(std::string type) {
    std::vector<std::string> known = {"gain", "fir", "iir", "tf", "eq", "reverb", "convolution", "analyzer",
                                      "compressor", "limiter", "tremolo", "delay", "chorus", "osc", "synth"};
    for (int i = 0; i < (int)known.size(); i++) {
        if (known[i] == type) return true;
    }
    return false;
}

double number(Block& block, std::string key, double defaultValue) {
    if (block.params.count(key) == 0 || block.params[key] == "") return defaultValue;
    return std::atof(block.params[key].c_str());
}

std::string text(Block& block, std::string key, std::string defaultValue) {
    if (block.params.count(key) == 0 || block.params[key] == "") return defaultValue;
    return block.params[key];
}

void addSmoother(Block& block, std::string key, double defaultValue) {
    Smoother s;
    s.setTarget(number(block, key, defaultValue));
    s.setup(block.sampleRate, 50.0);
    block.smooth[key] = s;
}

void runFilters(Block& block, int frames) {
    for (int c = 0; c < block.channels; c++) {
        for (int i = 0; i < frames; i++) {
            double x = block.output.data[c][i];
            for (int f = 0; f < (int)block.filters.size(); f++) {
                x = block.filters[f].process(x, c);
            }
            block.output.data[c][i] = x;
        }
    }
}

void setupGain(Block& block) {
    addSmoother(block, "gain", 0.0);
}

void processGain(Block& block, int frames) {
    Smoother& gain = block.smooth["gain"];
    for (int i = 0; i < frames; i++) {
        double g = dbToGain(gain.next());
        for (int c = 0; c < block.channels; c++) {
            block.output.data[c][i] = block.output.data[c][i] * g;
        }
    }
}

void setupFir(Block& block) {
    std::string kind = text(block, "type", "lowpass");
    int taps = (int)number(block, "taps", 101);
    std::vector<double> h = designFir(kind, block.sampleRate, number(block, "freq", 1000), number(block, "freq2", 4000), taps);
    if (h.empty()) {
        std::cout << "warning: " << block.name << " has unknown fir type " << kind << ", audio passes unchanged" << std::endl;
        h = {1.0};
    }
    Filter filter;
    filter.setCoefficients(h, {1.0});
    filter.reset(block.channels);
    block.filters.push_back(filter);
}

bool updateIir(Block& block) {
    Filter& filter = block.filters[0];
    bool ok = designBiquad(text(block, "type", "lowpass"), block.sampleRate, block.smooth["freq"].current,
                           number(block, "q", 0.707), block.smooth["gain"].current, filter.b, filter.a);
    filter.normalize();
    return ok;
}

void setupIir(Block& block) {
    addSmoother(block, "freq", 1000.0);
    addSmoother(block, "gain", 0.0);
    Filter filter;
    block.filters.push_back(filter);
    if (!updateIir(block)) {
        std::cout << "warning: " << block.name << " has unknown iir type, audio passes unchanged" << std::endl;
    }
    block.filters[0].reset(block.channels);
}

void processIir(Block& block, int frames) {
    Smoother& freq = block.smooth["freq"];
    Smoother& gain = block.smooth["gain"];
    for (int i = 0; i < frames; i++) {
        freq.next();
        gain.next();
    }
    updateIir(block);
    runFilters(block, frames);
}

void setupTf(Block& block) {
    std::vector<double> b;
    std::vector<double> a;
    for (int k = 0; k < 10; k++) {
        b.push_back(number(block, "b" + std::to_string(k), 0.0));
        double defaultA = 0.0;
        if (k == 0) defaultA = 1.0;
        a.push_back(number(block, "a" + std::to_string(k), defaultA));
    }
    while (b.size() > 1 && b.back() == 0.0) b.pop_back();
    while (a.size() > 1 && a.back() == 0.0) a.pop_back();
    if (a[0] == 0.0) {
        std::cout << "warning: " << block.name << " has a0 = 0, using a0 = 1" << std::endl;
        a[0] = 1.0;
    }
    Filter filter;
    filter.setCoefficients(b, a);
    filter.reset(block.channels);
    block.filters.push_back(filter);
}

void updateEq(Block& block) {
    Filter& low = block.filters[0];
    Filter& mid = block.filters[1];
    Filter& high = block.filters[2];
    designBiquad("lowshelf", block.sampleRate, number(block, "lowfreq", 200), 0.707, block.smooth["low"].current, low.b, low.a);
    low.normalize();
    designBiquad("peak", block.sampleRate, number(block, "midfreq", 1000), number(block, "midq", 1.0), block.smooth["mid"].current, mid.b, mid.a);
    mid.normalize();
    designBiquad("highshelf", block.sampleRate, number(block, "highfreq", 4000), 0.707, block.smooth["high"].current, high.b, high.a);
    high.normalize();
}

void setupEq(Block& block) {
    addSmoother(block, "low", 0.0);
    addSmoother(block, "mid", 0.0);
    addSmoother(block, "high", 0.0);
    block.filters.assign(3, Filter());
    updateEq(block);
    for (int f = 0; f < 3; f++) block.filters[f].reset(block.channels);
}

void processEq(Block& block, int frames) {
    Smoother& low = block.smooth["low"];
    Smoother& mid = block.smooth["mid"];
    Smoother& high = block.smooth["high"];
    for (int i = 0; i < frames; i++) {
        low.next();
        mid.next();
        high.next();
    }
    updateEq(block);
    runFilters(block, frames);
}

void makeReverb(Block& block, AudioBuffer& ir) {
    double decay = number(block, "decay", 1.0);
    int length = (int)(decay * block.sampleRate);
    if (length < 1) length = 1;
    ir.resize(2, length);
    std::srand(1234);
    double energy = 0.0;
    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < length; i++) {
            double noise = 2.0 * std::rand() / RAND_MAX - 1.0;
            ir.data[c][i] = noise * std::exp(-6.9 * i / length);
            energy = energy + ir.data[c][i] * ir.data[c][i];
        }
    }
    double scale = 1.0 / std::sqrt(energy / 2.0);
    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < length; i++) {
            ir.data[c][i] = ir.data[c][i] * scale;
        }
    }
}

void setupReverb(Block& block) {
    AudioBuffer ir;
    int irRate = 0;
    std::string file = text(block, "ir", "");
    if (file != "" && readWav(file, ir, irRate)) {
        if (irRate != (int)block.sampleRate) {
            std::cout << "warning: " << file << " is " << irRate << " Hz but the audio is " << (int)block.sampleRate << " Hz" << std::endl;
        }
    } else {
        if (file != "") std::cout << "warning: cannot read " << file << ", using a generated reverb" << std::endl;
        makeReverb(block, ir);
    }
    block.convolver.setup(ir, block.blockSize, block.channels);
}

void processReverb(Block& block, int frames) {
    block.convolver.process(block.output, frames, block.channels, number(block, "mix", 0.3));
}

void processCompressor(Block& block, int frames) {
    bool limiter = (block.type == "limiter");
    double threshold = -20.0;
    double ratio = 4.0;
    double attackMs = 10.0;
    double releaseMs = 100.0;
    if (limiter) {
        threshold = -1.0;
        ratio = 20.0;
        attackMs = 1.0;
        releaseMs = 50.0;
    }
    threshold = number(block, "threshold", threshold);
    ratio = number(block, "ratio", ratio);
    attackMs = number(block, "attack", attackMs);
    releaseMs = number(block, "release", releaseMs);
    double makeup = number(block, "makeup", 0.0);
    double attackCoeff = std::exp(-1000.0 / (attackMs * block.sampleRate));
    double releaseCoeff = std::exp(-1000.0 / (releaseMs * block.sampleRate));
    double ceiling = dbToGain(threshold);

    for (int i = 0; i < frames; i++) {
        double level = 0.0;
        for (int c = 0; c < block.channels; c++) {
            if (std::fabs(block.output.data[c][i]) > level) level = std::fabs(block.output.data[c][i]);
        }
        if (level > block.follower) {
            block.follower = attackCoeff * block.follower + (1.0 - attackCoeff) * level;
        } else {
            block.follower = releaseCoeff * block.follower + (1.0 - releaseCoeff) * level;
        }

        double levelDb = gainToDb(block.follower);
        double reductionDb = 0.0;
        if (levelDb > threshold) {
            double outputDb = threshold + (levelDb - threshold) / ratio;
            reductionDb = outputDb - levelDb;
        }
        if (reductionDb < block.maxReduction) block.maxReduction = reductionDb;

        double gain = dbToGain(reductionDb + makeup);
        for (int c = 0; c < block.channels; c++) {
            double y = block.output.data[c][i] * gain;
            if (limiter && y > ceiling) y = ceiling;
            if (limiter && y < -ceiling) y = -ceiling;
            block.output.data[c][i] = y;
        }
    }
}

void setupTremolo(Block& block) {
    block.osc.wave = text(block, "wave", "sine");
    addSmoother(block, "depth", 0.5);
}

void processTremolo(Block& block, int frames) {
    Smoother& depth = block.smooth["depth"];
    block.osc.setFrequency(number(block, "rate", 5.0), block.sampleRate);
    for (int i = 0; i < frames; i++) {
        double wave = block.osc.next();
        double d = depth.next();
        double gain = 1.0 - d * (0.5 - 0.5 * wave);
        for (int c = 0; c < block.channels; c++) {
            block.output.data[c][i] = block.output.data[c][i] * gain;
        }
    }
}

void setupDelay(Block& block, double maxSeconds) {
    block.lines.assign(block.channels, DelayLine());
    for (int c = 0; c < block.channels; c++) {
        block.lines[c].setup((int)(maxSeconds * block.sampleRate));
    }
}

void processDelay(Block& block, int frames) {
    double delaySamples = number(block, "time", 350) * block.sampleRate / 1000.0;
    double feedback = number(block, "feedback", 0.4);
    double mix = number(block, "mix", 0.3);
    for (int c = 0; c < block.channels; c++) {
        for (int i = 0; i < frames; i++) {
            double x = block.output.data[c][i];
            double delayed = block.lines[c].read(delaySamples);
            block.lines[c].write(x + feedback * delayed);
            block.output.data[c][i] = (1.0 - mix) * x + mix * delayed;
        }
    }
}

void processChorus(Block& block, int frames) {
    double baseMs = number(block, "delay", 15.0);
    double depthMs = number(block, "depth", 3.0);
    double mix = number(block, "mix", 0.5);
    block.osc.setFrequency(number(block, "rate", 0.8), block.sampleRate);
    for (int i = 0; i < frames; i++) {
        double wave = block.osc.next();
        for (int c = 0; c < block.channels; c++) {
            double sway = wave;
            if (c % 2 == 1) sway = -wave;
            double delay = (baseMs + depthMs * sway) * block.sampleRate / 1000.0;
            double x = block.output.data[c][i];
            double delayed = block.lines[c].read(delay);
            block.lines[c].write(x);
            block.output.data[c][i] = (1.0 - mix) * x + mix * delayed;
        }
    }
}

void setupOsc(Block& block) {
    block.osc.wave = text(block, "wave", "sine");
    addSmoother(block, "freq", 440.0);
}

void processOsc(Block& block, int frames) {
    Smoother& freq = block.smooth["freq"];
    double level = dbToGain(number(block, "level", -12));
    for (int i = 0; i < frames; i++) {
        block.osc.setFrequency(freq.next(), block.sampleRate);
        double v = block.osc.next() * level;
        for (int c = 0; c < block.channels; c++) {
            block.output.data[c][i] = block.output.data[c][i] + v;
        }
    }
}

void setupSynth(Block& block) {
    block.osc.wave = text(block, "wave", "saw");
    block.env.setup(block.sampleRate, number(block, "attack", 10), number(block, "decay", 100),
                    number(block, "sustain", 0.7), number(block, "release", 200));
    for (int k = 1; k <= 32; k++) {
        std::string key = "n" + std::to_string(k);
        if (block.params.count(key) == 0) break;
        block.notes.push_back((int)number(block, key, 0));
    }
}

void processSynth(Block& block, int frames) {
    long long stepSamples = (long long)(number(block, "step", 0.25) * block.sampleRate);
    if (stepSamples < 1) stepSamples = 1;
    long long gateSamples = (long long)(number(block, "length", 0.8) * stepSamples);
    double level = dbToGain(number(block, "level", -12));
    long long noteCount = (long long)block.notes.size();

    for (int i = 0; i < frames; i++) {
        long long position = block.counter % stepSamples;
        if (noteCount > 0 && position == 0) {
            int note = block.notes[(block.counter / stepSamples) % noteCount];
            if (note > 0) {
                block.osc.setFrequency(noteToFrequency(note), block.sampleRate);
                block.env.noteOn();
            }
        }
        if (position == gateSamples) block.env.noteOff();
        double v = block.osc.next() * block.env.next() * level;
        for (int c = 0; c < block.channels; c++) {
            block.output.data[c][i] = block.output.data[c][i] + v;
        }
        block.counter++;
    }
}

void setupBlock(Block& block) {
    std::string t = block.type;
    if (t == "gain") setupGain(block);
    else if (t == "fir") setupFir(block);
    else if (t == "iir") setupIir(block);
    else if (t == "tf") setupTf(block);
    else if (t == "eq") setupEq(block);
    else if (t == "reverb" || t == "convolution") setupReverb(block);
    else if (t == "analyzer") block.meter.setup((int)number(block, "size", 8192));
    else if (t == "tremolo") setupTremolo(block);
    else if (t == "delay") setupDelay(block, 2.0);
    else if (t == "chorus") setupDelay(block, 0.1);
    else if (t == "osc") setupOsc(block);
    else if (t == "synth") setupSynth(block);
}

void processBlock(Block& block, int frames) {
    std::string t = block.type;
    if (t == "gain") processGain(block, frames);
    else if (t == "fir" || t == "tf") runFilters(block, frames);
    else if (t == "iir") processIir(block, frames);
    else if (t == "eq") processEq(block, frames);
    else if (t == "reverb" || t == "convolution") processReverb(block, frames);
    else if (t == "analyzer") block.meter.add(block.output, frames, block.channels);
    else if (t == "compressor" || t == "limiter") processCompressor(block, frames);
    else if (t == "tremolo") processTremolo(block, frames);
    else if (t == "delay") processDelay(block, frames);
    else if (t == "chorus") processChorus(block, frames);
    else if (t == "osc") processOsc(block, frames);
    else if (t == "synth") processSynth(block, frames);
}

void changeBlock(Block& block, std::string key, double value) {
    if (block.smooth.count(key) > 0) {
        block.smooth[key].setTarget(value);
    } else {
        block.params[key] = std::to_string(value);
    }
}

void finishBlock(Block& block) {
    if (block.type == "compressor" || block.type == "limiter") {
        std::cout << "[" << block.name << "] max gain reduction " << block.maxReduction << " dB" << std::endl;
    }
    if (block.type == "analyzer") {
        block.meter.report(block.name, text(block, "file", "spectrum.csv"), block.sampleRate);
    }
}

bool isLinearFilter(Block& block) {
    std::string t = block.type;
    return t == "fir" || t == "iir" || t == "tf" || t == "eq";
}

std::complex<double> blockResponse(Block& block, double freq) {
    std::complex<double> h = 1.0;
    for (int f = 0; f < (int)block.filters.size(); f++) {
        h = h * block.filters[f].response(freq, block.sampleRate);
    }
    return h;
}

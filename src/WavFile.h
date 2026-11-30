#pragma once
#include <string>
#include "AudioBuffer.h"

bool readWav(std::string path, AudioBuffer& audio, int& sampleRate);
bool writeWav(std::string path, AudioBuffer& audio, int sampleRate);

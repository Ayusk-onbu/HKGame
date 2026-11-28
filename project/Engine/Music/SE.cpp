#include "SE.h"

void SE::LoadWAVE(const std::string& filename) {
	Unload();
	data_ = Audio::LoadWave(filename);
}

void SE::Play() {
	// ループなし(false)で再生
	Audio::PlaySoundData(data_, volume_, false);
}

void SE::SetVolume(float volume) {
	volume_ = volume;
}

void SE::Unload() {
	Audio::UnloadSoundData(data_);
}
#include "SE.h"

void SE::Load(const std::string& filename) {
	Unload();
	data_ = Audio::LoadAudio(filename);
}

void SE::Play() {
	IXAudio2SourceVoice* voice = Audio::PlaySoundData(data_, volume_ * masterVolume_, false);
	if (voice) {
		activeVoices_.push_back(voice);
	}
}

void SE::Update() {
	activeVoices_.erase(
		std::remove_if(activeVoices_.begin(), activeVoices_.end(), [](IXAudio2SourceVoice* voice) {
			if (!voice) return true;
			XAUDIO2_VOICE_STATE state{};
			voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
			if (state.BuffersQueued == 0) {
				voice->DestroyVoice();
				return true;
			}
			return false;
			}),
		activeVoices_.end()
	);
}

void SE::StopAll() {
	for (auto* voice : activeVoices_) {
		if (voice) {
			voice->Stop();
			voice->DestroyVoice();
		}
	}
	activeVoices_.clear();
}

void SE::SetVolume(float volume) {
	volume_ = volume;
}

void SE::SetMasterVolume(float masterVolume) {
	masterVolume_ = masterVolume;
}

void SE::Unload() {
	StopAll();
	Audio::UnloadSoundData(data_);
}
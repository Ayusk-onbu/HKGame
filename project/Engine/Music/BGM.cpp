#include "BGM.h"

void BGM::Load(const std::string& filename) {
	Unload();
	data_ = Audio::LoadAudio(filename);
}

void BGM::Play(bool loop) {
	Stop();
	pSourceVoice_ = Audio::PlaySoundData(data_, volume_ * masterVolume_, loop);
	isPlaying_ = (pSourceVoice_ != nullptr);
}

void BGM::Stop() {
	if (pSourceVoice_) {
		pSourceVoice_->Stop();
		pSourceVoice_->DestroyVoice();
		pSourceVoice_ = nullptr;
	}
	isPlaying_ = false;
}

void BGM::Pause() {
	if (pSourceVoice_ && isPlaying_) {
		pSourceVoice_->Stop();
		isPlaying_ = false;
	}
}

void BGM::Resume() {
	if (pSourceVoice_ && !isPlaying_) {
		pSourceVoice_->Start();
		isPlaying_ = true;
	}
}

void BGM::SetVolume(float volume) {
	volume_ = volume;
	ApplyVolume();
}

void BGM::SetMasterVolume(float masterVolume) {
	masterVolume_ = masterVolume;
	ApplyVolume();
}

void BGM::ApplyVolume() {
	if (pSourceVoice_) {
		pSourceVoice_->SetVolume(volume_ * masterVolume_);
	}
}

void BGM::Unload() {
	Stop();
	Audio::UnloadSoundData(data_);
}
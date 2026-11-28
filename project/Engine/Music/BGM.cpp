#include "BGM.h"

void BGM::Play(const std::string& filename) {
	Unload(); // 既に別のBGMが読み込まれていれば解放
	data_ = Audio::LoadWave(filename);
	// 基底クラスの関数経由でループ再生を開始
	pSourceVoice_ = Audio::PlaySoundData(data_, volume_, true);
}

void BGM::Stop() {
	if (pSourceVoice_) {
		pSourceVoice_->Stop();
	}
}

void BGM::SetVolume(float volume) {
	volume_ = volume;
	if (pSourceVoice_) {
		pSourceVoice_->SetVolume(volume_);
	}
}

void BGM::Unload() {
	if (pSourceVoice_) {
		pSourceVoice_->Stop();
		pSourceVoice_->DestroyVoice();
		pSourceVoice_ = nullptr;
	}
	Audio::UnloadSoundData(data_);
}
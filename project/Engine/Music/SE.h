#pragma once
#include "Audio.h"

class SE : public Audio {
public:
	void Load(const std::string& filename);
	void LoadWAVE(const std::string& filename) { Load(filename); } // 既存呼び出し互換用
	void Play();
	void StopAll();
	void Update(); // 再生が終わったボイスを解放
	void SetVolume(float volume);
	void SetMasterVolume(float masterVolume);
	void Unload();

private:
	SoundData data_{};
	std::vector<IXAudio2SourceVoice*> activeVoices_;
	float volume_ = 1.0f;
	float masterVolume_ = 1.0f;
};
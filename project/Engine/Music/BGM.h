#pragma once
#include "Audio.h"

class BGM : public Audio
{
public:
	void Load(const std::string& filename);
	void Play(bool loop = true);
	void Stop();
	void Pause();
	void Resume();
	void SetVolume(float volume);
	void SetMasterVolume(float masterVolume);
	void Unload();
	bool IsPlaying() const { return isPlaying_; }

private:
	void ApplyVolume();

	IXAudio2SourceVoice* pSourceVoice_ = nullptr;
	SoundData data_{};
	float volume_ = 1.0f;
	float masterVolume_ = 1.0f;
	bool isPlaying_ = false;
};


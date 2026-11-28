#pragma once
#include "Audio.h"

class BGM : public Audio
{
public:
	void Play(const std::string& filename);
	void Stop();
	void SetVolume(float volume);
	void Unload();

private:
	IXAudio2SourceVoice* pSourceVoice_ = nullptr;
	SoundData data_{};
	float volume_ = 1.0f;
};


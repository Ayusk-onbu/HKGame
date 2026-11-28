#pragma once
#include "Audio.h"

class SE : public Audio
{
public:
	void Unload();
	void LoadWAVE(const std::string& filename);
	void Play();
	void SetVolume(float volume);

private:
	SoundData data_{};
	float volume_ = 1.0f;
};


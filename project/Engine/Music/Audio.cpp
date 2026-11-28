#include "Audio.h"
#include "iostream"

#pragma comment(lib,"xaudio2.lib")
#pragma comment(lib, "Mf.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "Mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

// 指揮者
Microsoft::WRL::ComPtr<IXAudio2> Audio::xAudio2_;
// スピーカー
IXAudio2MasteringVoice* Audio::masterVoice_ = nullptr;

void Audio::Initialize() {
	HRESULT hr;
	hr = XAudio2Create(&xAudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR);
	assert(SUCCEEDED(hr));
	hr = xAudio2_->CreateMasteringVoice(&masterVoice_);
	assert(SUCCEEDED(hr));
}

void Audio::Finalize() {
	if (masterVoice_) {
		masterVoice_->DestroyVoice();
		masterVoice_ = nullptr;
	}
	xAudio2_.Reset();
}

void Audio::UnloadSoundData(SoundData& soundData) {
	if (soundData.pBuffer != nullptr) {
		delete[] soundData.pBuffer;
		soundData.pBuffer = nullptr;
	}
	soundData.bufferSize = 0;
	soundData.wfex = {};
}

IXAudio2SourceVoice* Audio::PlaySoundData(const SoundData& soundData, float volume, bool loop) {
	if (!xAudio2_ || !soundData.pBuffer) {
		return nullptr;
	}

	IXAudio2SourceVoice* pSourceVoice = nullptr;
	HRESULT result = xAudio2_->CreateSourceVoice(&pSourceVoice, &soundData.wfex);
	assert(SUCCEEDED(result));

	XAUDIO2_BUFFER buf{};
	buf.pAudioData = soundData.pBuffer;
	buf.AudioBytes = soundData.bufferSize;
	buf.Flags = XAUDIO2_END_OF_STREAM;
	buf.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : XAUDIO2_NO_LOOP_REGION;

	result = pSourceVoice->SubmitSourceBuffer(&buf);
	assert(SUCCEEDED(result));

	pSourceVoice->SetVolume(volume);
	result = pSourceVoice->Start();
	assert(SUCCEEDED(result));

	return pSourceVoice;
}

SoundData Audio::LoadWave(const std::string& filename) {
	std::ifstream file;
	file.open(filename, std::ios_base::binary);
	assert(file.is_open());

	RiffHeader riff;
	file.read((char*)&riff, sizeof(riff));
	if (strncmp(riff.chunk.id, "RIFF", 4) != 0) {
		assert(0);
	}
	if (strncmp(riff.type, "WAVE", 4) != 0) {
		assert(0);
	}

	FormatChunk format = {};
	file.read((char*)&format, sizeof(ChunkHeader));
	if (strncmp(format.chunk.id, "fmt ", 4) != 0) {
		assert(0);
	}
	assert(format.chunk.size <= sizeof(format.fmt));
	file.read((char*)&format.fmt, format.chunk.size);

	ChunkHeader data;
	file.read((char*)&data, sizeof(data));
	if (strncmp(data.id, "JUNK", 4) == 0) {
		file.seekg(data.size, std::ios_base::cur);
		file.read((char*)&data, sizeof(data));
	}
	if (strncmp(data.id, "data", 4) != 0) {
		assert(0);
	}

	char* pBuffer = new char[data.size];
	file.read(pBuffer, data.size);
	file.close();

	SoundData soundData = {};
	soundData.wfex = format.fmt;
	soundData.pBuffer = reinterpret_cast<BYTE*>(pBuffer);
	soundData.bufferSize = data.size;

	return soundData;
}

const SoundData MediaAudioDecoder::DecodeAudioFile(const std::wstring& filePath)
{
	// （ここは元の実装のままで変更なし）
	Microsoft::WRL::ComPtr<IMFSourceReader> sourceReader;
	Microsoft::WRL::ComPtr<IMFMediaType> audioTypeOut;

	MFStartup(MF_VERSION);

	HRESULT hr = MFCreateSourceReaderFromURL(filePath.c_str(), nullptr, &sourceReader);
	if (FAILED(hr)) throw std::runtime_error("Failed to create source reader");

	MFCreateMediaType(&audioTypeOut);
	audioTypeOut->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	audioTypeOut->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
	sourceReader->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, audioTypeOut.Get());

	Microsoft::WRL::ComPtr<IMFMediaType> nativeType;
	sourceReader->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &nativeType);

	WAVEFORMATEX* pWaveFormat = nullptr;
	UINT32 size = 0;
	MFCreateWaveFormatExFromMFMediaType(nativeType.Get(), &pWaveFormat, &size);

	std::vector<BYTE> pcmBuffer;
	DWORD streamIndex, flags;
	LONGLONG timestamp;
	Microsoft::WRL::ComPtr<IMFSample> sample;
	while (true)
	{
		hr = sourceReader->ReadSample(
			(DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,
			0, &streamIndex, &flags, &timestamp, &sample);

		if (FAILED(hr)) break;
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
		if (!sample) continue;

		Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;
		sample->ConvertToContiguousBuffer(&buffer);

		BYTE* audioData = nullptr;
		DWORD maxLength = 0, currentLength = 0;
		buffer->Lock(&audioData, &maxLength, &currentLength);

		pcmBuffer.insert(pcmBuffer.end(), audioData, audioData + currentLength);

		buffer->Unlock();
	}

	SoundData soundData{};
	soundData.wfex = *pWaveFormat;
	soundData.bufferSize = static_cast<UINT32>(pcmBuffer.size());
	soundData.pBuffer = new BYTE[soundData.bufferSize];
	memcpy(soundData.pBuffer, pcmBuffer.data(), soundData.bufferSize);

	CoTaskMemFree(pWaveFormat);
	return soundData;
}
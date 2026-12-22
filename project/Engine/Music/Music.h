#pragma once
#include "BGM.h"
#include "SE.h"

#include <unordered_map>

class Music {
public:
	enum class AudioActionType : int {
		PlaySE = 0,
		PlayBGM = 1,
		StopBGM = 2,
		PauseBGM = 3,
		ResumeBGM = 4
	};

	struct AudioEventLink {
		std::string triggerEvent; // 発火元イベント（例: "Title_OnPressStart", "GameEvent_0"）
		AudioActionType action = AudioActionType::PlaySE;
		std::string audioName;    // 再生する BGM または SE 名（拡張子なし）
		bool loop = true;         // BGM 用ループ設定
		uint64_t listenerId = 0;  // EventManager 購読ID
	};

public:
	static Music* GetInstance() {
		if (instance_ == nullptr) {
			instance_ = std::make_unique<Music>();
		}
		return instance_.get();
	}
	void ReleaseInstance() { instance_.reset(); }

public:
	void Initialize();
	void Update();
	void UnLoad();
	void BindEvents();

	// =========================================================
	// 1. フォルダ自動スキャン（ファイル名ハードコーディング不要）
	// =========================================================
	// 指定フォルダ配下を再帰スキャンし、パスに "BGM" を含むものは BGM、それ以外は SE として自動登録
	void LoadDirectory(const std::string& rootDirectory);
	// 任意フォルダ内の全音声を強制的に BGM として一括登録
	void LoadBGMDirectory(const std::string& directory, bool recursive = true);
	// 任意フォルダ内の全音声を強制的に SE として一括登録
	void LoadSEDirectory(const std::string& directory, bool recursive = true);

	// 個別ロード（内部または手動追加用）
	std::string LoadBGM(const std::string& filename, const std::string& path = "Assets/Audio/BGM");
	std::string LoadSE(const std::string& filename, const std::string& path = "Assets/Audio/SE");

	// =========================================================
	// 2. イベント → 音声の外部紐づけ（再生場所ハードコーディング不要）
	// =========================================================
	void AddEventLink(const std::string& triggerEvent, AudioActionType action, const std::string& audioName = "", bool loop = true);
	void RemoveEventLink(size_t index);
	void ClearEventLinks();
	bool SaveEventLinks(const std::string& filepath = "Assets/Audio/audio_links.cfg") const;
	bool LoadEventLinks(const std::string& filepath = "Assets/Audio/audio_links.cfg");

	// =========================================================
	// 3. 再生・音量コントロール
	// =========================================================
	void PlayBGM(const std::string& name, bool loop = true);
	void StopBGM();
	void PauseBGM();
	void ResumeBGM();
	void SetBGMVolume(float volume);
	float GetBGMVolume() const { return bgmMasterVolume_; }
	BGM* GetBGM(const std::string& name);
	std::vector<std::string> GetBGMNames() const;

	void PlaySE(const std::string& name);
	void SetSEVolume(float volume);
	float GetSEVolume() const { return seMasterVolume_; }
	SE* GetSE(const std::string& name);
	std::vector<std::string> GetSENames() const;

	// ImGui 統合ウィンドウ（一覧試聴・音量調整・イベント紐づけ編集・保存）
	void DrawDebugWindow(bool* pOpen = nullptr);
	// Inspector 用：ロード済み SE を一覧選択＆試聴できるピッカー
	bool DrawSEPicker(const char* label, std::string& targetSE);

private:
	static bool IsSupportedAudioExtension(const std::string& extLower);
	void RegisterLinkListener(AudioEventLink& link);
	void UnregisterLinkListener(AudioEventLink& link);

private:
	static std::unique_ptr<Music> instance_;

	std::unordered_map<std::string, std::unique_ptr<BGM>> bgms_;
	std::unordered_map<std::string, std::unique_ptr<SE>> SEs_;
	std::string currentBgmName_;

	float bgmMasterVolume_ = 0.8f;
	float seMasterVolume_ = 0.8f;

	std::vector<std::pair<std::string, uint64_t>> eventSubscriptions_;
	std::vector<AudioEventLink> eventLinks_;
	std::string linkConfigPath_ = "Assets/Audio/audio_links.cfg";
};
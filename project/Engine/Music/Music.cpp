#include "Music.h"
#include "Trigonometric.h"
#include "EventManager.h"
#include "DataBindingHub.h"
#include "ImGuiManager.h"
#include "FileSystem.h"
#include <memory>
#include <algorithm>

namespace fs = std::filesystem;

std::unique_ptr<Music> Music::instance_ = nullptr;

bool Music::IsSupportedAudioExtension(const std::string& extLower) {
	return extLower == ".wav" || extLower == ".mp3" ||
		extLower == ".m4a" || extLower == ".aac" ||
		extLower == ".wma" || extLower == ".flac";
}

void Music::Initialize() {
	Audio::Initialize();
	BindEvents();
}

void Music::Update() {
	for (auto& [name, se] : SEs_) {
		se->Update();
	}

	auto* hub = DataBindingHub::GetInstance();
	if (hub) {
		float hubBgm = hub->GetFloat("Audio.BGM", bgmMasterVolume_);
		if (hubBgm != bgmMasterVolume_) {
			SetBGMVolume(hubBgm);
		}
		float hubSe = hub->GetFloat("Audio.SE", seMasterVolume_);
		if (hubSe != seMasterVolume_) {
			SetSEVolume(hubSe);
		}
	}
}

void Music::UnLoad() {
	ClearEventLinks();

	auto* ev = EventManager::GetInstance();
	if (ev) {
		for (const auto& [eventName, id] : eventSubscriptions_) {
			ev->Unsubscribe(eventName, id);
		}
	}
	eventSubscriptions_.clear();

	for (auto& [name, bgm] : bgms_) {
		bgm->Unload();
	}
	bgms_.clear();
	currentBgmName_.clear();

	for (auto& [name, se] : SEs_) {
		se->Unload();
	}
	SEs_.clear();

	Audio::Finalize();
}

void Music::BindEvents() {
	auto* ev = EventManager::GetInstance();
	auto* hub = DataBindingHub::GetInstance();

	if (hub) {
		hub->SetValue("Audio.BGM", bgmMasterVolume_);
		hub->SetValue("Audio.SE", seMasterVolume_);

		auto bindVolumeSetter = [hub](const std::string& key, auto setVolFn) {
			hub->BindSetter(key, [setVolFn](const BoundValue& val) {
				if (const float* pf = std::get_if<float>(&val)) {
					setVolFn(*pf);
				}
				else if (const int* pi = std::get_if<int>(&val)) {
					setVolFn(static_cast<float>(*pi));
				}
				});
			};

		bindVolumeSetter("Audio.BGM", [this](float v) { SetBGMVolume(v); });
		bindVolumeSetter("Audio.SE", [this](float v) { SetSEVolume(v); });
	}

	if (!ev) return;

	auto subscribeAndTrack = [this, ev](const std::string& eventName, const std::string& desc, EventManager::DynamicCallback cb) {
		ev->RegisterEventDescription(eventName, desc);
		uint64_t id = ev->Subscribe(eventName, std::move(cb));
		eventSubscriptions_.emplace_back(eventName, id);
		};

	// UIComponent::TriggerUISound から飛んでくる "sound" キーを受け取る
	subscribeAndTrack("UI_PlaySound", "UI操作時の効果音再生 (payload: sound)", [this](const DynamicEventPayload& payload) {
		std::string name = payload.Get<std::string>("sound");
		if (name.empty()) {
			name = payload.Get<std::string>("name"); // 念のため "name" キーにも対応
		}
		if (!name.empty()) {
			PlaySE(name);
		}
		});

	subscribeAndTrack("Audio_PlaySE", "任意SE再生 (payload: name)", [this](const DynamicEventPayload& payload) {
		std::string name = payload.Get<std::string>("name");
		if (!name.empty()) PlaySE(name);
		});

	subscribeAndTrack("Audio_PlayBGM", "任意BGM再生 (payload: name)", [this](const DynamicEventPayload& payload) {
		std::string name = payload.Get<std::string>("name");
		if (!name.empty()) PlayBGM(name, true);
		});

	subscribeAndTrack("Audio_StopBGM", "再生中のBGMを停止", [this](const DynamicEventPayload&) {
		StopBGM();
		});

	subscribeAndTrack("Audio_PauseBGM", "再生中のBGMを一時停止", [this](const DynamicEventPayload&) {
		PauseBGM();
		});

	subscribeAndTrack("Audio_ResumeBGM", "一時停止中のBGMを再開", [this](const DynamicEventPayload&) {
		ResumeBGM();
		});
}

// =========================================================
// ディレクトリ自動スキャン実装
// =========================================================

void Music::LoadDirectory(const std::string& rootDirectory) {
	fs::path rootPath(rootDirectory);
	if (!fs::exists(rootPath) || !fs::is_directory(rootPath)) {
		return;
	}

	for (const auto& entry : fs::recursive_directory_iterator(rootPath)) {
		if (!entry.is_regular_file()) continue;

		std::string ext = entry.path().extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
		if (!IsSupportedAudioExtension(ext)) continue;

		std::string filename = entry.path().filename().string();
		std::string parentDir = entry.path().parent_path().generic_string();

		// 親パスに "bgm" が含まれていれば BGM、それ以外は SE として自動分類
		std::string parentLower = parentDir;
		std::transform(parentLower.begin(), parentLower.end(), parentLower.begin(), ::tolower);

		if (parentLower.find("/bgm") != std::string::npos || parentLower.ends_with("bgm")) {
			LoadBGM(filename, parentDir);
		}
		else {
			LoadSE(filename, parentDir);
		}
	}
}

void Music::LoadBGMDirectory(const std::string& directory, bool recursive) {
	fs::path dirPath(directory);
	if (!fs::exists(dirPath) || !fs::is_directory(dirPath)) return;

	auto scanFile = [this](const fs::directory_entry& entry) {
		if (!entry.is_regular_file()) return;
		std::string ext = entry.path().extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
		if (IsSupportedAudioExtension(ext)) {
			LoadBGM(entry.path().filename().string(), entry.path().parent_path().generic_string());
		}
		};

	if (recursive) {
		for (const auto& entry : fs::recursive_directory_iterator(dirPath)) scanFile(entry);
	}
	else {
		for (const auto& entry : fs::directory_iterator(dirPath)) scanFile(entry);
	}
}

void Music::LoadSEDirectory(const std::string& directory, bool recursive) {
	fs::path dirPath(directory);
	if (!fs::exists(dirPath) || !fs::is_directory(dirPath)) return;

	auto scanFile = [this](const fs::directory_entry& entry) {
		if (!entry.is_regular_file()) return;
		std::string ext = entry.path().extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
		if (IsSupportedAudioExtension(ext)) {
			LoadSE(entry.path().filename().string(), entry.path().parent_path().generic_string());
		}
		};

	if (recursive) {
		for (const auto& entry : fs::recursive_directory_iterator(dirPath)) scanFile(entry);
	}
	else {
		for (const auto& entry : fs::directory_iterator(dirPath)) scanFile(entry);
	}
}

std::string Music::LoadBGM(const std::string& filename, const std::string& path) {
	std::string name = filename;
	remove_extension_in_place(name);

	if (bgms_.find(name) != bgms_.end()) {
		return name;
	}

	auto bgm = std::make_unique<BGM>();
	std::string filepath = path + "/" + filename;
	bgm->Load(filepath);
	bgm->SetMasterVolume(bgmMasterVolume_);
	bgms_.emplace(name, std::move(bgm));

	if (auto* ev = EventManager::GetInstance()) {
		std::string eventName = "BGM_Play_" + name;
		ev->RegisterEventDescription(eventName, "BGM再生: " + filename);
		uint64_t id = ev->Subscribe(eventName, [this, name](const DynamicEventPayload&) {
			PlayBGM(name, true);
			});
		eventSubscriptions_.emplace_back(eventName, id);
	}

	return name;
}

std::string Music::LoadSE(const std::string& filename, const std::string& path) {
	std::string name = filename;
	remove_extension_in_place(name);

	if (SEs_.find(name) != SEs_.end()) {
		return name;
	}

	auto se = std::make_unique<SE>();
	std::string filepath = path + "/" + filename;
	se->Load(filepath);
	se->SetMasterVolume(seMasterVolume_);
	SEs_.emplace(name, std::move(se));

	if (auto* ev = EventManager::GetInstance()) {
		std::string eventName = "SE_Play_" + name;
		ev->RegisterEventDescription(eventName, "SE再生: " + filename);
		uint64_t id = ev->Subscribe(eventName, [this, name](const DynamicEventPayload&) {
			PlaySE(name);
			});
		eventSubscriptions_.emplace_back(eventName, id);
	}

	return name;
}

// =========================================================
// イベント → 音声リンク（再生場所のハードコーディング排除）
// =========================================================

void Music::RegisterLinkListener(AudioEventLink& link) {
	auto* ev = EventManager::GetInstance();
	if (!ev || link.triggerEvent.empty()) return;

	AudioActionType action = link.action;
	std::string targetAudio = link.audioName;
	bool loop = link.loop;

	link.listenerId = ev->Subscribe(link.triggerEvent, [this, action, targetAudio, loop](const DynamicEventPayload&) {
		switch (action) {
		case AudioActionType::PlaySE:    PlaySE(targetAudio); break;
		case AudioActionType::PlayBGM:   PlayBGM(targetAudio, loop); break;
		case AudioActionType::StopBGM:   StopBGM(); break;
		case AudioActionType::PauseBGM:  PauseBGM(); break;
		case AudioActionType::ResumeBGM: ResumeBGM(); break;
		}
		});
}

void Music::UnregisterLinkListener(AudioEventLink& link) {
	auto* ev = EventManager::GetInstance();
	if (ev && link.listenerId != 0 && !link.triggerEvent.empty()) {
		ev->Unsubscribe(link.triggerEvent, link.listenerId);
	}
	link.listenerId = 0;
}

void Music::AddEventLink(const std::string& triggerEvent, AudioActionType action, const std::string& audioName, bool loop) {
	AudioEventLink link;
	link.triggerEvent = triggerEvent;
	link.action = action;
	link.audioName = audioName;
	link.loop = loop;
	RegisterLinkListener(link);
	eventLinks_.push_back(std::move(link));
}

void Music::RemoveEventLink(size_t index) {
	if (index >= eventLinks_.size()) return;
	UnregisterLinkListener(eventLinks_[index]);
	eventLinks_.erase(eventLinks_.begin() + index);
}

void Music::ClearEventLinks() {
	for (auto& link : eventLinks_) {
		UnregisterLinkListener(link);
	}
	eventLinks_.clear();
}

bool Music::SaveEventLinks(const std::string& filepath) const {
	fs::path p(filepath);
	if (p.has_parent_path()) {
		fs::create_directories(p.parent_path());
	}

	std::ofstream ofs(filepath);
	if (!ofs.is_open()) return false;

	for (const auto& link : eventLinks_) {
		if (link.triggerEvent.empty()) continue;
		ofs << link.triggerEvent << "\t"
			<< static_cast<int>(link.action) << "\t"
			<< (link.audioName.empty() ? "-" : link.audioName) << "\t"
			<< (link.loop ? 1 : 0) << "\n";
	}
	return true;
}

bool Music::LoadEventLinks(const std::string& filepath) {
	std::ifstream ifs(filepath);
	if (!ifs.is_open()) return false;

	ClearEventLinks();
	linkConfigPath_ = filepath;

	std::string line;
	while (std::getline(ifs, line)) {
		if (line.empty() || line[0] == '#') continue;
		std::istringstream iss(line);
		std::string trigger, audio;
		int actionInt = 0, loopInt = 1;
		if (std::getline(iss, trigger, '\t') && (iss >> actionInt)) {
			iss.ignore(1); // '\t'
			std::getline(iss, audio, '\t');
			iss >> loopInt;
			if (audio == "-") audio.clear();
			AddEventLink(trigger, static_cast<AudioActionType>(actionInt), audio, loopInt != 0);
		}
	}
	return true;
}

// =========================================================
// 再生・音量コントロール
// =========================================================

void Music::PlayBGM(const std::string& name, bool loop) {
	auto it = bgms_.find(name);
	if (it == bgms_.end()) return;
	if (currentBgmName_ == name && it->second->IsPlaying()) return;

	StopBGM();
	currentBgmName_ = name;
	it->second->SetMasterVolume(bgmMasterVolume_);
	it->second->Play(loop);
}

void Music::StopBGM() {
	if (!currentBgmName_.empty()) {
		auto it = bgms_.find(currentBgmName_);
		if (it != bgms_.end()) it->second->Stop();
		currentBgmName_.clear();
	}
}

void Music::PauseBGM() {
	auto it = bgms_.find(currentBgmName_);
	if (it != bgms_.end()) it->second->Pause();
}

void Music::ResumeBGM() {
	auto it = bgms_.find(currentBgmName_);
	if (it != bgms_.end()) it->second->Resume();
}

void Music::SetBGMVolume(float volume) {
	bgmMasterVolume_ = std::clamp(volume, 0.0f, 1.0f);
	for (auto& [name, bgm] : bgms_) {
		bgm->SetMasterVolume(bgmMasterVolume_);
	}
	if (auto* hub = DataBindingHub::GetInstance()) {
		hub->TrySetValue("Audio.BGM", bgmMasterVolume_);
	}
}

BGM* Music::GetBGM(const std::string& name) {
	auto it = bgms_.find(name);
	return (it != bgms_.end()) ? it->second.get() : nullptr;
}

std::vector<std::string> Music::GetBGMNames() const {
	std::vector<std::string> names;
	names.reserve(bgms_.size());
	for (const auto& [name, _] : bgms_) names.push_back(name);
	std::sort(names.begin(), names.end());
	return names;
}

void Music::PlaySE(const std::string& name) {
	auto it = SEs_.find(name);
	if (it == SEs_.end()) return;
	it->second->SetMasterVolume(seMasterVolume_);
	it->second->Play();
}

void Music::SetSEVolume(float volume) {
	seMasterVolume_ = std::clamp(volume, 0.0f, 1.0f);
	for (auto& [name, se] : SEs_) {
		se->SetMasterVolume(seMasterVolume_);
	}
	if (auto* hub = DataBindingHub::GetInstance()) {
		hub->TrySetValue("Audio.SE", seMasterVolume_);
	}
}

SE* Music::GetSE(const std::string& name) {
	auto it = SEs_.find(name);
	return (it != SEs_.end()) ? it->second.get() : nullptr;
}

std::vector<std::string> Music::GetSENames() const {
	std::vector<std::string> names;
	names.reserve(SEs_.size());
	for (const auto& [name, _] : SEs_) names.push_back(name);
	std::sort(names.begin(), names.end());
	return names;
}

// =========================================================
// ImGui デバッグ＆イベント紐づけエディタ
// =========================================================

void Music::DrawDebugWindow(bool* pOpen) {
#ifdef USE_IMGUI
	if (!ImGui::Begin("Music Server & Event Linker", pOpen)) {
		ImGui::End();
		return;
	}

	// 1. マスター音量
	float bgmVol = bgmMasterVolume_;
	if (ImGui::SliderFloat("BGM Master Volume", &bgmVol, 0.0f, 1.0f)) SetBGMVolume(bgmVol);
	float seVol = seMasterVolume_;
	if (ImGui::SliderFloat("SE Master Volume", &seVol, 0.0f, 1.0f)) SetSEVolume(seVol);

	ImGui::Separator();

	// 2. イベント → 音声 紐づけエディタ（コードレス設定）
	if (ImGui::CollapsingHeader("Event -> Audio Links (No-Code Triggers)", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Button("+ Add Link")) {
			AddEventLink("", AudioActionType::PlaySE, "", true);
		}
		ImGui::SameLine();
		if (ImGui::Button("Save Links")) {
			SaveEventLinks(linkConfigPath_);
		}
		ImGui::SameLine();
		if (ImGui::Button("Reload Links")) {
			LoadEventLinks(linkConfigPath_);
		}

		const char* actionLabels[] = { "Play SE", "Play BGM", "Stop BGM", "Pause BGM", "Resume BGM" };
		auto bgmNames = GetBGMNames();
		auto seNames = GetSENames();
		auto* ev = EventManager::GetInstance();

		for (size_t i = 0; i < eventLinks_.size(); ++i) {
			auto& link = eventLinks_[i];
			ImGui::PushID(static_cast<int>(i));

			bool needRebind = false;

			// 既存の EventManager::DrawEventPicker をそのまま利用！
			if (ev && ev->DrawEventPicker("Event", link.triggerEvent)) {
				needRebind = true;
			}

			int actionIdx = static_cast<int>(link.action);
			ImGui::SetNextItemWidth(110.0f);
			if (ImGui::Combo("##Action", &actionIdx, actionLabels, IM_ARRAYSIZE(actionLabels))) {
				link.action = static_cast<AudioActionType>(actionIdx);
				link.audioName.clear();
				needRebind = true;
			}

			// Play SE / Play BGM の場合はロード済みリストからコンボ選択
			if (link.action == AudioActionType::PlaySE || link.action == AudioActionType::PlayBGM) {
				ImGui::SameLine();
				const auto& list = (link.action == AudioActionType::PlayBGM) ? bgmNames : seNames;
				ImGui::SetNextItemWidth(180.0f);
				if (ImGui::BeginCombo("##AudioSelect", link.audioName.empty() ? "(Select Audio)" : link.audioName.c_str())) {
					for (const auto& candidate : list) {
						bool selected = (link.audioName == candidate);
						if (ImGui::Selectable(candidate.c_str(), selected)) {
							link.audioName = candidate;
							needRebind = true;
						}
					}
					ImGui::EndCombo();
				}
			}

			ImGui::SameLine();
			if (ImGui::SmallButton("X")) {
				RemoveEventLink(i);
				ImGui::PopID();
				break;
			}

			if (needRebind) {
				UnregisterLinkListener(link);
				RegisterLinkListener(link);
			}

			ImGui::PopID();
		}
	}

	ImGui::Separator();

	// 3. ロード済み BGM / SE 試聴リスト
	if (ImGui::CollapsingHeader("Loaded BGM List")) {
		if (ImGui::SmallButton("Stop BGM")) StopBGM();
		for (const auto& name : GetBGMNames()) {
			ImGui::PushID(("bgm_" + name).c_str());
			if (ImGui::SmallButton("Play")) PlayBGM(name, true);
			ImGui::SameLine();
			bool isCurrent = (currentBgmName_ == name && GetBGM(name)->IsPlaying());
			if (isCurrent) {
				ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "[Playing] %s", name.c_str());
			}
			else {
				ImGui::TextUnformatted(name.c_str());
			}
			ImGui::PopID();
		}
	}

	if (ImGui::CollapsingHeader("Loaded SE List")) {
		for (const auto& name : GetSENames()) {
			ImGui::PushID(("se_" + name).c_str());
			if (ImGui::SmallButton("Play")) PlaySE(name);
			ImGui::SameLine();
			ImGui::TextUnformatted(name.c_str());
			ImGui::PopID();
		}
	}

	ImGui::End();
#endif
}

bool Music::DrawSEPicker(const char* label, std::string& targetSE) {
#ifdef USE_IMGUI
	bool changed = false;
	ImGui::PushID(label);

	char inputBuf[128]{};
	strncpy_s(inputBuf, targetSE.c_str(), sizeof(inputBuf) - 1);
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
	if (ImGui::InputText(label, inputBuf, sizeof(inputBuf))) {
		targetSE = inputBuf;
		changed = true;
	}

	ImGui::SameLine();
	if (ImGui::Button("Select...")) {
		ImGui::OpenPopup("SEPickerPopup");
	}

	// その場で試聴できる再生ボタン
	ImGui::SameLine();
	if (ImGui::Button(">") && !targetSE.empty()) {
		PlaySE(targetSE);
	}

	if (ImGui::BeginPopup("SEPickerPopup")) {
		static ImGuiTextFilter filter;
		filter.Draw("Search", 180.0f);
		ImGui::Separator();

		auto seNames = GetSENames();
		if (seNames.empty()) {
			ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "No SE loaded.");
		}
		else {
			ImGui::BeginChild("SEListRegion", ImVec2(280.0f, 200.0f), true);
			for (const auto& name : seNames) {
				if (!filter.PassFilter(name.c_str())) continue;

				bool isSelected = (targetSE == name);
				if (ImGui::Selectable((name + "##seRow").c_str(), isSelected)) {
					targetSE = name;
					PlaySE(name); // 選んだ瞬間にプレビュー再生
					changed = true;
					ImGui::CloseCurrentPopup();
				}
			}
			ImGui::EndChild();
		}

		if (ImGui::Button("Clear (None)")) {
			targetSE.clear();
			changed = true;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	ImGui::PopID();
	return changed;
#else
	(void)label; (void)targetSE;
	return false;
#endif
}
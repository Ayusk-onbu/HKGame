#include "DataBindingHub.h"
#include "Chronos.h"
#include "ImGuiManager.h"
#include <cstdio>
#include <sstream>
#include <algorithm>
#include <map>
#include <cstdio>

namespace {
	std::string FormatBoundValue(const BoundValue& val, const std::string& fmtSpec) {
		std::string runtimeFmt = fmtSpec.empty() ? "{}" : ("{:" + fmtSpec + "}");

		return std::visit([&runtimeFmt](const auto& v) -> std::string {
			using T = std::decay_t<decltype(v)>;
			if constexpr (std::is_same_v<T, Vector3>) {
				return std::format("({:.1f}, {:.1f}, {:.1f})", v.x, v.y, v.z);
			}
			else if constexpr (std::is_same_v<T, bool>) {
				return v ? "ON" : "OFF";
			}
			else {
				try {
					return std::vformat(runtimeFmt, std::make_format_args(v));
				}
				catch (const std::format_error&) {
					return std::format("{}", v);
				}
			}
			}, val);
	}
}

void DataBindingHub::InitializeDefaultBindings() {
	BindGetter("System.GameTime", []() { return Chronos::GetInstance()->GetGameTime(); });
	BindGetter("System.TotalTime", []() { return Chronos::GetInstance()->GetTotalTime(); });
	BindGetter("System.FPS", []() { return static_cast<int>(Chronos::GetInstance()->GetFPS()); });
}

bool DataBindingHub::HasKey(const std::string& key) const {
	return getters_.find(key) != getters_.end() || staticValues_.find(key) != staticValues_.end();
}

BoundValue DataBindingHub::GetValue(const std::string& key) const {
	auto git = getters_.find(key);
	if (git != getters_.end() && git->second) {
		return git->second();
	}
	auto sit = staticValues_.find(key);
	if (sit != staticValues_.end()) {
		return sit->second;
	}
	return std::string("");
}

float DataBindingHub::GetFloat(const std::string& key, float fallback) const {
	if (!HasKey(key)) return fallback;
	BoundValue val = GetValue(key);
	return std::visit([fallback](const auto& v) -> float {
		using T = std::decay_t<decltype(v)>;
		if constexpr (std::is_arithmetic_v<T>) {
			return static_cast<float>(v);
		}
		return fallback;
		}, val);
}

std::string DataBindingHub::GetString(const std::string& key, const std::string& fallback) const {
	if (!HasKey(key)) return fallback;
	BoundValue val = GetValue(key);
	if (std::holds_alternative<std::string>(val)) {
		return std::get<std::string>(val);
	}
	return fallback;
}

bool DataBindingHub::HasSetter(const std::string& key)const {
	return setters_.find(key) != setters_.end();
}

bool DataBindingHub::TrySetValue(const std::string& key, const BoundValue& val) {
	if (isDestroyed_)return false;

	auto it = setters_.find(key);
	if (it != setters_.end() && it->second) {
		if (activeSetterKeys_.count(key) > 0) {
			return false;
		}
		activeSetterKeys_.insert(key);
		it->second(val);
		activeSetterKeys_.erase(key);
		return true;
	}

	staticValues_[key] = val;
	return false;
}

std::string DataBindingHub::FormatString(const std::string& templateStr) const {
	std::string result;
	result.reserve(templateStr.size() + 32);

	size_t pos = 0;
	while (pos < templateStr.size()) {
		size_t open = templateStr.find('{', pos);
		if (open == std::string::npos) {
			result.append(templateStr.substr(pos));
			break;
		}
		result.append(templateStr.substr(pos, open - pos));

		size_t close = templateStr.find('}', open + 1);
		if (close == std::string::npos) {
			result.append(templateStr.substr(open));
			break;
		}

		std::string token = templateStr.substr(open + 1, close - open - 1);
		std::string key = token;
		std::string fmtSpec;

		size_t colon = token.find(':');
		if (colon != std::string::npos) {
			key = token.substr(0, colon);
			fmtSpec = token.substr(colon + 1);
		}

		result.append(FormatBoundValue(GetValue(key), fmtSpec));
		pos = close + 1;
	}
	return result;
}

std::vector<std::string> DataBindingHub::GetAllKeys() const {
	std::vector<std::string> keys;
	for (const auto& [k, _] : getters_) keys.push_back(k);
	for (const auto& [k, _] : staticValues_) {
		if (getters_.find(k) == getters_.end()) keys.push_back(k);
	}
	return keys;
}

std::vector<std::string> DataBindingHub::GetRegisteredKeys() const {
	std::vector<std::string> keys;
	keys.reserve(getters_.size() + staticValues_.size());

	for (const auto& [k, _] : getters_) {
		keys.push_back(k);
	}
	for (const auto& [k, _] : staticValues_) {
		if (getters_.find(k) == getters_.end()) {
			keys.push_back(k);
		}
	}
	std::sort(keys.begin(), keys.end());
	return keys;
}

std::string DataBindingHub::GetPreviewString(const std::string& key) const {
	BoundValue val;
	if (auto it = getters_.find(key); it != getters_.end() && it->second) {
		val = it->second();
	}
	else if (auto sIt = staticValues_.find(key); sIt != staticValues_.end()) {
		val = sIt->second;
	}
	else {
		return "(N/A)";
	}

	char buf[128]{};

	if (std::holds_alternative<float>(val)) {
		snprintf(buf, sizeof(buf), "%.2f", std::get<float>(val));
		return buf;
	}
	if (std::holds_alternative<int>(val)) {
		snprintf(buf, sizeof(buf), "%d", std::get<int>(val));
		return buf;
	}
	if (std::holds_alternative<bool>(val)) {
		return std::get<bool>(val) ? "true" : "false";
	}
	if (std::holds_alternative<std::string>(val)) {
		return "\"" + std::get<std::string>(val) + "\"";
	}
	if (std::holds_alternative<Vector3>(val)) {
		const auto& v = std::get<Vector3>(val);
		snprintf(buf, sizeof(buf), "(%.1f, %.1f, %.1f)", v.x, v.y, v.z);
		return buf;
	}
	return "(Unknown)";
}

bool DataBindingHub::DrawKeyPicker(const char* label, std::string& targetStr, bool insertAsBraces) {
#ifdef USE_IMGUI
	bool changed = false;
	ImGui::PushID(label);

	// 1. 直接入力欄（手動入力や数値リテラル "100" の入力も可能）
	char inputBuf[256]{};
	strncpy_s(inputBuf, targetStr.c_str(), sizeof(inputBuf) - 1);
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.62f);
	if (ImGui::InputText(label, inputBuf, sizeof(inputBuf))) {
		targetStr = inputBuf;
		changed = true;
	}

	// 2. 一覧から選ぶボタン
	ImGui::SameLine();
	const char* btnText = insertAsBraces ? "+ Insert Key" : "Select...";
	if (ImGui::Button(btnText)) {
		ImGui::OpenPopup("DataKeyPickerPopup");
	}

	// 3. 検索・グループ別選択ポップアップ
	if (ImGui::BeginPopup("DataKeyPickerPopup")) {
		static ImGuiTextFilter filter;
		ImGui::TextDisabled("Select Registered Data Key");
		filter.Draw("Search", 220.0f);
		ImGui::Separator();

		auto keys = GetRegisteredKeys();
		if (keys.empty()) {
			ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "No data registered.");
		}
		else {
			// オーナー名（"." の前）ごとに自動分類
			std::map<std::string, std::vector<std::string>> groupedKeys;
			for (const auto& k : keys) {
				if (!filter.PassFilter(k.c_str())) continue;

				size_t dotPos = k.find('.');
				std::string group = (dotPos != std::string::npos) ? k.substr(0, dotPos) : "Global";
				groupedKeys[group].push_back(k);
			}

			ImGui::BeginChild("KeyListRegion", ImVec2(360.0f, 260.0f), true);
			for (const auto& [groupName, groupKeys] : groupedKeys) {
				// グループ見出し（デフォルト展開）
				if (ImGui::TreeNodeEx(groupName.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
					for (const auto& fullKey : groupKeys) {
						std::string preview = GetPreviewString(fullKey);
						bool isSelected = (!insertAsBraces && targetStr == fullKey);

						// 左側にキー名、右側にリアルタイム現在値を表示
						std::string rowLabel = fullKey + "##row";
						if (ImGui::Selectable(rowLabel.c_str(), isSelected, ImGuiSelectableFlags_SpanAllColumns)) {
							if (insertAsBraces) {
								targetStr += "{" + fullKey + "}";
							}
							else {
								targetStr = fullKey;
							}
							changed = true;
							ImGui::CloseCurrentPopup();
						}

						// 同じ行の右端に現在の値をグレー表示
						ImGui::SameLine(210.0f);
						ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "[%s]", preview.c_str());
					}
					ImGui::TreePop();
				}
			}
			ImGui::EndChild();
		}

		ImGui::EndPopup();
	}

	ImGui::PopID();
	return changed;
#else
	return false;
#endif
}

void DataBindingHub::DrawDebugWindow(bool* pOpen) {
#ifdef USE_IMGUI
	if (!ImGui::Begin("DataBindingHub Monitor", pOpen)) {
		ImGui::End();
		return;
	}

	static ImGuiTextFilter filter;
	filter.Draw("Filter (e.g. Player, HP)");
	ImGui::SameLine();
	if (ImGui::Button("Clear Filter")) {
		filter.Clear();
	}

	auto keys = GetRegisteredKeys();
	ImGui::Text("Total Registered Keys: %zu", keys.size());
	ImGui::Separator();

	if (ImGui::BeginTable("BoundDataTable", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
		ImGui::TableSetupColumn("Data Key", ImGuiTableColumnFlags_WidthStretch, 0.45f);
		ImGui::TableSetupColumn("Current Value", ImGuiTableColumnFlags_WidthStretch, 0.35f);
		ImGui::TableSetupColumn("Copy", ImGuiTableColumnFlags_WidthFixed, 75.0f);
		ImGui::TableHeadersRow();

		for (const auto& key : keys) {
			if (!filter.PassFilter(key.c_str())) continue;

			ImGui::TableNextRow();
			ImGui::PushID(key.c_str());

			// 1列目：キー名
			ImGui::TableSetColumnIndex(0);
			ImGui::TextUnformatted(key.c_str());

			// 2列目：リアルタイム値
			ImGui::TableSetColumnIndex(1);
			std::string valStr = GetPreviewString(key);
			ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "%s", valStr.c_str());

			// 3列目：クリップボードへコピー
			ImGui::TableSetColumnIndex(2);
			if (ImGui::SmallButton("{Copy}")) {
				std::string braced = "{" + key + "}";
				ImGui::SetClipboardText(braced.c_str());
			}

			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	ImGui::End();
#endif
}
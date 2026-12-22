#include "EventManager.h"
#include "ImGuiManager.h"
#include <algorithm>
#include <map>
#include <unordered_set>

void EventManager::BindEventToTag(GAMEEVENTID eventId, EVENTCATEGORY category, int detailId)
{
	DirectionTag tag = std::make_pair(static_cast<int>(category), detailId);
	bindings_[eventId].push_back(tag);
}

uint64_t EventManager::Subscribe(const std::string& eventName, DynamicCallback callback) {
	if (eventName.empty() || !callback) return 0;
	uint64_t id = nextListenerId_++;
	dynamicListeners_[eventName].push_back({ id, std::move(callback) });
	return id;
}

void EventManager::Unsubscribe(const std::string& eventName, uint64_t listenerId) {
	if (isDestroyed_ || this == nullptr || eventName.empty()) return;
	// 配信者は存在するのかをチェック
	auto it = dynamicListeners_.find(eventName);
	if (it == dynamicListeners_.end()) return;
	// 視聴を辞めるリスナーを取得
	auto& vec = it->second;
	// （リスナーが）視聴を辞めた
	vec.erase(std::remove_if(vec.begin(), vec.end(),
		[listenerId](const ListenerEntry& e) { return e.id == listenerId; }), vec.end());
}

void EventManager::FireDynamicEvent(const std::string& eventName, const DynamicEventPayload& payload) {
	if (eventName.empty()) return;
	fireCounts_[eventName]++;
	auto it = dynamicListeners_.find(eventName);
	if (it == dynamicListeners_.end()) return;

	DynamicEventPayload actualPayload = payload;
	if (actualPayload.eventName.empty()) {
		actualPayload.eventName = eventName;
	}

	// コールバック内でSubscribe/Unsubscribeが起きても安全なようにコピーで回す
	auto listenersCopy = it->second;
	for (auto& entry : listenersCopy) {
		if (entry.callback) {
			entry.callback(actualPayload);
		}
	}
}

void EventManager::RegisterEventName(const std::string& eventName) {
	if (!eventName.empty()) {
		dynamicListeners_.try_emplace(eventName);
	}
}

std::vector<std::string> EventManager::GetRegisteredEventNames() const {
	std::vector<std::string> names;
	names.reserve(dynamicListeners_.size());
	for (const auto& [name, _] : dynamicListeners_) {
		names.push_back(name);
	}
	return names;
}

std::vector<EventManager::EventSummary> EventManager::GetKnownEvents() const {
	std::unordered_set<std::string> allNames;

	// 1. 現在購読（Subscribe）されているイベント名を収集
	for (const auto& [name, vec] : dynamicListeners_) {
		if (!name.empty()) allNames.insert(name);
	}
	// 2. 過去に発火されたイベント名を収集
	for (const auto& [name, count] : fireCounts_) {
		if (!name.empty()) allNames.insert(name);
	}
	// 3. 事前登録された説明付きイベント名を収集
	for (const auto& [name, desc] : eventDescriptions_) {
		if (!name.empty()) allNames.insert(name);
	}

	std::vector<EventSummary> result;
	result.reserve(allNames.size());

	for (const auto& name : allNames) {
		EventSummary info;
		info.name = name;

		if (auto it = dynamicListeners_.find(name); it != dynamicListeners_.end()) {
			info.listenerCount = static_cast<int>(it->second.size());
		}
		if (auto fIt = fireCounts_.find(name); fIt != fireCounts_.end()) {
			info.fireCount = fIt->second;
		}
		if (auto dIt = eventDescriptions_.find(name); dIt != eventDescriptions_.end()) {
			info.description = dIt->second;
		}
		result.push_back(std::move(info));
	}

	std::sort(result.begin(), result.end(), [](const EventSummary& a, const EventSummary& b) {
		return a.name < b.name;
		});
	return result;
}

bool EventManager::DrawEventPicker(const char* label, std::string& targetEvent) {
#ifdef USE_IMGUI
	bool changed = false;
	ImGui::PushID(label);

	// 1. 直接入力欄（新規イベント名の入力も可能）
	char inputBuf[256]{};
	strncpy_s(inputBuf, targetEvent.c_str(), sizeof(inputBuf) - 1);
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.62f);
	if (ImGui::InputText(label, inputBuf, sizeof(inputBuf))) {
		targetEvent = inputBuf;
		changed = true;
	}

	// 2. 一覧ポップアップを開くボタン
	ImGui::SameLine();
	if (ImGui::Button("Select...")) {
		ImGui::OpenPopup("EventPickerPopup");
	}

	// 3. 検索・グループ別選択ポップアップ
	if (ImGui::BeginPopup("EventPickerPopup")) {
		static ImGuiTextFilter filter;
		ImGui::TextDisabled("Select Registered / Active Event");
		filter.Draw("Search", 220.0f);
		ImGui::Separator();

		auto events = GetKnownEvents();
		if (events.empty()) {
			ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "No events registered yet.");
		}
		else {
			// "_" または "." の前の単語でグループ分け（例: "Title_OnStart" -> "Title"）
			std::map<std::string, std::vector<EventSummary>> groupedEvents;
			for (const auto& ev : events) {
				if (!filter.PassFilter(ev.name.c_str())) continue;

				size_t sepPos = ev.name.find_first_of("_.");
				std::string group = (sepPos != std::string::npos) ? ev.name.substr(0, sepPos) : "General";
				groupedEvents[group].push_back(ev);
			}

			ImGui::BeginChild("EventListRegion", ImVec2(400.0f, 260.0f), true);
			for (const auto& [groupName, groupList] : groupedEvents) {
				if (ImGui::TreeNodeEx(groupName.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
					for (const auto& ev : groupList) {
						bool isSelected = (targetEvent == ev.name);
						std::string rowLabel = ev.name + "##evRow";

						if (ImGui::Selectable(rowLabel.c_str(), isSelected, ImGuiSelectableFlags_SpanAllColumns)) {
							targetEvent = ev.name;
							changed = true;
							ImGui::CloseCurrentPopup();
						}

						// 説明メモがあればホバー時にツールチップ表示
						if (!ev.description.empty() && ImGui::IsItemHovered()) {
							ImGui::SetTooltip("%s", ev.description.c_str());
						}

						// 右端に購読数(Sub)と発火回数(Fire)を表示
						ImGui::SameLine(230.0f);
						ImGui::TextColored(
							ev.listenerCount > 0 ? ImVec4(0.45f, 0.90f, 0.55f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
							"[Sub:%d | Fire:%d]", ev.listenerCount, ev.fireCount
						);
					}
					ImGui::TreePop();
				}
			}
			ImGui::EndChild();
		}

		// クリア用ボタン
		if (ImGui::Button("Clear (None)")) {
			targetEvent.clear();
			changed = true;
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}

	ImGui::PopID();
	return changed;
#else
	return false;
#endif
}

void EventManager::DrawDebugWindow(bool* pOpen) {
#ifdef USE_IMGUI
	if (!ImGui::Begin("EventManager Monitor", pOpen)) {
		ImGui::End();
		return;
	}

	// --- 任意のイベント名を手動でテスト発火するバー ---
	static char customEventBuf[128] = "";
	ImGui::SetNextItemWidth(240.0f);
	ImGui::InputText("##ManualEventInput", customEventBuf, sizeof(customEventBuf));
	ImGui::SameLine();
	if (ImGui::Button("Manual Fire") && customEventBuf[0] != '\0') {
		FireDynamicEvent(customEventBuf, DynamicEventPayload{});
	}

	ImGui::Separator();

	static ImGuiTextFilter filter;
	filter.Draw("Filter Events");
	ImGui::SameLine();
	if (ImGui::Button("Clear")) {
		filter.Clear();
	}

	auto events = GetKnownEvents();
	ImGui::Text("Known Events: %zu", events.size());

	if (ImGui::BeginTable("EventMonitorTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
		ImGui::TableSetupColumn("Event Name", ImGuiTableColumnFlags_WidthStretch, 0.48f);
		ImGui::TableSetupColumn("Sub", ImGuiTableColumnFlags_WidthFixed, 45.0f);
		ImGui::TableSetupColumn("Fired", ImGuiTableColumnFlags_WidthFixed, 50.0f);
		ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 115.0f);
		ImGui::TableHeadersRow();

		for (const auto& ev : events) {
			if (!filter.PassFilter(ev.name.c_str())) continue;

			ImGui::TableNextRow();
			ImGui::PushID(ev.name.c_str());

			// 1列目：イベント名
			ImGui::TableSetColumnIndex(0);
			ImGui::TextUnformatted(ev.name.c_str());
			if (!ev.description.empty() && ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", ev.description.c_str());
			}

			// 2列目：購読者数
			ImGui::TableSetColumnIndex(1);
			ImGui::TextColored(
				ev.listenerCount > 0 ? ImVec4(0.45f, 0.90f, 0.55f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
				"%d", ev.listenerCount
			);

			// 3列目：発火回数
			ImGui::TableSetColumnIndex(2);
			ImGui::Text("%d", ev.fireCount);

			// 4列目：テスト発火 ＆ コピー
			ImGui::TableSetColumnIndex(3);
			if (ImGui::SmallButton("Fire!")) {
				FireDynamicEvent(ev.name, DynamicEventPayload{});
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Copy")) {
				ImGui::SetClipboardText(ev.name.c_str());
			}

			ImGui::PopID();
		}
		ImGui::EndTable();
	}

	ImGui::End();
#endif
}
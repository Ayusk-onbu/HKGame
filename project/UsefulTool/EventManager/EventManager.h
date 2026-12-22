#pragma once
#include "../ISingleton.h"
#include "LogManager.h"
#include <map>
#include <unordered_map>
#include <string>
#include <vector>
#include <functional>
#include <any>
#include <cstdint>

enum EVENTCATEGORY : int {
	EFFECT = 0,
	UI,
};

enum GAMEEVENTID : int {
	OnPlayerAttack = 0,
	HairEditor,
	EventBox,
	PlayerTakeDamage,// BoxFilter Random
	PlayerDash,// Radial Blur
	PlayerOMG,// Vignette, Gaussian Blur
	PlayerDie,// Grayscale
};

struct DynamicEventPayload {
	std::string eventName;
	std::unordered_map<std::string, std::any> values;

	template<typename T>
	void Set(const std::string& key, T&& value) {
		values[key] = std::forward<T>(value);
	}

	template<typename T>
	T Get(const std::string& key, const T& defaultValue = T{})const {
		auto it = values.find(key);
		if (it != values.end()) {
			if (const T* ptr = std::any_cast<T>(&it->second)) {
				return *ptr;
			}
		}
		return defaultValue;
	}
};

class EventManager : public ISingleton<EventManager>
{
public:
	friend ISingleton<EventManager>;
	~EventManager() { isDestroyed_ = true; }

	using EventArgs = std::vector<std::any>;
	using EventAction = std::function<void(const EventArgs&)>;
	using DirectionTag = std::pair<int, int>;
	using DynamicCallback = std::function<void(const DynamicEventPayload&)>;

	struct EventSummary {
		std::string name;
		int listenerCount = 0;   // 現在 Subscribe している数
		int fireCount = 0;       // これまで発火された回数
		std::string description; // 任意の説明メモ
	};
public:
	// =========================================================
	// 既存 enum ベース API（後方互換）
	// =========================================================
	void BindEventToTag(GAMEEVENTID eventId, EVENTCATEGORY category, int detailId);

	template <typename... FuncArgs>
	void RegisterAction(EVENTCATEGORY category, int detailId, void(*func)(FuncArgs...)) {
		DirectionTag tag = std::make_pair(static_cast<int>(category), detailId);
		actions_[tag].push_back([func](const EventArgs& args) {
			CallHelper(func, args, std::index_sequence_for<FuncArgs...>{});
			});
	}

	template <typename T, typename... FuncArgs>
	void RegisterAction(EVENTCATEGORY category, int detailId, T* instance, void(T::* func)(FuncArgs...)) {
		DirectionTag tag = std::make_pair(static_cast<int>(category), detailId);
		actions_[tag].push_back([instance, func](const EventArgs& args) {
			CallHelper(instance, func, args, std::index_sequence_for<FuncArgs...>{});
			});
	}

	template <typename... Args>
	void FireEvent(GAMEEVENTID eventId, Args... args) {
		auto it = bindings_.find(eventId);
		if (it != bindings_.end()) {
			EventArgs eventArgs = { std::any(args)... };
			for (const auto& tag : it->second) {
				auto actionIt = actions_.find(tag);
				if (actionIt != actions_.end()) {
					for (auto& action : actionIt->second) {
						action(eventArgs);
					}
				}
			}
		}
		// 同時に文字列イベントとしてもブロードキャスト（UIやアニメ側で受け取れるようにする）
		DynamicEventPayload payload;
		payload.eventName = "GameEvent_" + std::to_string(static_cast<int>(eventId));
		FireDynamicEvent(payload.eventName, payload);
	}

	// =========================================================
	// 文字列キーによる動的イベントシステム
	// =========================================================
	
	/// <summary>
	/// 配信者を視聴する
	/// </summary>
	/// <param name="eventName">配信者名</param>
	/// <param name="callback">見る人の情報</param>
	/// <returns>見た人が全体の箱として見たときい何番目か</returns>
	uint64_t Subscribe(const std::string& eventName, DynamicCallback callback);
	/// <summary>
	/// 視聴を終了する
	/// </summary>
	/// <param name="eventName">配信者名</param>
	/// <param name="listenerId">見る人の（全体で見たときの）ID</param>
	void Unsubscribe(const std::string& eventName, uint64_t listenerId);
	/// <summary>
	/// 
	/// </summary>
	/// <param name="eventName"></param>
	/// <param name="payload"></param>
	void FireDynamicEvent(const std::string& eventName, const DynamicEventPayload& payload = {});

	// 登録済みイベント名一覧を取得（エディタのドロップダウン表示用）
	std::vector<std::string> GetRegisteredEventNames() const;
	void RegisterEventName(const std::string& eventName);

	// 任意：コード側でイベント名と説明を事前登録しておきたい場合用
	void RegisterEventDescription(const std::string& eventName, const std::string& description) {
		eventDescriptions_[eventName] = description;
	}

	// 購読中・発火済み・説明登録済みの全イベント情報を取得
	std::vector<EventSummary> GetKnownEvents() const;

	// ★ どこからでも1行で呼べるイベント選択ピッカー（検索・グループ分類・テスト発火付き）
	bool DrawEventPicker(const char* label, std::string& targetEvent);

	// ★ イベント一括監視＆テスト発火デバッグウィンドウ
	void DrawDebugWindow(bool* pOpen = nullptr);

private:
	std::map<DirectionTag, std::vector<EventAction>> actions_;
	std::unordered_map<GAMEEVENTID, std::vector<DirectionTag>> bindings_;

	std::unordered_map<std::string, int> fireCounts_;
	std::unordered_map<std::string, std::string> eventDescriptions_;

	struct ListenerEntry {
		uint64_t id;
		DynamicCallback callback;
	};
	std::unordered_map<std::string, std::vector<ListenerEntry>> dynamicListeners_;
	uint64_t nextListenerId_ = 1;
	bool isDestroyed_ = false;
private:
	template <typename F, typename... FuncArgs, size_t... I>
	static void CallHelper(F func, const EventArgs& args, std::index_sequence<I...>) {
		func(std::any_cast<FuncArgs>(args.at(I))...);
	}

	template <typename T, typename F, typename... FuncArgs, size_t... I>
	static void CallHelper(T* instance, F func, const EventArgs& args, std::index_sequence<I...>) {
		(instance->*func)(std::any_cast<FuncArgs>(args.at(I))...);
	}
};
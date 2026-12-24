#pragma once
#include "ISingleton.h"
#include "Structures.h"
#include <functional>
#include <unordered_set>
#include <variant>

using BoundValue = std::variant<float, int, std::string, bool, Vector3>;

class DataBindingHub : 
	public ISingleton<DataBindingHub> 
{
public:
	friend ISingleton<DataBindingHub>;
	using ValueGetter = std::function<BoundValue()>;
	using ValueSetter = std::function<void(const BoundValue& )>;
	~DataBindingHub() { isDestroyed_ = true; }
public:
	// システム標準の時間ソース（Chronos）を自動登録
	void InitializeDefaultBindings();

	// 任意のComponentやシステムから動的ゲッターを登録（例: "Player.HP", "Player.Speed"）
	template <typename Func>
	void BindGetter(const std::string& key, Func&& getter) {
		getters_[key] = [g = std::forward<Func>(getter)]() -> BoundValue {
			return BoundValue(g());
		};
	}

	template <typename Func>
	void BindSetter(const std::string& key, Func&& setter) {
		setters_[key] = [s = std::forward<Func>(setter)](const BoundValue& val) {
			s(val);
		};
	}

	// 瞬時値（ダメージ数値などイベント発生時の値）をセット
	template <typename T>
	void SetValue(const std::string& key, T&& val) {
		staticValues_[key] = BoundValue(std::forward<T>(val));
	}

	void Unbind(const std::string& key) {
		if (isDestroyed_ || this == nullptr) return;
		getters_.erase(key);
		setters_.erase(key);
		staticValues_.erase(key);
	}

	bool HasKey(const std::string& key) const;
	BoundValue GetValue(const std::string& key) const;
	float GetFloat(const std::string& key, float fallback = 0.0f) const;
	std::string GetString(const std::string& key, const std::string& fallback = "") const;

	bool HasSetter(const std::string& key)const;
	bool TrySetValue(const std::string& key, const BoundValue& val);

	// 例: "HP: {Player.HP:.0f} / {Player.MaxHP:.0f}  TIME: {System.GameTime:.1f}"
	std::string FormatString(const std::string& templateStr) const;

	// 登録済みキー一覧
	std::vector<std::string> GetAllKeys() const;

	// 登録されている全キーをソート済みで取得
	std::vector<std::string> GetRegisteredKeys() const;

	// 指定キーの現在値をプレビュー用文字列として取得（ImGui表示用）
	std::string GetPreviewString(const std::string& key) const;

	// insertAsBraces = true にすると、選択時に "{Key}" の形で targetStr の末尾に追記する（TextTemplate用）
	bool DrawKeyPicker(const char* label, std::string& targetStr, bool insertAsBraces = false);

	// 登録データの一括確認・監視用デバッグウィンドウ
	void DrawDebugWindow(bool* pOpen = nullptr);
private:
	std::unordered_map<std::string, ValueGetter> getters_;
	std::unordered_map<std::string, ValueSetter> setters_;
	std::unordered_map<std::string, BoundValue> staticValues_;
	bool isDestroyed_ = false;
	std::unordered_set<std::string> activeSetterKeys_;
};
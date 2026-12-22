#pragma once
#include "Structures.h"
#include "FileSystem.h"
#include "DataBindingHub.h"

class DynamicObject;

class Component {
public:
	DynamicObject* master_ = nullptr;

	virtual ~Component() {
		UnbindAllData();
	}
	virtual void Initialize() {}
	virtual void Update(float deltaTime){}
	virtual void Draw() {}
	// 衝突が起きたときに呼ぶ関数
	virtual void OnCollision(DynamicObject* other, const Vector3& pushOut) {}
	// エディタ編集用
	virtual void DrawUI() {}
	// コンポーネントの種類名
	virtual std::string GetComponentName()const = 0;
	// jsonに値を保存
	virtual json Serialize()const = 0;
	// jsonから値を取得
	virtual void Deserialize(const json& j) = 0;
	// 名前確定後やデシリアライズ完了後に呼ばれるバインディング登録フック
	virtual void OnRegisterBindings() {}

	// Ownerの名前を自動付与して登録（例: suffix="HP" -> "Player.HP"）
	// テンプレート本体はヘッダに記述する
	template <typename Func>
	void BindData(const std::string& suffix, Func&& getter) {
		RegisterBoundDataImpl(suffix, [g = std::forward<Func>(getter)]() -> BoundValue {
			return BoundValue(g());
			});
	}

	void UnbindAllData();

private:
	// master_->GetName() にアクセスする実処理
	void RegisterBoundDataImpl(const std::string& suffix, DataBindingHub::ValueGetter getter);

private:
	std::vector<std::string> registeredBindKeys_;
};
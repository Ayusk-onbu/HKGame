#pragma once
#include "ObjectBase.h"
#include "ComponentFactory.h"

class DynamicObject
{
public:
	DynamicObject() = default;
	virtual ~DynamicObject();

///////////////////////////
/// 
/// 基本的な存在
///
//////////////////////////
public:
	/// <summary>
	/// 基本的な初期化処理
	/// </summary>
	/// <param name="engine"></param>
	/// <param name="modelName">使うModelの名前 (例)mesh.objならmesh</param>
	/// <param name="textureName">使うTextureの名前(例)GridLine.pngならGridLine</param>
	virtual void Initialize(Fngine* engine, std::string modelName = "cube", std::string textureName = "GridLine");
	
	/// <summary>
	/// ステータス、等の更新処理
	/// </summary>
	/// <param name="deltaTime"></param>
	virtual void Update(float deltaTime);
	
	/// <summary>
	/// 描画関数
	/// </summary>
	virtual void Draw();

	virtual void DrawUI();

	// ==================
	// 【 ファイル関係 】
	// ==================
	json Serialize()const;
	void Deserialize(const json& j);

	bool SaveToFile(const std::string& filePath)const;
	bool LoadFromFile(const std::string& filePath, Fngine* engine = nullptr);
	
	// ==========================
	// 【 Transform & 親子関係 】
	// ==========================
	WorldTransform& GetTransform(){ return transform_; }
	const WorldTransform& GetTransform() const { return transform_; }

	void SetPosition(const Vector3& pos) { transform_.SetTranslation(pos); }
	void SetRotation(const Vector3& rot) { transform_.SetRotation(rot); }
	void SetScale(const Vector3& scale) { transform_.SetScale(scale); }

	void UpdateWorldTransformHierarchy();
	const Matrix4x4& GetWorldMatrix() const { return transform_.GetMatWorld(); }
	Vector3 GetWorldPosition() const { return transform_.GetWorldPos(); }

	DynamicObject* AddChild(std::unique_ptr<DynamicObject> child);
	DynamicObject* CreateChild(const std::string& childName = "ChildObject");
	void RemoveChild(DynamicObject* target);
	std::unique_ptr<DynamicObject> DetachChild(DynamicObject* target);
	void SetParent(DynamicObject* newParent);
	DynamicObject* GetParent() const { return parent_; }
	const std::vector<std::unique_ptr<DynamicObject>>& GetChildren() const { return children_; }

	// 階層内から名前またはタグでオブジェクトを検索
	DynamicObject* FindByName(const std::string& targetName);

	// =========================================================
	// アクティブ制御 ＆ イベントによる自動 ON/OFF（要件 1）
	// =========================================================
	void SetActive(bool active);
	bool IsActive() const { return isActive_; }
	// 親が非アクティブなら子も非アクティブとみなす
	bool IsActiveInHierarchy() const;

	void SetShowEvent(const std::string& eventName);
	void SetHideEvent(const std::string& eventName);
	const std::string& GetShowEvent() const { return showEventName_; }
	const std::string& GetHideEvent() const { return hideEventName_; }

	void SetName(const std::string& name);
	std::string& GetName() { return name_; }
	const std::string& GetName() const { return name_; }

	void SetFolderGroup(const std::string& group) { folderGroup_ = group; }
	const std::string& GetFolderGroup() const { return folderGroup_; }

protected:
	void ClearEventSubscriptions();

protected:
	WorldTransform transform_;

	std::string name_ = "DynamicObject";
	std::string folderGroup_ = "Default"; // シーンフォルダ内のサブフォルダ名（例: "HUD", "Menu", "World"）
	int type_ = 0;

	bool isActive_ = true;

	// ハードコーディングなしでON/OFFするためのイベント名
	std::string showEventName_;
	std::string hideEventName_;
	uint64_t showListenerId_ = 0;
	uint64_t hideListenerId_ = 0;

	// 親子階層
	DynamicObject* parent_ = nullptr;
	std::vector<std::unique_ptr<DynamicObject>> children_;

///////////////////////////
/// 
/// コンポーネント関係
///
//////////////////////////
protected:
	std::vector<std::unique_ptr<Component>> components_;

public:
	// コンポーネントの追加
	template <typename T, typename... Args>
	T* AddComponent(Args&&... args) {
		auto comp = std::make_unique<T>(std::forward<Args>(args)...);
		T* ptr = comp.get();
		AttachComponent(std::move(comp), true);
		return ptr;
	}

	Component* AddComponent(const std::string& componentName) {
		auto comp = ComponentFactory::GetInstance()->Create(componentName);
		if (!comp) return nullptr;

		Component* ptr = comp.get();
		AttachComponent(std::move(comp), true);
		return ptr;
	}

	// 型 T のコンポーネントを探してポインタを返すテンプレート関数
	template <typename T>
	T* GetComponent() {
		if(components_.empty()) return nullptr;
		for (auto& comp : components_) {
			// dynamic_cast でキャストを試み、成功すればその型のポインタを返す
			if (auto* ptr = dynamic_cast<T*>(comp.get())) {
				return ptr;
			}
		}
		return nullptr; // 見つからなかったら nullptr
	}

	template <typename T>
	const T* GetComponent() const {
		return const_cast<DynamicObject*>(this)->GetComponent<T>();
	}

	const std::vector<std::unique_ptr<Component>>& GetComponents() const {
		return components_;
	}

	// 指定コンポーネントの削除
	void RemoveComponent(Component* target) {
		std::erase_if(components_, [target](const auto& comp) {
			return comp.get() == target;
			});
	}

	std::unique_ptr<Component> ExtractComponent(Component* target) {
		for (auto it = components_.begin(); it != components_.end(); ++it) {
			if (it->get() == target) {
				target->UnbindAllData();
				std::unique_ptr<Component> extracted = std::move(*it);
				components_.erase(it);
				return extracted;
			}
		}
		return nullptr;
	}

	// 退避していたコンポーネントの復元
	Component* RestoreComponent(std::unique_ptr<Component> comp) {
		if (!comp) return nullptr;
		Component* ptr = comp.get();
		AttachComponent(std::move(comp), false);
		return ptr;
	}

	void RefreshComponentBindings();

	void OnCollision(DynamicObject* other, const Vector3& pushOut);

private:
	void AttachComponent(std::unique_ptr<Component> comp, bool shouldInitialize);

};


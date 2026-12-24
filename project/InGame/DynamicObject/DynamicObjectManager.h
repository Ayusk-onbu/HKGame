#pragma once
#include "DynamicObject.h"
#include "ISingleton.h"

#include <unordered_map>
#include <vector>
#include <string>
#include <memory>

class DynamicObjectManager : public ISingleton<DynamicObjectManager> {
public:
	friend ISingleton<DynamicObjectManager>;

public:
	void Update();
	void Draw();

	void Clear();

	// オブジェクト生成（folderGroup = "HUD", "Menu", "World" 等）
	DynamicObject* CreateObject(const std::string& name, const std::string& folderGroup = "Default", Fngine* engine = nullptr);
	void DestroyObject(DynamicObject* target);
	void DestroyObject(const std::string& name);
	// フォルダ内の全オブジェクトを削除
	void ClearFolder(const std::string& folderGroup);

	// 既存の DynamicObject サブクラス（Player 等）を登録
	template <typename T, typename... Args>
	T* RegisterExistingObject(std::unique_ptr<T> obj, const std::string& folderGroup = "World") {
		if (!obj) return nullptr;
		obj->SetFolderGroup(folderGroup);
		T* ptr = obj.get();
		folders_[folderGroup].push_back(std::move(obj));
		return ptr;
	}

	// フォルダ（グループ）単位の一括 ON/OFF 切替（例: タイトル画面OFF → オプション画面ON）
	void SetFolderActive(const std::string& folderGroup, bool active);

	// 全フォルダ横断でオブジェクト検索
	DynamicObject* FindObject(const std::string& name);

	bool SaveSceneToDirectory(const std::string& sceneDirectory) const;
	bool LoadSceneFromDirectory(const std::string& sceneDirectory, Fngine* engine = nullptr);

	// 1つのプレハブJSONを複製スポーン（ダメージポップアップや弾などの動的生成用）
	DynamicObject* SpawnFromPrefab(const std::string& prefabJsonPath, const std::string& folderGroup = "Effects", const Vector3& pos = { 0,0,0 });
	DynamicObject* DuplicateObject(DynamicObject* target, Fngine* engine = nullptr);
private:
	void FlushPendingDestructions();

private:
	std::string currentSceneDir_ = "Assets/Scenes/DefaultScene";
	// フォルダ名 -> そのフォルダ内の DynamicObject 群
	std::unordered_map<std::string, std::vector<std::unique_ptr<DynamicObject>>> folders_;
	std::vector<DynamicObject*> pendingDestructions_;

#ifdef USE_IMGUI
public:
	// SceneDirector::ImGui() から呼ぶエントリポイント（引数省略も可）
	void DrawEditorUI(Fngine* engine = nullptr);

	void SelectObject(DynamicObject* obj) { selectedObj_ = obj; }
	DynamicObject* GetSelectedObject() const { return selectedObj_; }

private:
	void DrawHierarchyPane(Fngine* engine);
	void DrawObjectTreeNode(DynamicObject* obj, const ImGuiTextFilter& filter, Fngine* engine);
	void DrawInspectorPane(Fngine* engine);
	void DrawTransformInspector(DynamicObject* obj);
	void DrawComponentsInspector(DynamicObject* obj);
	void DrawAddComponentPopup(DynamicObject* obj);

	void ProcessPendingEditorOperations(Fngine* engine);
	void ReparentOrMoveFolderInternal(DynamicObject* child, DynamicObject* newParent, const std::string& targetFolder);
	void DestroyObjectInternal(DynamicObject* target);
	void SetFolderGroupRecursive(DynamicObject* obj, const std::string& folderGroup);
	bool IsObjectAlive(DynamicObject* target) const;
	bool IsDescendantOf(DynamicObject* candidate, DynamicObject* potentialParent) const;

private:
	DynamicObject* selectedObj_ = nullptr;
	DynamicObject* pendingDeleteObj_ = nullptr;
	DynamicObject* pendingDuplicateObj_ = nullptr;

	struct ReparentRequest {
		DynamicObject* child = nullptr;
		DynamicObject* newParent = nullptr; // nullptr ならルート配置
		std::string newFolder;              // 空でなければフォルダ変更
	};
	std::vector<ReparentRequest> pendingReparents_;
#endif
};
#include "DynamicObjectManager.h"
#include "DynamicObject.h"
#include "Component.h"
#include "ComponentFactory.h"
#include "EventManager.h"
#include "ImGuiManager.h"
#include <algorithm>
#include <cmath>
#include <map>

#ifdef USE_IMGUI

namespace {
	constexpr float kRadToDeg = 180.0f / 3.1415926535f;
	constexpr float kDegToRad = 3.1415926535f / 180.0f;
}

void DynamicObjectManager::DrawEditorUI(Fngine* engine) {
	// 別処理で削除されたオブジェクトを指していたら安全に解除
	if (selectedObj_ && !IsObjectAlive(selectedObj_)) {
		selectedObj_ = nullptr;
	}

	// =====================================================================
	// ウィンドウ 1：Hierarchy / Outliner（左側・一覧画面）
	// =====================================================================
	ImGui::SetNextWindowPos(ImVec2(20.0f, 40.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(360.0f, 640.0f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin("Hierarchy (Outliner)")) {

		// --- シーン保存・読込・新規作成ツールバー ---
		char dirBuf[256]{};
		strncpy_s(dirBuf, currentSceneDir_.c_str(), sizeof(dirBuf) - 1);
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
		if (ImGui::InputText("##SceneDir", dirBuf, sizeof(dirBuf))) {
			currentSceneDir_ = dirBuf;
		}

		if (ImGui::Button("Save All")) {
			SaveSceneToDirectory(currentSceneDir_);
		}
		ImGui::SameLine();
		if (ImGui::Button("Load All")) {
			LoadSceneFromDirectory(currentSceneDir_, engine);
			ImGui::End();
			return;
		}
		ImGui::SameLine();
		if (ImGui::Button("+ Create")) {
			std::string targetFolder = selectedObj_ ? selectedObj_->GetFolderGroup() : "Default";
			if (targetFolder.empty()) targetFolder = "Default";
			selectedObj_ = CreateObject("NewObject", targetFolder, engine);
		}

		ImGui::Separator();

		// 既存のツリー描画をそのまま呼び出し
		DrawHierarchyPane(engine);
	}

	// テキスト入力中でなければ、Deleteキーで選択中オブジェクトを削除
	if (selectedObj_ && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
		pendingDeleteObj_ = selectedObj_;
	}
	ImGui::End();

	// =====================================================================
	// ウィンドウ 2：Inspector / Details（右側・詳細編集画面）
	// =====================================================================
	ImGui::SetNextWindowPos(ImVec2(900.0f, 40.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(360.0f, 640.0f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin("Inspector (Details)")) {

		// 既存の詳細パネル描画をそのまま呼び出し
		DrawInspectorPane(engine);
	}
	ImGui::End();

	// 描画ループ外で削除・複製・親子/フォルダ変更を安全に実行
	ProcessPendingEditorOperations(engine);
}

// =========================================================================
// 左ペイン：Hierarchy (Outliner)
// =========================================================================
void DynamicObjectManager::DrawHierarchyPane(Fngine* engine) {
	static ImGuiTextFilter filter;
	filter.Draw("Search##Hierarchy", ImGui::GetContentRegionAvail().x - 55.0f);
	ImGui::SameLine();
	if (ImGui::SmallButton("Clear")) {
		filter.Clear();
	}
	ImGui::Separator();

	// フォルダ名をソートして表示順を安定させる
	std::vector<std::string> folderNames;
	folderNames.reserve(folders_.size());
	for (const auto& [name, _] : folders_) {
		folderNames.push_back(name);
	}
	std::sort(folderNames.begin(), folderNames.end());

	for (const auto& folderName : folderNames) {
		auto it = folders_.find(folderName);
		if (it == folders_.end()) continue;
		auto& objects = it->second;

		ImGui::PushID(folderName.c_str());

		std::string folderLabel = "[Folder] " + folderName + "##FolderNode";
		bool folderOpen = ImGui::TreeNodeEx(
			folderLabel.c_str(),
			ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowItemOverlap
		);

		// フォルダ見出しへのドラッグ＆ドロップ（フォルダ移動＋ルート化）
		if (ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DYN_OBJ_PTR")) {
				DynamicObject* dropped = *static_cast<DynamicObject* const*>(payload->Data);
				pendingReparents_.push_back({ dropped, nullptr, folderName });
			}
			ImGui::EndDragDropTarget();
		}

		// フォルダ右クリックメニュー
		if (ImGui::BeginPopupContextItem("FolderContext")) {
			if (ImGui::MenuItem("Create Object in Folder")) {
				selectedObj_ = CreateObject("NewObject", folderName, engine);
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Set All Active (ON)")) {
				SetFolderActive(folderName, true);
			}
			if (ImGui::MenuItem("Set All Inactive (OFF)")) {
				SetFolderActive(folderName, false);
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Delete Folder & All Contents")) {
				ClearFolder(folderName);
				ImGui::EndPopup();
				ImGui::TreePop();
				ImGui::PopID();
				break; // folders_ を書き換えたのでこのフレームのループを抜ける
			}
			ImGui::EndPopup();
		}

		// フォルダ行の右端に ON / OFF クイックボタンを配置
		float rightEdge = ImGui::GetWindowContentRegionMax().x;
		ImGui::SameLine(rightEdge - 68.0f);
		if (ImGui::SmallButton("ON")) {
			SetFolderActive(folderName, true);
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("OFF")) {
			SetFolderActive(folderName, false);
		}

		if (folderOpen) {
			for (auto& objPtr : objects) {
				if (objPtr) {
					DrawObjectTreeNode(objPtr.get(), filter, engine);
				}
			}
			ImGui::TreePop();
		}

		ImGui::PopID();
	}

	// 空白部分のクリックで選択解除 ＆ ルートドロップ受け入れ
	ImVec2 avail = ImGui::GetContentRegionAvail();
	if (avail.y > 20.0f) {
		ImGui::InvisibleButton("##HierarchyEmptyArea", avail);
		if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
			selectedObj_ = nullptr;
		}
		if (ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DYN_OBJ_PTR")) {
				DynamicObject* dropped = *static_cast<DynamicObject* const*>(payload->Data);
				pendingReparents_.push_back({ dropped, nullptr, "" });
			}
			ImGui::EndDragDropTarget();
		}
	}
}

void DynamicObjectManager::DrawObjectTreeNode(DynamicObject* obj, const ImGuiTextFilter& filter, Fngine* engine) {
	if (!obj) return;

	// 検索フィルタ判定（自身または子孫が一致すれば表示）
	auto matchesFilterRecursive = [&](const auto& self, DynamicObject* node) -> bool {
		if (!node) return false;
		if (filter.PassFilter(node->GetName().c_str())) return true;
		for (const auto& ch : node->GetChildren()) {
			if (self(self, ch.get())) return true;
		}
		return false;
		};
	if (filter.IsActive() && !matchesFilterRecursive(matchesFilterRecursive, obj)) {
		return;
	}

	ImGui::PushID(obj);

	const auto& children = obj->GetChildren();
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
	if (children.empty()) {
		flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
	}
	if (selectedObj_ == obj) {
		flags |= ImGuiTreeNodeFlags_Selected;
	}

	// 非アクティブ時はグレー表示
	bool active = obj->IsActive();
	if (!active) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
	}

	bool nodeOpen = ImGui::TreeNodeEx(obj->GetName().c_str(), flags);

	if (!active) {
		ImGui::PopStyleColor();
	}

	// 左クリックで選択
	if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) {
		selectedObj_ = obj;
	}

	// ドラッグ開始
	if (ImGui::BeginDragDropSource()) {
		ImGui::SetDragDropPayload("DYN_OBJ_PTR", &obj, sizeof(DynamicObject*));
		ImGui::Text("Move: %s", obj->GetName().c_str());
		ImGui::EndDragDropSource();
	}

	// ドロップ受け入れ（このオブジェクトの子にする）
	if (ImGui::BeginDragDropTarget()) {
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("DYN_OBJ_PTR")) {
			DynamicObject* dropped = *static_cast<DynamicObject* const*>(payload->Data);
			if (dropped != obj && !IsDescendantOf(obj, dropped)) {
				pendingReparents_.push_back({ dropped, obj, obj->GetFolderGroup() });
			}
		}
		ImGui::EndDragDropTarget();
	}

	// 右クリックメニュー
	if (ImGui::BeginPopupContextItem("ObjContextMenu")) {
		selectedObj_ = obj;
		if (ImGui::MenuItem("Create Child Object")) {
			auto child = std::make_unique<DynamicObject>();
			child->Initialize(engine);
			child->SetName("ChildObject");
			child->SetFolderGroup(obj->GetFolderGroup());
			selectedObj_ = child.get();
			obj->AddChild(std::move(child));
		}
		if (ImGui::MenuItem("Duplicate")) {
			pendingDuplicateObj_ = obj;
		}
		if (obj->GetParent() != nullptr) {
			if (ImGui::MenuItem("Unparent (Move to Root)")) {
				pendingReparents_.push_back({ obj, nullptr, obj->GetFolderGroup() });
			}
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Save Single JSON")) {
			std::string folder = obj->GetFolderGroup().empty() ? "Default" : obj->GetFolderGroup();
			std::string path = currentSceneDir_ + "/" + folder + "/" + obj->GetName() + ".json";
			obj->SaveToFile(path);
		}
		if (ImGui::MenuItem("Delete")) {
			pendingDeleteObj_ = obj;
		}
		ImGui::EndPopup();
	}

	// 子ノードの再帰描画
	if (!children.empty() && nodeOpen) {
		for (const auto& child : children) {
			DrawObjectTreeNode(child.get(), filter, engine);
		}
		ImGui::TreePop();
	}

	ImGui::PopID();
}

// =========================================================================
// 右ペイン：Inspector (Details)
// =========================================================================
void DynamicObjectManager::DrawInspectorPane(Fngine* engine) {
	if (!selectedObj_) {
		ImGui::TextDisabled("Select a DynamicObject from the Hierarchy to inspect.");
		return;
	}

	ImGui::PushID(selectedObj_);

	// --- 1. ヘッダー（Active / Name / Folder / Show・Hide Event） ---
	bool isActive = selectedObj_->IsActive();
	if (ImGui::Checkbox("##ActiveToggle", &isActive)) {
		selectedObj_->SetActive(isActive);
	}
	ImGui::SameLine();

	char nameBuf[128]{};
	strncpy_s(nameBuf, selectedObj_->GetName().c_str(), sizeof(nameBuf) - 1);
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
	if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf), ImGuiInputTextFlags_EnterReturnsTrue) ||
		ImGui::IsItemDeactivatedAfterEdit()) {
		selectedObj_->SetName(nameBuf); // DataBindingHub のキーも自動再登録される
	}

	ImGui::SameLine();
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.20f, 0.20f, 1.0f));
	if (ImGui::Button("Delete")) {
		pendingDeleteObj_ = selectedObj_;
	}
	ImGui::PopStyleColor();

	char folderBuf[128]{};
	strncpy_s(folderBuf, selectedObj_->GetFolderGroup().c_str(), sizeof(folderBuf) - 1);
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
	if (ImGui::InputText("Folder", folderBuf, sizeof(folderBuf), ImGuiInputTextFlags_EnterReturnsTrue) ||
		ImGui::IsItemDeactivatedAfterEdit()) {
		std::string newFolderStr = folderBuf;
		if (!newFolderStr.empty() && newFolderStr != selectedObj_->GetFolderGroup()) {
			if (selectedObj_->GetParent() == nullptr) {
				// ルートオブジェクトの場合は folders_ マップの所属も安全に移動する
				pendingReparents_.push_back({ selectedObj_, nullptr, newFolderStr });
			}
			else {
				SetFolderGroupRecursive(selectedObj_, newFolderStr);
			}
		}
	}

	std::string showEv = selectedObj_->GetShowEvent();
	if (EventManager::GetInstance()->DrawEventPicker("Show Event", showEv)) {
		selectedObj_->SetShowEvent(showEv);
	}
	std::string hideEv = selectedObj_->GetHideEvent();
	if (EventManager::GetInstance()->DrawEventPicker("Hide Event", hideEv)) {
		selectedObj_->SetHideEvent(hideEv);
	}

	ImGui::Separator();

	// --- 2. Transform (SRT) ---
	DrawTransformInspector(selectedObj_);

	ImGui::Separator();

	// --- 3. アタッチ済み Components ---
	DrawComponentsInspector(selectedObj_);

	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();

	// --- 4. [+ Add Component] ボタン ---
	float btnWidth = 220.0f;
	ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - btnWidth) * 0.5f + ImGui::GetCursorPosX());
	if (ImGui::Button("+ Add Component", ImVec2(btnWidth, 30.0f))) {
		ImGui::OpenPopup("AddComponentPopup");
	}
	DrawAddComponentPopup(selectedObj_);

	ImGui::PopID();
}

void DynamicObjectManager::DrawTransformInspector(DynamicObject* obj) {
	if (!ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
		return;
	}

	auto& tf = obj->GetTransform();
	bool edited = false;

	// Position
	Vector3 pos = tf.GetTranslation();
	if (ImGui::SmallButton("R##Pos")) { pos = { 0.0f, 0.0f, 0.0f }; edited = true; }
	ImGui::SameLine();
	if (ImGui::DragFloat3("Position", &pos.x, 0.1f)) {
		edited = true;
	}

	// Rotation (度数法で編集しラジアンへ変換)
	Vector3 rotRad = tf.GetRotation();
	if (ImGui::SmallButton("R##Rot")) { rotRad = { 0.0f, 0.0f, 0.0f }; edited = true; }
	ImGui::SameLine();
	if (ImGui::DragFloat3("Rotation", &rotRad.x, 0.5f, -360.0f, 360.0f, "%.1f deg")) {
		edited = true;
	}

	// Scale
	Vector3 scl = tf.GetScale();
	if (ImGui::SmallButton("R##Scl")) { scl = { 1.0f, 1.0f, 1.0f }; edited = true; }
	ImGui::SameLine();
	if (ImGui::DragFloat3("Scale", &scl.x, 0.02f)) {
		edited = true;
	}

	if (edited) {
		tf.SetTranslation(pos);
		tf.SetRotation(rotRad);
		tf.SetScale(scl);
		tf.LocalToWorld();
	}
}

void DynamicObjectManager::DrawComponentsInspector(DynamicObject* obj) {
	auto& components = obj->GetComponents();
	Component* compToRemove = nullptr;

	for (size_t i = 0; i < components.size(); ++i) {
		Component* comp = components[i].get();
		if (!comp) continue;

		ImGui::PushID(comp);

		std::string headerTitle = comp->GetComponentName() + "##CompHeader";
		bool isOpen = ImGui::CollapsingHeader(headerTitle.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowItemOverlap);

		float removeBtnX = ImGui::GetWindowContentRegionMax().x - 24.0f;
		ImGui::SameLine(removeBtnX);
		if (ImGui::SmallButton("X")) {
			compToRemove = comp;
		}

		if (isOpen) {
			ImGui::Indent(10.0f);
			comp->DrawUI();
			ImGui::Unindent(10.0f);
			ImGui::Spacing();
		}

		ImGui::PopID();
	}

	if (compToRemove) {
		obj->ExtractComponent(compToRemove);
	}
}

void DynamicObjectManager::DrawAddComponentPopup(DynamicObject* obj) {
	if (ImGui::BeginPopup("AddComponentPopup")) {
		static ImGuiTextFilter compFilter;
		if (ImGui::IsWindowAppearing()) {
			compFilter.Clear();
			ImGui::SetKeyboardFocusHere();
		}
		compFilter.Draw("Search##Comp", 200.0f);
		ImGui::Separator();

		auto registeredNames = ComponentFactory::GetInstance()->GetRegisteredNames();
		for (const auto& compName : registeredNames) {
			if (!compFilter.PassFilter(compName.c_str())) continue;

			if (ImGui::Selectable(compName.c_str())) {
				obj->AddComponent(compName);
				ImGui::CloseCurrentPopup();
			}
		}

		ImGui::EndPopup();
	}
}

// =========================================================================
// 遅延実行・階層＆フォルダ操作ヘルパー（folders_ へ直接アクセス）
// =========================================================================
void DynamicObjectManager::ProcessPendingEditorOperations(Fngine* engine) {
	// 1. 親子関係・フォルダ変更
	for (const auto& req : pendingReparents_) {
		if (!req.child || !IsObjectAlive(req.child)) continue;
		ReparentOrMoveFolderInternal(req.child, req.newParent, req.newFolder);
	}
	pendingReparents_.clear();

	// 2. 複製
	if (pendingDuplicateObj_ && IsObjectAlive(pendingDuplicateObj_)) {
		json serialized = pendingDuplicateObj_->Serialize();
		auto clone = std::make_unique<DynamicObject>();
		clone->Initialize(engine);
		clone->SetName(pendingDuplicateObj_->GetName() + "_Copy");
		clone->Deserialize(serialized);

		std::string folder = pendingDuplicateObj_->GetFolderGroup().empty() ? "Default" : pendingDuplicateObj_->GetFolderGroup();
		SetFolderGroupRecursive(clone.get(), folder);

		DynamicObject* clonePtr = clone.get();
		if (auto* parent = pendingDuplicateObj_->GetParent()) {
			parent->AddChild(std::move(clone));
		}
		else {
			folders_[folder].push_back(std::move(clone));
		}
		selectedObj_ = clonePtr;
	}
	pendingDuplicateObj_ = nullptr;

	// 3. 削除
	if (pendingDeleteObj_ && IsObjectAlive(pendingDeleteObj_)) {
		if (selectedObj_ == pendingDeleteObj_ || IsDescendantOf(selectedObj_, pendingDeleteObj_)) {
			selectedObj_ = nullptr;
		}
		DestroyObjectInternal(pendingDeleteObj_);
	}
	pendingDeleteObj_ = nullptr;
}

void DynamicObjectManager::ReparentOrMoveFolderInternal(DynamicObject* child, DynamicObject* newParent, const std::string& targetFolder) {
	if (!child || child == newParent) return;
	if (newParent && IsDescendantOf(newParent, child)) return; // 循環参照防止

	std::string resolvedFolder = targetFolder;
	if (resolvedFolder.empty()) {
		resolvedFolder = newParent ? newParent->GetFolderGroup() : child->GetFolderGroup();
	}
	if (resolvedFolder.empty()) {
		resolvedFolder = "Default";
	}

	// すでに同じ親・同じフォルダに居る場合は何もしない
	if (child->GetParent() == newParent && child->GetFolderGroup() == resolvedFolder) {
		return;
	}

	// 1. 元の場所から unique_ptr を抜き出す
	std::unique_ptr<DynamicObject> extracted;
	if (DynamicObject* oldParent = child->GetParent()) {
		extracted = oldParent->DetachChild(child);
	}
	else {
		for (auto& [_, vec] : folders_) {
			for (auto it = vec.begin(); it != vec.end(); ++it) {
				if (it->get() == child) {
					extracted = std::move(*it);
					vec.erase(it);
					break;
				}
			}
			if (extracted) break;
		}
	}

	if (!extracted) return;

	// 2. フォルダ名を自身と子孫へ反映
	SetFolderGroupRecursive(extracted.get(), resolvedFolder);

	// 3. 新しい移動先へ格納
	if (newParent) {
		newParent->AddChild(std::move(extracted));
	}
	else {
		extracted->SetParent(nullptr);
		folders_[resolvedFolder].push_back(std::move(extracted));
	}
}

void DynamicObjectManager::DestroyObjectInternal(DynamicObject* target) {
	if (!target) return;

	if (DynamicObject* parent = target->GetParent()) {
		parent->DetachChild(target); // unique_ptr が戻り値で破棄される
	}
	else {
		for (auto& [_, vec] : folders_) {
			auto before = vec.size();
			std::erase_if(vec, [target](const std::unique_ptr<DynamicObject>& ptr) {
				return ptr.get() == target;
				});
			if (vec.size() != before) break;
		}
	}
}

void DynamicObjectManager::SetFolderGroupRecursive(DynamicObject* obj, const std::string& folderGroup) {
	if (!obj) return;
	obj->SetFolderGroup(folderGroup);
	for (const auto& child : obj->GetChildren()) {
		SetFolderGroupRecursive(child.get(), folderGroup);
	}
}

bool DynamicObjectManager::IsObjectAlive(DynamicObject* target) const {
	if (!target) return false;

	auto checkTree = [&](const auto& self, DynamicObject* node) -> bool {
		if (!node) return false;
		if (node == target) return true;
		for (const auto& child : node->GetChildren()) {
			if (self(self, child.get())) return true;
		}
		return false;
		};

	for (const auto& [_, vec] : folders_) {
		for (const auto& root : vec) {
			if (checkTree(checkTree, root.get())) return true;
		}
	}
	return false;
}

bool DynamicObjectManager::IsDescendantOf(DynamicObject* candidate, DynamicObject* potentialParent) const {
	if (!candidate || !potentialParent) return false;
	DynamicObject* curr = candidate->GetParent();
	while (curr) {
		if (curr == potentialParent) return true;
		curr = curr->GetParent();
	}
	return false;
}

#endif // USE_IMGUI
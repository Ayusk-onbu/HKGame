#include "DynamicObjectManager.h"
#include "Chronos.h"
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

void DynamicObjectManager::Update() {
	float deltaTime = Chronos::GetInstance()->GetGameDeltaTime();
	for (auto& [groupName, objects] : folders_) {
		for (auto& obj : objects) {
			if (obj && obj->IsActive()) {
				obj->Update(deltaTime);
			}
		}
	}
	FlushPendingDestructions();
}

void DynamicObjectManager::Draw() {
	for (auto& [groupName, objects] : folders_) {
		for (auto& obj : objects) {
			if (obj && obj->IsActive()) {
				obj->Draw();
			}
		}
	}
}

void DynamicObjectManager::Clear() {
#ifdef USE_IMGUI
	selectedObj_ = nullptr;
	pendingDeleteObj_ = nullptr;
	pendingDuplicateObj_ = nullptr;
	pendingReparents_.clear();
#endif

	folders_.clear();
}

DynamicObject* DynamicObjectManager::CreateObject(const std::string& name, const std::string& folderGroup, Fngine* engine) {
	auto obj = std::make_unique<DynamicObject>();
	obj->Initialize(engine);
	obj->SetName(name);
	obj->SetFolderGroup(folderGroup);
	DynamicObject* ptr = obj.get();
	folders_[folderGroup].push_back(std::move(obj));
	return ptr;
}

void DynamicObjectManager::DestroyObject(DynamicObject* target) {
	if (!target) return;
	// 重複登録を防止
	if (std::find(pendingDestructions_.begin(), pendingDestructions_.end(), target) == pendingDestructions_.end()) {
		pendingDestructions_.push_back(target);
	}
}

void DynamicObjectManager::DestroyObject(const std::string& name) {
	if (auto* target = FindObject(name)) {
		DestroyObject(target);
	}
}

void DynamicObjectManager::ClearFolder(const std::string& folderGroup) {
#ifdef USE_IMGUI
	if (selectedObj_ && selectedObj_->GetFolderGroup() == folderGroup) {
		selectedObj_ = nullptr;
	}
#endif
	folders_.erase(folderGroup);
}

void DynamicObjectManager::FlushPendingDestructions() {
	if (pendingDestructions_.empty()) return;

	for (DynamicObject* target : pendingDestructions_) {
		if (!target) continue;

#ifdef USE_IMGUI
		if (selectedObj_ == target || IsDescendantOf(selectedObj_, target)) {
			selectedObj_ = nullptr;
		}
#endif
		// 子オブジェクトなら親から切り離して破棄
		if (DynamicObject* parent = target->GetParent()) {
			parent->DetachChild(target);
		}
		// ルートオブジェクトなら folders_ から破棄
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
	pendingDestructions_.clear();
}

void DynamicObjectManager::SetFolderActive(const std::string& folderGroup, bool active) {
	auto it = folders_.find(folderGroup);
	if (it == folders_.end()) return;
	for (auto& obj : it->second) {
		if (obj) obj->SetActive(active);
	}
}

DynamicObject* DynamicObjectManager::FindObject(const std::string& name) {
	for (auto& [_, objects] : folders_) {
		for (auto& obj : objects) {
			if (obj) {
				if (auto* found = obj->FindByName(name)) {
					return found;
				}
			}
		}
	}
	return nullptr;
}

bool DynamicObjectManager::SaveSceneToDirectory(const std::string& sceneDirectory) const {
	fs::path baseDir(sceneDirectory);
	fs::create_directories(baseDir);

	json manifest;
	manifest["sceneDirectory"] = sceneDirectory;
	json fileList = json::array();

	for (const auto& [groupName, objects] : folders_) {
		fs::path subDir = baseDir / groupName;
		fs::create_directories(subDir);

		for (size_t i = 0; i < objects.size(); ++i) {
			const auto& obj = objects[i];
			if (!obj) continue;

			std::string safeName = obj->GetName().empty() ? ("Object_" + std::to_string(i)) : obj->GetName();
			std::string relPath = groupName + "/" + safeName + ".json";
			fs::path fullPath = baseDir / relPath;

			if (obj->SaveToFile(fullPath.string())) {
				fileList.push_back({
					{"folder", groupName},
					{"file", relPath}
					});
			}
		}
	}

	manifest["files"] = fileList;
	std::ofstream ofs(baseDir / "scene_manifest.json");
	if (!ofs.is_open()) return false;
	ofs << manifest.dump(4);
	return true;
}

bool DynamicObjectManager::LoadSceneFromDirectory(const std::string& sceneDirectory, Fngine* engine) {
	currentSceneDir_ = sceneDirectory;
	fs::path baseDir(sceneDirectory);
	fs::path manifestPath = baseDir / "scene_manifest.json";

	Clear();

	// manifest.json がある場合は順序通りにロード、無ければディレクトリ内の全 .json を自動走査
	if (fs::exists(manifestPath)) {
		std::ifstream ifs(manifestPath);
		json manifest;
		ifs >> manifest;

		if (manifest.contains("files") && manifest["files"].is_array()) {
			for (const auto& entry : manifest["files"]) {
				std::string folder = entry.value("folder", "Default");
				std::string relFile = entry.value("file", "");
				fs::path fullPath = baseDir / relFile;

				auto obj = std::make_unique<DynamicObject>();
				if (obj->LoadFromFile(fullPath.string(), engine)) {
					obj->SetFolderGroup(folder);
					folders_[folder].push_back(std::move(obj));
				}
			}
		}
		return true;
	}

	if (!fs::exists(baseDir)) return false;
	for (const auto& entry : fs::recursive_directory_iterator(baseDir)) {
		if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
		if (entry.path().filename() == "scene_manifest.json") continue;

		std::string folder = entry.path().parent_path().filename().string();
		auto obj = std::make_unique<DynamicObject>();
		if (obj->LoadFromFile(entry.path().string(), engine)) {
			obj->SetFolderGroup(folder);
			folders_[folder].push_back(std::move(obj));
		}
	}
	return true;
}

DynamicObject* DynamicObjectManager::SpawnFromPrefab(const std::string& prefabJsonPath, const std::string& folderGroup, const Vector3& pos) {
	auto obj = std::make_unique<DynamicObject>();
	if (!obj->LoadFromFile(prefabJsonPath)) return nullptr;
	obj->SetFolderGroup(folderGroup);
	obj->SetPosition(pos);
	obj->SetActive(true);
	DynamicObject* ptr = obj.get();
	folders_[folderGroup].push_back(std::move(obj));
	return ptr;
}

DynamicObject* DynamicObjectManager::DuplicateObject(DynamicObject* target, Fngine* engine) {
	if (!target) return nullptr;

	json serialized = target->Serialize();
	auto clone = std::make_unique<DynamicObject>();
	clone->Initialize(engine);
	clone->Deserialize(serialized);

	// 連番で被らない名前を付ける
	std::string baseName = target->GetName().empty() ? "Object" : target->GetName();
	std::string candidate = baseName + "_Copy";
	int suffix = 1;
	while (FindObject(candidate) != nullptr) {
		candidate = baseName + "_Copy_" + std::to_string(++suffix);
	}
	clone->SetName(candidate);

	std::string folder = target->GetFolderGroup().empty() ? "Default" : target->GetFolderGroup();
	SetFolderGroupRecursive(clone.get(), folder);

	DynamicObject* clonePtr = clone.get();
	if (DynamicObject* parent = target->GetParent()) {
		parent->AddChild(std::move(clone));
	}
	else {
		folders_[folder].push_back(std::move(clone));
	}
	return clonePtr;
}
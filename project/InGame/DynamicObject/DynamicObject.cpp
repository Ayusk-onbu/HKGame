#include "DynamicObject.h"
#include "EventManager.h"
#include "DataBindingHub.h"

DynamicObject::~DynamicObject() {
	ClearEventSubscriptions();
	RefreshComponentBindings();
}

void DynamicObject::ClearEventSubscriptions() {
	auto* ev = EventManager::GetInstance();
	if (showListenerId_ != 0 && !showEventName_.empty()) {
		ev->Unsubscribe(showEventName_, showListenerId_);
		showListenerId_ = 0;
	}
	if (hideListenerId_ != 0 && !hideEventName_.empty()) {
		ev->Unsubscribe(hideEventName_, hideListenerId_);
		hideListenerId_ = 0;
	}
}

void DynamicObject::Initialize(Fngine* engine, std::string modelName, std::string textureName) {
	transform_.Initialize();
	transform_.LocalToWorld();
}

void DynamicObject::UpdateWorldTransformHierarchy() {
	// 親が先に LocalToWorld() して mat_ を確定させてから、子の LocalToWorld() を呼ぶ
	transform_.LocalToWorld();
	for (auto& child : children_) {
		if (child) {
			child->UpdateWorldTransformHierarchy();
		}
	}
}

void DynamicObject::Update(float deltaTime) {
	if (!isActive_) return;

	// まず自身の階層行列を更新
	UpdateWorldTransformHierarchy();

	// 自身のコンポーネントを更新
	for (auto& comp : components_) {
		comp->Update(deltaTime);
	}

	// アニメーション等でローカルSRTが変わった可能性があるため再同期し、子を更新
	UpdateWorldTransformHierarchy();
	for (auto& child : children_) {
		if (child) {
			child->Update(deltaTime);
		}
	}

	DrawUI();
}

void DynamicObject::Draw() {
	if (!isActive_) return;
	for (auto& comp : components_) {
		comp->Draw();
	}
	for (auto& child : children_) {
		if (child) child->Draw();
	}
}

void DynamicObject::OnCollision(DynamicObject* other, const Vector3& pushOut) {
	if (!isActive_) return;
	for (auto& comp : components_) {
		comp->OnCollision(other, pushOut);
	}
}

DynamicObject* DynamicObject::AddChild(std::unique_ptr<DynamicObject> child) {
	if (!child) return nullptr;
	child->parent_ = this;
	// WorldTransform 側の parent_ に親の mat_ のアドレスを直接接続
	child->GetTransform().SetParent(&transform_.GetMatWorld());
	DynamicObject* ptr = child.get();
	children_.push_back(std::move(child));
	UpdateWorldTransformHierarchy();
	return ptr;
}

DynamicObject* DynamicObject::CreateChild(const std::string& childName) {
	auto child = std::make_unique<DynamicObject>();
	child->Initialize(nullptr);
	child->SetName(childName);
	return AddChild(std::move(child));
}

void DynamicObject::RemoveChild(DynamicObject* target) {
	std::erase_if(children_, [target](const auto& c) {
		return c.get() == target;
		});
}

std::unique_ptr<DynamicObject> DynamicObject::DetachChild(DynamicObject* target) {
	for (auto it = children_.begin(); it != children_.end(); ++it) {
		if (it->get() == target) {
			std::unique_ptr<DynamicObject> detached = std::move(*it);
			detached->parent_ = nullptr;
			children_.erase(it);
			return detached;
		}
	}
	return nullptr;
}

void DynamicObject::SetParent(DynamicObject* newParent) {
	parent_ = newParent;
	if (parent_) {
		transform_.SetParent(&parent_->GetTransform().GetMatWorld());
	}
	else {
		transform_.SetParent(nullptr);
	}
	UpdateWorldTransformHierarchy();
}

void DynamicObject::SetName(const std::string& name) {
	name_ = name;
	RefreshComponentBindings(); // インスペクタで名前を変えた瞬間もキーが即更新される
}

DynamicObject* DynamicObject::FindByName(const std::string& targetName) {
	if (name_ == targetName) return this;
	for (auto& child : children_) {
		if (auto* found = child->FindByName(targetName)) {
			return found;
		}
	}
	return nullptr;
}

void DynamicObject::SetActive(bool active) {
	isActive_ = active;
	if (isActive_) {
		EventManager::GetInstance()->FireDynamicEvent(name_ + "_OnShow");
	}
}

bool DynamicObject::IsActiveInHierarchy() const {
	if (!isActive_) return false;
	if (parent_) return parent_->IsActiveInHierarchy();
	return true;
}

void DynamicObject::SetShowEvent(const std::string& eventName) {
	auto* ev = EventManager::GetInstance();
	if (showListenerId_ != 0 && !showEventName_.empty()) {
		ev->Unsubscribe(showEventName_, showListenerId_);
		showListenerId_ = 0;
	}
	showEventName_ = eventName;
	if (!showEventName_.empty()) {
		ev->RegisterEventName(showEventName_);
		showListenerId_ = ev->Subscribe(showEventName_, [this](const DynamicEventPayload& payload) {
			if (payload.values.count("position")) {
				SetPosition(payload.Get<Vector3>("position", transform_.GetTranslation()));
			}
			if (payload.values.count("value")) {
				DataBindingHub::GetInstance()->SetValue(name_ + ".EventValue", payload.Get<float>("value", 0.0f));
			}
			if (payload.values.count("text")) {
				DataBindingHub::GetInstance()->SetValue(name_ + ".EventText", payload.Get<std::string>("text", ""));
			}
			SetActive(true);
			});
	}
}

void DynamicObject::SetHideEvent(const std::string& eventName) {
	auto* ev = EventManager::GetInstance();
	if (hideListenerId_ != 0 && !hideEventName_.empty()) {
		ev->Unsubscribe(hideEventName_, hideListenerId_);
		hideListenerId_ = 0;
	}
	hideEventName_ = eventName;
	if (!hideEventName_.empty()) {
		ev->RegisterEventName(hideEventName_);
		hideListenerId_ = ev->Subscribe(hideEventName_, [this](const DynamicEventPayload&) {
			SetActive(false);
			});
	}
}

void DynamicObject::DrawUI() {
#ifdef USE_IMGUI
	ImGui::PushID(this);
	std::string label = (name_.empty() ? "DynamicObject" : name_) + (isActive_ ? " [ON]" : " [OFF]");
	if (ImGui::TreeNode(label.c_str())) {
		char nameBuf[128];
		std::snprintf(nameBuf, sizeof(nameBuf), "%s", name_.c_str());
		if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
			name_ = nameBuf;
		}

		bool active = isActive_;
		if (ImGui::Checkbox("Active (ON/OFF)", &active)) {
			SetActive(active);
		}

		EventManager::GetInstance()->DrawEventPicker("Show Event", showEventName_);
		EventManager::GetInstance()->DrawEventPicker("Hide Event", hideEventName_);

		if (ImGui::TreeNode("Transform (Local)")) {
			Vector3 pos = transform_.GetTranslation();
			Vector3 rot = transform_.GetRotation();
			Vector3 scale = transform_.GetScale();

			bool isEdited = false;
			if (ImGui::DragFloat3("Position", &pos.x, 0.1f)) isEdited = true;
			if (ImGui::DragFloat3("Rotation", &rot.x, 0.05f)) isEdited = true;
			if (ImGui::DragFloat3("Scale", &scale.x, 0.05f)) isEdited = true;

			if (isEdited) {
				transform_.SetTranslation(pos);
				transform_.SetRotation(rot);
				transform_.SetScale(scale);
				UpdateWorldTransformHierarchy();
			}
			ImGui::TreePop();
		}

		ImGui::Separator();

		ImGui::Text("Components (%zu):", components_.size());
		for (size_t i = 0; i < components_.size(); ++i) {
			ImGui::PushID(static_cast<int>(i));
			components_[i]->DrawUI();
			ImGui::SameLine();
			if (ImGui::Button("Remove")) {
				components_.erase(components_.begin() + i);
				ImGui::PopID();
				break;
			}
			ImGui::PopID();
		}

		auto registeredNames = ComponentFactory::GetInstance()->GetRegisteredNames();
		static int selectedCompIdx = 0;
		if (!registeredNames.empty()) {
			selectedCompIdx = std::clamp(selectedCompIdx, 0, static_cast<int>(registeredNames.size()) - 1);
			if (ImGui::BeginCombo("Add Component", registeredNames[selectedCompIdx].c_str())) {
				for (int i = 0; i < static_cast<int>(registeredNames.size()); ++i) {
					if (ImGui::Selectable(registeredNames[i].c_str(), i == selectedCompIdx)) {
						selectedCompIdx = i;
					}
				}
				ImGui::EndCombo();
			}
			ImGui::SameLine();
			if (ImGui::Button("Attach")) {
				AddComponent(registeredNames[selectedCompIdx]);
			}
		}

		ImGui::Separator();

		if (ImGui::Button("+ Add Child Object")) {
			CreateChild(name_ + "_Child_" + std::to_string(children_.size()));
		}
		for (size_t i = 0; i < children_.size(); ++i) {
			ImGui::PushID(static_cast<int>(10000 + i));
			children_[i]->DrawUI();
			ImGui::SameLine();
			if (ImGui::Button("Delete Child")) {
				children_.erase(children_.begin() + i);
				ImGui::PopID();
				break;
			}
			ImGui::PopID();
		}

		ImGui::TreePop();
	}
	ImGui::PopID();
#endif
}

json DynamicObject::Serialize() const {
	json j;
	j["name"] = name_;
	j["folderGroup"] = folderGroup_;
	j["isActive"] = isActive_;
	j["showEvent"] = showEventName_;
	j["hideEvent"] = hideEventName_;

	j["transform"] = {
		{"position", {transform_.GetTranslation().x, transform_.GetTranslation().y, transform_.GetTranslation().z}},
		{"rotation", {transform_.GetRotation().x,    transform_.GetRotation().y,    transform_.GetRotation().z}},
		{"scale",    {transform_.GetScale().x,       transform_.GetScale().y,       transform_.GetScale().z}}
	};

	json componentsJson = json::array();
	for (const auto& comp : components_) {
		json compJson;
		compJson["type"] = comp->GetComponentName();
		compJson["data"] = comp->Serialize();
		componentsJson.push_back(compJson);
	}
	j["components"] = componentsJson;

	json childrenJson = json::array();
	for (const auto& child : children_) {
		if (child) {
			childrenJson.push_back(child->Serialize());
		}
	}
	j["children"] = childrenJson;

	return j;
}

void DynamicObject::Deserialize(const json& j) {
	if (j.contains("name")) name_ = j["name"].get<std::string>();
	if (j.contains("folderGroup")) folderGroup_ = j["folderGroup"].get<std::string>();
	if (j.contains("isActive")) isActive_ = j["isActive"].get<bool>();
	if (j.contains("showEvent")) SetShowEvent(j["showEvent"].get<std::string>());
	if (j.contains("hideEvent")) SetHideEvent(j["hideEvent"].get<std::string>());

	transform_.Initialize();
	if (parent_) {
		transform_.SetParent(&parent_->GetTransform().GetMatWorld());
	}

	if (j.contains("transform")) {
		const auto& t = j["transform"];
		transform_.SetTranslation({ t["position"][0].get<float>(), t["position"][1].get<float>(), t["position"][2].get<float>() });
		transform_.SetRotation({ t["rotation"][0].get<float>(),    t["rotation"][1].get<float>(),    t["rotation"][2].get<float>() });
		transform_.SetScale({ t["scale"][0].get<float>(),       t["scale"][1].get<float>(),       t["scale"][2].get<float>() });
	}

	if (j.contains("components") && j["components"].is_array()) {
		components_.clear();
		for (const auto& compJson : j["components"]) {
			if (!compJson.contains("type")) continue;
			auto newComp = ComponentFactory::GetInstance()->Create(compJson["type"].get<std::string>());
			if (newComp) {
				newComp->master_ = this;
				if (compJson.contains("data")) {
					newComp->Deserialize(compJson["data"]);
				}
				//newComp->OnRegisterBindings();
				components_.push_back(std::move(newComp));
			}
		}
	}

	children_.clear();
	if (j.contains("children") && j["children"].is_array()) {
		for (const auto& childJson : j["children"]) {
			auto child = std::make_unique<DynamicObject>();
			child->Initialize(nullptr);
			child->parent_ = this;
			child->GetTransform().SetParent(&transform_.GetMatWorld());
			child->Deserialize(childJson);
			children_.push_back(std::move(child));
		}
	}

	UpdateWorldTransformHierarchy();
}

bool DynamicObject::SaveToFile(const std::string& filepath) const {
	std::filesystem::path p(filepath);
	if (p.has_parent_path()) {
		std::filesystem::create_directories(p.parent_path());
	}
	std::ofstream ofs(filepath);
	if (!ofs.is_open()) return false;
	ofs << Serialize().dump(4);
	return true;
}

bool DynamicObject::LoadFromFile(const std::string& filepath, Fngine* engine) {
	std::ifstream ifs(filepath);
	if (!ifs.is_open()) return false;
	json j;
	ifs >> j;
	Initialize(engine);
	Deserialize(j);
	return true;
}

void DynamicObject::RefreshComponentBindings() {
	for (auto& comp : components_) {
		if (comp) {
			comp->UnbindAllData();
			comp->OnRegisterBindings();
		}
	}
}

void DynamicObject::AttachComponent(std::unique_ptr<Component> comp, bool shouldInitialize) {
	if (!comp) return;
	comp->master_ = this;
	if (shouldInitialize) {
		comp->Initialize();
	}
	comp->OnRegisterBindings();
	components_.push_back(std::move(comp));
}
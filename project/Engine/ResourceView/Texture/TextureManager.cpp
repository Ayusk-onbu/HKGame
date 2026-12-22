#include "TextureManager.h"
#include "Trigonometric.h"
#include "MtsdfFont.h"

void TextureManager::Initialize(Fngine& fngine) {
	p_fngine_ = &fngine;
	textureCount_ = 0;
}

std::string TextureManager::LoadTexture(const std::string& filename, const std::string& filePath) {
	// 1, ここですでにないか確認し、あったらそれを返す
	// [ 登録する名前を拡張子ごと受け取る ](例) rei.png
	std::string name = filename;
	// [ 登録する名前から拡張子を外す ](例) rei
	remove_extension_in_place(name);
	// [ すでに登録されているか確認する ]
	if (textures_.find(name) != textures_.end()) {
		// すでに登録されていることを確認出来たのでその名前を返す
		return name;
	}

	// 2, まだ登録されていないことを確認したので手続きを行う
	// [ 最大数を超えないかを確認する ]
	if (textureCount_ >= textureMax_) {
		// 超えていたら最初のキーを返す
		return textures_.begin()->first;
	}
	// [ 値を更新する ]
	textureCount_++;
	// 作成
	std::unique_ptr<Texture>texture = std::make_unique<Texture>();
	// [ ファイルパスを作成する ]
	std::string path = filePath + "/" + filename;
	// [ Textureを作成 ]
	// [ 中間リソースを取得 ]
	intermediateResources_.push_back(texture->Initialize(p_fngine_->GetD3D12System(),path, textureCount_, p_fngine_->GetCommand().GetList().GetList().Get()));
	// [ 登録 ]
	textures_.emplace(name, std::move(texture));

	// 3, 登録完了したのでカギを渡す
	return name;
}

Texture& TextureManager::GetTexture(const std::string& name) {
	auto it = textures_.find(name);
	if (it == textures_.end()) {
		Log::View("Not found Texture: " + name);
		return *textures_.begin()->second.get();
	}
	return *it->second.get();
}

void TextureManager::BeginLoad() {
	/*HRESULT hr = p_fngine_->GetCommand().GetList().GetAllocator()->Reset();
	assert(SUCCEEDED(hr));*/

	/*if (fontAtlas_.Initialize(p_fngine_->GetD3D12System().GetDevice().Get(), "resources/Font/NotoSansJP-Regular.ttf")) {
		fontAtlas_.PreloadText("あA龍こんにちは世界！");
		fontAtlas_.FlushUploads(p_fngine_->GetCommand().GetList().GetList().Get());
	}*/

	// 最初のフレームなのでOpen既になっているらしく、Resetするとエラーになるのでしていない
}

void TextureManager::EndLoad() {
	if (!p_fngine_) return;

    auto& commandSet = p_fngine_->GetCommand().GetList();
    ID3D12GraphicsCommandList* list = commandSet.GetList().Get();
    ID3D12CommandQueue* queue = p_fngine_->GetCommand().GetQueue().GetQueue().Get();

    if (!list || !queue) return;

    // 閉じて実行するだけ（リセットはしない！）
    list->Close();
    ID3D12CommandList* ppCommandLists[] = { list };
    queue->ExecuteCommandLists(1, ppCommandLists);

    // GPUが終わるのを絶対に待つ
    p_fngine_->GetTachyonSync().GetCGPU().Update(p_fngine_->GetCommand().GetQueue().GetQueue());

    // 中間リソースを捨てる
    intermediateResources_.clear();

	// 次の描画のためにここでリセットしておく
	HRESULT hr = p_fngine_->GetCommand().GetList().GetAllocator()->Reset();
	assert(SUCCEEDED(hr));
	hr = list->Reset(p_fngine_->GetCommand().GetList().GetAllocator().Get(), nullptr);
	assert(SUCCEEDED(hr));
}

// =====================
// 【 ImGui専用クラス 】 
// =====================

bool TextureManager::DrawTexturePicker(const char* label, std::string& targetTextureName) {
#ifdef USE_IMGUI
	bool changed = false;
	ImGui::PushID(label);

	// 2Dテクスチャのときだけミニサムネイルを描画（Cubemap等はスキップ）
	auto it = textures_.find(targetTextureName);
	if (it != textures_.end() && it->second && it->second->CanDrawInImGui()) {
		ImTextureID texId = (ImTextureID)it->second->GetHandleGPU().ptr;
		ImGui::Image(texId, ImVec2(22.0f, 22.0f));
		ImGui::SameLine();
	}

	std::string display = targetTextureName.empty() ? "None (Select Texture...)" : targetTextureName;
	std::string btnLabel = display + "##TexPickerBtn";
	if (ImGui::Button(btnLabel.c_str(), ImVec2(ImGui::GetContentRegionAvail().x * 0.65f, 0.0f))) {
		ImGui::OpenPopup("TexturePickerPopup");
	}
	ImGui::SameLine();
	ImGui::TextUnformatted(label);

	uint32_t dummySrv = UINT32_MAX;
	if (DrawTexturePickerPopup("TexturePickerPopup", targetTextureName, dummySrv)) {
		changed = true;
	}

	ImGui::PopID();
	return changed;
#else
	return false;
#endif
}

bool TextureManager::DrawTexturePicker(const char* label, uint32_t& targetSrvIndex) {
#ifdef USE_IMGUI
	bool changed = false;
	ImGui::PushID(label);

	std::string currentName = GetTextureNameBySrvIndex(targetSrvIndex);
	auto it = textures_.find(currentName);
	if (it != textures_.end() && it->second && it->second->CanDrawInImGui()) {
		ImTextureID texId = (ImTextureID)it->second->GetHandleGPU().ptr;
		ImGui::Image(texId, ImVec2(22.0f, 22.0f));
		ImGui::SameLine();
	}

	std::string btnLabel = currentName + " (ID:" + std::to_string(targetSrvIndex) + ")##TexPickerBtn";
	if (ImGui::Button(btnLabel.c_str(), ImVec2(ImGui::GetContentRegionAvail().x * 0.65f, 0.0f))) {
		ImGui::OpenPopup("TexturePickerPopup");
	}
	ImGui::SameLine();
	ImGui::TextUnformatted(label);

	std::string selectedName = currentName;
	if (DrawTexturePickerPopup("TexturePickerPopup", selectedName, targetSrvIndex)) {
		changed = true;
	}

	ImGui::PopID();
	return changed;
#else
	return false;
#endif
}

bool TextureManager::DrawTexturePickerPopup(const char* popupId, std::string& selectedName, uint32_t& selectedSrvIndex) {
#ifdef USE_IMGUI
	bool changed = false;
	if (!ImGui::BeginPopup(popupId)) {
		return false;
	}

	static ImGuiTextFilter filter;
	if (ImGui::IsWindowAppearing()) {
		filter.Clear();
		ImGui::SetKeyboardFocusHere();
	}
	filter.Draw("Search##TexFilter", 220.0f);
	ImGui::SameLine();
	if (ImGui::Button("None (Clear)")) {
		selectedName.clear();
		selectedSrvIndex = UINT32_MAX;
		changed = true;
		ImGui::CloseCurrentPopup();
	}

	ImGui::Separator();

	if (textures_.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "No textures loaded.");
	}
	else {
		std::vector<std::string> sortedNames = GetTextureNames();
		std::sort(sortedNames.begin(), sortedNames.end());

		ImGui::BeginChild("TextureListRegion", ImVec2(380.0f, 280.0f), true);
		for (const auto& name : sortedNames) {
			if (!filter.PassFilter(name.c_str())) continue;

			auto it = textures_.find(name);
			if (it == textures_.end() || !it->second) continue;
			Texture* tex = it->second.get();

			ImGui::PushID(name.c_str());

			// 2D画像ならサムネイル描画、Cubemap等は [CUBE] バッジを表示してクラッシュ回避
			if (tex->CanDrawInImGui()) {
				ImTextureID texId = (ImTextureID)tex->GetHandleGPU().ptr;
				ImGui::Image(texId, ImVec2(36.0f, 36.0f));
			}
			else {
				ImGui::BeginDisabled();
				ImGui::Button("CUBE", ImVec2(36.0f, 36.0f));
				ImGui::EndDisabled();
			}
			ImGui::SameLine();

			// 選択可能な行
			Vector2 size = tex->GetSize();
			char itemLabel[256]{};
			snprintf(itemLabel, sizeof(itemLabel), "%s\n(%dx%d | SRV:%u)",
				name.c_str(),
				static_cast<int>(size.x),
				static_cast<int>(size.y),
				tex->GetSrvIndex()
			);

			bool isSelected = (selectedName == name);
			if (ImGui::Selectable(itemLabel, isSelected, 0, ImVec2(0.0f, 36.0f))) {
				selectedName = name;
				selectedSrvIndex = tex->GetSrvIndex();
				changed = true;
				ImGui::CloseCurrentPopup();
			}

			// ホバー時の拡大プレビュー（2D画像のみ描画）
			if (ImGui::IsItemHovered()) {
				ImGui::BeginTooltip();
				if (tex->CanDrawInImGui()) {
					ImTextureID texId = (ImTextureID)tex->GetHandleGPU().ptr;
					ImGui::Image(texId, ImVec2(128.0f, 128.0f));
				}
				else {
					ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "[Cubemap / Non-2D DDS]");
				}
				ImGui::Text("%s (%dx%d)", name.c_str(), static_cast<int>(size.x), static_cast<int>(size.y));
				ImGui::EndTooltip();
			}

			ImGui::PopID();
		}
		ImGui::EndChild();
	}

	ImGui::EndPopup();
	return changed;
#else
	return false;
#endif
}
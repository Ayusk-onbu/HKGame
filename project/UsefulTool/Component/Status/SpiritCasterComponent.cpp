#include "SpiritCasterComponent.h"
#include "DynamicObject.h"
#include "DynamicObjectManager.h"
#include "EventManager.h"
#include "ImGuiManager.h"
#include <algorithm>
#include <cstdio>

void SpiritCasterComponent::Update(float deltaTime) {
    for (int i = 0; i < 4; ++i) {
        if (slotCooldowns_[i] > 0.0f) {
            slotCooldowns_[i] = (std::max)(0.0f, slotCooldowns_[i] - deltaTime);
        }
    }
}

void SpiritCasterComponent::EquipSpirit(const SpiritData& spirit) {
    currentSpirit_ = spirit;
    slotCooldowns_.fill(0.0f);

    // 未装備スロットがあれば、習得魔法の先頭4つを自動セット
    for (int i = 0; i < 4; ++i) {
        if (currentSpirit_.equippedMagicIds[i] < 0 && i < static_cast<int>(currentSpirit_.learnedMagics.size())) {
            currentSpirit_.equippedMagicIds[i] = currentSpirit_.learnedMagics[i].id;
        }
    }

    if (master_) {
        DynamicEventPayload payload;
        payload.Set("senderName", master_->GetName());
        payload.Set("spiritName", currentSpirit_.name);
        payload.Set("element", static_cast<int>(currentSpirit_.element));
        EventManager::GetInstance()->FireDynamicEvent("OnSpiritChanged", payload);
    }
}

bool SpiritCasterComponent::EquipSpiritById(int spiritId) {
    if (const auto* spirit = SpiritManager::GetInstance()->GetSpiritById(spiritId)) {
        EquipSpirit(*spirit);
        return true;
    }
    return false;
}

bool SpiritCasterComponent::EquipSpiritByName(const std::string& spiritName) {
    if (const auto* spirit = SpiritManager::GetInstance()->GetSpiritByName(spiritName)) {
        EquipSpirit(*spirit);
        return true;
    }
    return false;
}

bool SpiritCasterComponent::SetMagicSlot(int slotIndex, int magicId) {
    return currentSpirit_.EquipMagicToSlot(slotIndex, magicId);
}

bool SpiritCasterComponent::CanCastSlot(int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= 4) return false;
    if (slotCooldowns_[slotIndex] > 0.0f) return false;
    return currentSpirit_.GetEquippedMagic(slotIndex) != nullptr;
}

const MagicData* SpiritCasterComponent::GetSlotMagic(int slotIndex) const {
    return currentSpirit_.GetEquippedMagic(slotIndex);
}

float SpiritCasterComponent::GetSlotCooldown(int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= 4) return 0.0f;
    return slotCooldowns_[slotIndex];
}

bool SpiritCasterComponent::CastSlot(int slotIndex, DynamicObject* target) {
    if (!CanCastSlot(slotIndex) || !master_) return false;

    const MagicData* magic = currentSpirit_.GetEquippedMagic(slotIndex);
    if (!magic) return false;

    // ターゲット未指定かつ敵狙いの場合、自動で "Player"（術者がPlayerなら最寄りの敵等）を補完
    DynamicObject* resolvedTarget = target;
    if (!resolvedTarget && magic->targetType == TargetType::Enemy) {
        if (master_->GetName() != "Player") {
            resolvedTarget = DynamicObjectManager::GetInstance()->FindObject("Player");
        }
    }

    // 弾プリセットManagerへ MagicData と SpiritData をぶち込んで発射！
    bool success = BulletPresetManager::GetInstance()->ExecuteMagic(
        master_, resolvedTarget, *magic, currentSpirit_
    );

    if (success) {
        slotCooldowns_[slotIndex] = magic->cooldownTime;

        DynamicEventPayload payload;
        payload.Set("senderName", master_->GetName());
        payload.Set("magicName", magic->name);
        payload.Set("slotIndex", slotIndex);
        EventManager::GetInstance()->FireDynamicEvent("OnMagicCast", payload);
    }
    return success;
}

json SpiritCasterComponent::Serialize() const {
    json j;
    j["spiritId"] = currentSpirit_.spiritId;
    j["spiritName"] = currentSpirit_.name;
    j["equippedMagicIds"] = currentSpirit_.equippedMagicIds;
    return j;
}

void SpiritCasterComponent::Deserialize(const json& j) {
    int spiritId = j.value("spiritId", 0);
    std::string spiritName = j.value("spiritName", "");

    if (!spiritName.empty() && EquipSpiritByName(spiritName)) {
        // 名前で復元成功
    }
    else {
        EquipSpiritById(spiritId);
    }

    if (j.contains("equippedMagicIds") && j["equippedMagicIds"].is_array()) {
        auto ids = j["equippedMagicIds"].get<std::vector<int>>();
        for (int i = 0; i < 4 && i < static_cast<int>(ids.size()); ++i) {
            currentSpirit_.equippedMagicIds[i] = ids[i];
        }
    }
}

void SpiritCasterComponent::DrawUI() {
#ifdef USE_IMGUI
    if (!ImGui::TreeNode("Spirit Caster Component")) return;

    ImGui::Text("Equipped Spirit: [%d] %s (x%.2f DMG)",
        currentSpirit_.spiritId, currentSpirit_.name.c_str(), currentSpirit_.damageMultiplier);

    // 精霊切り替えコンボボックス（全9種から選択）
    if (ImGui::BeginCombo("Switch Spirit", currentSpirit_.name.c_str())) {
        for (int id = 0; id <= 8; ++id) {
            if (const auto* s = SpiritManager::GetInstance()->GetSpiritById(id)) {
                bool isSelected = (s->spiritId == currentSpirit_.spiritId);
                std::string label = "[" + std::to_string(s->spiritId) + "] " + s->name
                    + (s->isEnemyOnly ? " (Enemy)" : "");
                if (ImGui::Selectable(label.c_str(), isSelected)) {
                    EquipSpirit(*s);
                }
            }
        }
        ImGui::EndCombo();
    }

    ImGui::Separator();
    ImGui::Text("Equipped Magic Slots (4 / %zu learned):", currentSpirit_.learnedMagics.size());

    // 4スロットそれぞれの装備選択＆テスト発射ボタン
    for (int slot = 0; slot < 4; ++slot) {
        ImGui::PushID(slot);
        const MagicData* eqMagic = GetSlotMagic(slot);
        std::string preview = eqMagic ? eqMagic->name : "(Empty)";

        char slotLabel[32];
        snprintf(slotLabel, sizeof(slotLabel), "Slot %d", slot);

        ImGui::SetNextItemWidth(170.0f);
        if (ImGui::BeginCombo(slotLabel, preview.c_str())) {
            for (const auto& m : currentSpirit_.learnedMagics) {
                bool isSelected = (eqMagic && eqMagic->id == m.id);
                if (ImGui::Selectable(m.name.c_str(), isSelected)) {
                    SetMagicSlot(slot, m.id);
                }
            }
            ImGui::EndCombo();
        }

        ImGui::SameLine();
        if (slotCooldowns_[slot] > 0.0f) {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "CD: %.1fs", slotCooldowns_[slot]);
        }
        else {
            if (ImGui::SmallButton("Cast")) {
                CastSlot(slot);
            }
        }
        ImGui::PopID();
    }

    ImGui::TreePop();
#endif
}
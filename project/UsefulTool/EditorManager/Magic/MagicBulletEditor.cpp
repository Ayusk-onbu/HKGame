#include "MagicBulletEditor.h"
#include "DynamicObjectManager.h"
#include "FileSystem.h"
#include "ImGuiManager.h"
#include <cstdio>
#include <algorithm>

namespace {
    const char* kElementNames[] = {
        "None", "Fire", "Water", "Ice", "Wind", "Lightning", "Earth", "Light", "Dark"
    };
    const char* kStatusTypeNames[] = {
        "Attack", "Defense", "Speed", "MaxHealth", "SlipDamage", "Stun"
    };
    const char* kTargetTypeNames[] = {
        "Enemy", "Self", "Area"
    };
    const char* kBehaviorTypeNames[] = {
        "Projectile", "Instant", "Aura"
    };
}

void MagicBulletEditor::DrawUI() {
#ifdef USE_IMGUI
    if (!ImGui::Begin("Spirit & Magic & Bullet Editor")) {
        ImGui::End();
        return;
    }

    if (ImGui::BeginTabBar("MagicSystemTabs")) {
        if (ImGui::BeginTabItem("1. Bullet Presets (弾プリセット)")) {
            DrawBulletPresetTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("2. Spirits & Magics (精霊・16種魔法)")) {
            DrawSpiritAndMagicTab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
#endif
}

void MagicBulletEditor::DrawStatusEffectsEditor(std::vector<StatusEffect>& effects, const char* idPrefix) {
#ifdef USE_IMGUI
    ImGui::PushID(idPrefix);
    ImGui::Text("Status Effects (%zu):", effects.size());
    ImGui::SameLine();
    if (ImGui::SmallButton("+ Add Effect")) {
        effects.push_back(StatusEffect{ StatusType::Attack, 1.2f, 5.0f });
    }

    int removeIdx = -1;
    for (int i = 0; i < static_cast<int>(effects.size()); ++i) {
        ImGui::PushID(i);
        int typeIdx = static_cast<int>(effects[i].statusType);
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::Combo("##Type", &typeIdx, kStatusTypeNames, IM_ARRAYSIZE(kStatusTypeNames))) {
            effects[i].statusType = static_cast<StatusType>(typeIdx);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        ImGui::DragFloat("Mult", &effects[i].multiplier, 0.05f, 0.0f, 10.0f);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        ImGui::DragFloat("Dur(s)", &effects[i].duration, 0.5f, 0.1f, 120.0f);
        ImGui::SameLine();
        if (ImGui::SmallButton("X")) {
            removeIdx = i;
        }
        ImGui::PopID();
    }
    if (removeIdx >= 0) {
        effects.erase(effects.begin() + removeIdx);
    }
    ImGui::PopID();
#endif
}

void MagicBulletEditor::DrawBulletPresetTab() {
#ifdef USE_IMGUI
    auto* mgr = BulletPresetManager::GetInstance();

    // --- ディレクトリ一括保存 / 自動走査リロード ---
    if (ImGui::Button("Save All (Assets/Data/Bullets/)")) {
        mgr->SaveAllToDirectory("Assets/Data/Bullets");
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload Folder")) {
        mgr->LoadFromDirectory("Assets/Data/Bullets");
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Selected As...")) {
        if (const auto* p = mgr->GetPreset(selectedPresetName_)) {
            FileSystem::SaveWithDialog(MagicJsonHelper::SerializeBulletPreset(*p));
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Import JSON...")) {
        json loaded;
        if (FileSystem::LoadWithDialog(loaded)) {
            mgr->DeserializeFromJson(loaded);
        }
    }

    ImGui::Separator();

    // --- 新規プリセット追加 ---
    static char newPresetName[64] = "NewBulletPreset";
    ImGui::SetNextItemWidth(180.0f);
    ImGui::InputText("##NewPresetName", newPresetName, sizeof(newPresetName));
    ImGui::SameLine();
    if (ImGui::Button("+ Create Bullet Preset")) {
        BulletPreset bp;
        bp.name = newPresetName;
        bp.trajectories.push_back("Assets/Splines/Straight.json");
        mgr->RegisterPreset(bp);
        selectedPresetName_ = bp.name;
    }

    ImGui::Separator();

    ImGui::BeginChild("PresetListPane", ImVec2(210.0f, 0.0f), true);
    auto names = mgr->GetPresetNames();
    for (const auto& name : names) {
        bool selected = (selectedPresetName_ == name);
        if (ImGui::Selectable(name.c_str(), selected)) {
            selectedPresetName_ = name;
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("PresetDetailPane", ImVec2(0.0f, 0.0f), true);
    BulletPreset* preset = mgr->GetPresetMutable(selectedPresetName_);
    if (!preset) {
        ImGui::TextDisabled("Select a Bullet Preset from the left list.");
        ImGui::EndChild();
        return;
    }

    ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Editing Bullet: %s.json", preset->name.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete Preset")) {
        mgr->RemovePreset(preset->name);
        selectedPresetName_.clear();
        ImGui::EndChild();
        return;
    }

    ImGui::Separator();
    if (ImGui::InputInt("Bullet Count (発射数)", &preset->count)) {
        preset->count = (std::max)(1, preset->count);
    }
    ImGui::DragFloat("Spawn Interval (間隔秒)", &preset->interval, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat("Arrival Time (到達秒)", &preset->arrivalTime, 0.05f, 0.05f, 10.0f);
    ImGui::DragFloat("Base Power (基礎威力)", &preset->power, 1.0f, 0.0f, 9999.0f);

    int behIdx = static_cast<int>(preset->behaviorType);
    if (ImGui::Combo("Behavior Type", &behIdx, kBehaviorTypeNames, IM_ARRAYSIZE(kBehaviorTypeNames))) {
        preset->behaviorType = static_cast<BehaviorType>(behIdx);
    }

    int tgtIdx = static_cast<int>(preset->targetType);
    if (ImGui::Combo("Target Type", &tgtIdx, kTargetTypeNames, IM_ARRAYSIZE(kTargetTypeNames))) {
        preset->targetType = static_cast<TargetType>(tgtIdx);
    }

    int elemIdx = static_cast<int>(preset->element);
    if (ImGui::Combo("Default Element (邪悪精霊時有効)", &elemIdx, kElementNames, IM_ARRAYSIZE(kElementNames))) {
        preset->element = static_cast<Element>(elemIdx);
    }

    ImGui::Checkbox("Is Homing (ホーミング)", &preset->isHoming);
    ImGui::SameLine();
    ImGui::Checkbox("Is Piercing (貫通)", &preset->isPiercing);

    ImGui::Separator();
    ImGui::Text("Trajectories (エルミート軌道JSONリスト):");
    ImGui::SameLine();
    if (ImGui::SmallButton("+ Add Trajectory")) {
        preset->trajectories.push_back("Assets/Splines/Straight.json");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Match to Count")) {
        while (static_cast<int>(preset->trajectories.size()) < preset->count) {
            preset->trajectories.push_back("Assets/Splines/Straight.json");
        }
        while (static_cast<int>(preset->trajectories.size()) > preset->count) {
            preset->trajectories.pop_back();
        }
    }

    for (int i = 0; i < static_cast<int>(preset->trajectories.size()); ++i) {
        ImGui::PushID(i);
        char pathBuf[256]{};
        strncpy_s(pathBuf, preset->trajectories[i].c_str(), sizeof(pathBuf) - 1);
        char label[32];
        snprintf(label, sizeof(label), "Bullet[%d]", i);
        ImGui::SetNextItemWidth(280.0f);
        if (ImGui::InputText(label, pathBuf, sizeof(pathBuf))) {
            preset->trajectories[i] = pathBuf;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("X")) {
            preset->trajectories.erase(preset->trajectories.begin() + i);
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
    }

    ImGui::Separator();
    DrawStatusEffectsEditor(preset->statusEffects, "BulletEffects");

    ImGui::EndChild();
#endif
}

void MagicBulletEditor::DrawSpiritAndMagicTab() {
#ifdef USE_IMGUI
    auto* spiritMgr = SpiritManager::GetInstance();
    auto* bulletMgr = BulletPresetManager::GetInstance();

    // --- ディレクトリ一括保存 / 自動走査リロード ---
    if (ImGui::Button("Save All (Assets/Data/Spirits/)")) {
        spiritMgr->SaveAllToDirectory("Assets/Data/Spirits");
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload Folder")) {
        spiritMgr->LoadFromDirectory("Assets/Data/Spirits");
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Selected Spirit As...")) {
        if (const auto* s = spiritMgr->GetSpiritById(selectedSpiritId_)) {
            FileSystem::SaveWithDialog(spiritMgr->SerializeSpiritToJson(*s));
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Import JSON...")) {
        json loaded;
        if (FileSystem::LoadWithDialog(loaded)) {
            spiritMgr->DeserializeFromJson(loaded);
        }
    }

    ImGui::Separator();

    ImGui::BeginChild("SpiritMagicListPane", ImVec2(240.0f, 0.0f), true);
    for (int id : spiritMgr->GetAllSpiritIds()) {
        const auto* s = spiritMgr->GetSpiritById(id);
        if (!s) continue;
        std::string label = "[" + std::to_string(s->spiritId) + "] " + s->name
            + (s->isEnemyOnly ? " (Evil)" : "");
        if (ImGui::Selectable(label.c_str(), selectedSpiritId_ == id)) {
            selectedSpiritId_ = id;
            selectedMagicIndex_ = 0;
        }
    }

    ImGui::Separator();
    SpiritData* spirit = spiritMgr->GetSpiritByIdMutable(selectedSpiritId_);
    if (spirit) {
        ImGui::Text("Magics (%zu):", spirit->learnedMagics.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Add Magic")) {
            MagicData nm;
            nm.id = spirit->spiritId * 100 + static_cast<int>(spirit->learnedMagics.size()) + 1;
            nm.name = spirit->name + "_Magic_" + std::to_string(spirit->learnedMagics.size() + 1);
            nm.bulletPresetName = "SingleShot";
            spirit->learnedMagics.push_back(nm);
            selectedMagicIndex_ = static_cast<int>(spirit->learnedMagics.size()) - 1;
        }

        for (int i = 0; i < static_cast<int>(spirit->learnedMagics.size()); ++i) {
            const auto& m = spirit->learnedMagics[i];
            bool isEquipped = (std::find(spirit->equippedMagicIds.begin(), spirit->equippedMagicIds.end(), m.id) != spirit->equippedMagicIds.end());
            std::string mLabel = "[" + std::to_string(m.id) + "] " + m.name + (isEquipped ? " [EQ]" : "");
            if (ImGui::Selectable(mLabel.c_str(), selectedMagicIndex_ == i)) {
                selectedMagicIndex_ = i;
            }
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("SpiritMagicDetailPane", ImVec2(0.0f, 0.0f), true);
    if (!spirit) {
        ImGui::TextDisabled("No spirit loaded.");
        ImGui::EndChild();
        return;
    }

    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "Spirit [%d]: %s.json", spirit->spiritId, spirit->name.c_str());
    int sElemIdx = static_cast<int>(spirit->element);
    if (ImGui::Combo("Spirit Element", &sElemIdx, kElementNames, IM_ARRAYSIZE(kElementNames))) {
        spirit->element = static_cast<Element>(sElemIdx);
    }
    ImGui::DragFloat("Damage Multiplier", &spirit->damageMultiplier, 0.05f, 0.1f, 10.0f);
    ImGui::Checkbox("Enemy Only", &spirit->isEnemyOnly);
    ImGui::SameLine();
    ImGui::Checkbox("Can Use Any Element (邪悪精霊)", &spirit->canUseAnyElement);

    ImGui::Text("Default 4 Equipped Slots:");
    for (int slot = 0; slot < 4; ++slot) {
        ImGui::PushID(slot);
        const MagicData* eq = spirit->GetEquippedMagic(slot);
        std::string preview = eq ? eq->name : "(None)";
        char slotName[32];
        snprintf(slotName, sizeof(slotName), "Slot %d", slot);
        ImGui::SetNextItemWidth(160.0f);
        if (ImGui::BeginCombo(slotName, preview.c_str())) {
            for (const auto& m : spirit->learnedMagics) {
                if (ImGui::Selectable(m.name.c_str(), eq && eq->id == m.id)) {
                    spirit->EquipMagicToSlot(slot, m.id);
                }
            }
            ImGui::EndCombo();
        }
        if (slot % 2 == 0) ImGui::SameLine();
        ImGui::PopID();
    }

    ImGui::Separator();

    if (selectedMagicIndex_ < 0 || selectedMagicIndex_ >= static_cast<int>(spirit->learnedMagics.size())) {
        ImGui::TextDisabled("Select a Magic from the left list.");
        ImGui::EndChild();
        return;
    }

    MagicData& magic = spirit->learnedMagics[selectedMagicIndex_];
    ImGui::TextColored(ImVec4(0.4f, 0.95f, 0.6f, 1.0f), "Editing Magic [%d]: %s", magic.id, magic.name.c_str());

    char mNameBuf[64]{};
    strncpy_s(mNameBuf, magic.name.c_str(), sizeof(mNameBuf) - 1);
    if (ImGui::InputText("Magic Name", mNameBuf, sizeof(mNameBuf))) {
        magic.name = mNameBuf;
    }

    ImGui::DragFloat("Cast Time (詠唱秒)", &magic.castTime, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("Cooldown Time (CT秒)", &magic.cooldownTime, 0.1f, 0.0f, 60.0f);
    ImGui::DragFloat("Magic Power (追加威力)", &magic.power, 1.0f, -500.0f, 9999.0f);

    int mBehIdx = static_cast<int>(magic.behaviorType);
    if (ImGui::Combo("Magic Behavior", &mBehIdx, kBehaviorTypeNames, IM_ARRAYSIZE(kBehaviorTypeNames))) {
        magic.behaviorType = static_cast<BehaviorType>(mBehIdx);
    }

    int mTgtIdx = static_cast<int>(magic.targetType);
    if (ImGui::Combo("Magic Target", &mTgtIdx, kTargetTypeNames, IM_ARRAYSIZE(kTargetTypeNames))) {
        magic.targetType = static_cast<TargetType>(mTgtIdx);
    }

    auto presetNames = bulletMgr->GetPresetNames();
    if (ImGui::BeginCombo("Bullet Preset (使用する弾)", magic.bulletPresetName.c_str())) {
        for (const auto& pName : presetNames) {
            if (ImGui::Selectable(pName.c_str(), magic.bulletPresetName == pName)) {
                magic.bulletPresetName = pName;
            }
        }
        ImGui::EndCombo();
    }

    ImGui::Checkbox("Override Homing (ホーミング付与)", &magic.isHoming);
    ImGui::SameLine();
    ImGui::Checkbox("Override Piercing (貫通付与)", &magic.isPiercing);

    DrawStatusEffectsEditor(magic.statusEffects, "MagicEffects");

    ImGui::Separator();
    ImGui::Text("Live Test Fire:");
    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputText("Caster", testCasterName_, sizeof(testCasterName_));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputText("Target", testTargetName_, sizeof(testTargetName_));
    ImGui::SameLine();
    if (ImGui::Button("Test Cast Now!")) {
        auto* dom = DynamicObjectManager::GetInstance();
        DynamicObject* casterObj = dom->FindObject(testCasterName_);
        DynamicObject* targetObj = (testTargetName_[0] != '\0') ? dom->FindObject(testTargetName_) : nullptr;
        if (casterObj) {
            bulletMgr->ExecuteMagic(casterObj, targetObj, magic, *spirit);
        }
    }

    ImGui::EndChild();
#endif
}

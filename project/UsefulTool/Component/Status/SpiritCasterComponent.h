#pragma once
#include "Component.h"
#include "../../../InGame/DynamicObject/Character/Player/Spirit/Spirit.h"
#include "../../../InGame/DynamicObject/Character/Projectile/Magic/MagicProjectile.h"
#include <array>
#include <vector>

class SpiritCasterComponent : public Component {
public:
    SpiritCasterComponent() = default;
    virtual ~SpiritCasterComponent() = default;

    // DataBindingHub への自動バインド（UIや ActionNode から直接参照可能）
    void OnRegisterBindings() override {
        if (!master_) return;
        BindData("SpiritName", [this]() { return currentSpirit_.name; });
        BindData("SpiritElement", [this]() { return static_cast<int>(currentSpirit_.element); });
        BindData("MagicCD_0", [this]() { return slotCooldowns_[0]; });
        BindData("MagicCD_1", [this]() { return slotCooldowns_[1]; });
        BindData("MagicCD_2", [this]() { return slotCooldowns_[2]; });
        BindData("MagicCD_3", [this]() { return slotCooldowns_[3]; });
    }

    void Update(float deltaTime) override;
    void DrawUI() override;
    std::string GetComponentName() const override { return "SpiritCasterComponent"; }
    json Serialize() const override;
    void Deserialize(const json& j) override;

    // --- 精霊の憑依・切り替え ---
    void EquipSpirit(const SpiritData& spirit);
    bool EquipSpiritById(int spiritId);
    bool EquipSpiritByName(const std::string& spiritName);

    // --- 16種の魔法プールから4スロットへセット ---
    bool SetMagicSlot(int slotIndex, int magicId);

    // --- 魔法の判定・取得・発動 ---
    bool CanCastSlot(int slotIndex) const;
    const MagicData* GetSlotMagic(int slotIndex) const;
    float GetSlotCooldown(int slotIndex) const;
    bool CastSlot(int slotIndex, DynamicObject* target = nullptr);

    const SpiritData& GetCurrentSpirit() const { return currentSpirit_; }
    SpiritData& GetCurrentSpiritMutable() { return currentSpirit_; }

private:
    SpiritData currentSpirit_;
    std::array<float, 4> slotCooldowns_ = { 0.0f, 0.0f, 0.0f, 0.0f };
};
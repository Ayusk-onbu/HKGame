#pragma once
#include "ISingleton.h"
#include "../../../InGame/DynamicObject/Character/Player/Spirit/Spirit.h"
#include "../../../InGame/DynamicObject/Character/Projectile/Magic/MagicProjectile.h"
#include <string>

class MagicBulletEditor : public ISingleton<MagicBulletEditor> {
public:
    friend ISingleton<MagicBulletEditor>;

    void DrawUI();

private:
    void DrawBulletPresetTab();
    void DrawSpiritAndMagicTab();
    void DrawStatusEffectsEditor(std::vector<StatusEffect>& effects, const char* idPrefix);

private:
    std::string selectedPresetName_ = "";
    int selectedSpiritId_ = 0;
    int selectedMagicIndex_ = 0;
    char testCasterName_[64] = "Player";
    char testTargetName_[64] = "";
};
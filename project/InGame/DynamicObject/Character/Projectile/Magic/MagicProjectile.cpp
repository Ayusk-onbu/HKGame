#include "MagicProjectile.h"

#include <algorithm>

namespace fs = std::filesystem;

bool BulletPresetManager::LoadFromDirectory(const std::string& dirPath) {
    loadedDirectory_ = dirPath;
    presets_.clear();

    if (!fs::exists(dirPath) || !fs::is_directory(dirPath)) {
        return false;
    }

    bool anyLoaded = false;
    for (const auto& entry : fs::directory_iterator(dirPath)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;

        if (LoadFromFile(entry.path().string())) {
            anyLoaded = true;
        }
    }
    return anyLoaded;
}

bool BulletPresetManager::SaveAllToDirectory(const std::string& dirPath) const {
    fs::create_directories(dirPath);

    bool allSucceeded = true;
    for (const auto& name : GetPresetNames()) {
        fs::path outPath = fs::path(dirPath) / (name + ".json");
        if (!SavePresetToFile(name, outPath.string())) {
            allSucceeded = false;
        }
    }
    return allSucceeded;
}

bool BulletPresetManager::LoadFromFile(const std::string& filePath) {
    std::ifstream ifs(filePath);
    if (!ifs.is_open()) {
        return false;
    }

    try {
        json j;
        ifs >> j;
        DeserializeFromJson(j);
        return true;
    }
    catch (...) {
        return false;
    }
}

bool BulletPresetManager::SavePresetToFile(const std::string& presetName, const std::string& filePath) const {
    const BulletPreset* preset = GetPreset(presetName);
    if (!preset) return false;

    fs::path p(filePath);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path());
    }

    std::ofstream ofs(filePath);
    if (!ofs.is_open()) {
        return false;
    }

    ofs << MagicJsonHelper::SerializeBulletPreset(*preset).dump(4);
    return true;
}

void BulletPresetManager::DeserializeFromJson(const json& j) {
    // 1. まとめ形式 { "presets": [ ... ] }
    if (j.contains("presets") && j["presets"].is_array()) {
        for (const auto& pj : j["presets"]) {
            BulletPreset preset = MagicJsonHelper::DeserializeBulletPreset(pj);
            presets_[preset.name] = std::move(preset);
        }
        return;
    }

    // 2. 1弾プリセット = 1JSONファイル形式 { "name": "SingleShot", "count": 1, ... }
    if (j.contains("name")) {
        BulletPreset preset = MagicJsonHelper::DeserializeBulletPreset(j);
        presets_[preset.name] = std::move(preset);
    }
}

json BulletPresetManager::SerializeToJson() const {
    json arr = json::array();
    for (const auto& name : GetPresetNames()) {
        arr.push_back(MagicJsonHelper::SerializeBulletPreset(presets_.at(name)));
    }
    return json{ {"presets", arr} };
}

void BulletPresetManager::RegisterPreset(const BulletPreset& preset) {
    presets_[preset.name] = preset;
}

void BulletPresetManager::RemovePreset(const std::string& name) {
    presets_.erase(name);
}

const BulletPreset* BulletPresetManager::GetPreset(const std::string& name) const {
    auto it = presets_.find(name);
    return (it != presets_.end()) ? &it->second : nullptr;
}

BulletPreset* BulletPresetManager::GetPresetMutable(const std::string& name) {
    auto it = presets_.find(name);
    return (it != presets_.end()) ? &it->second : nullptr;
}

std::vector<std::string> BulletPresetManager::GetPresetNames() const {
    std::vector<std::string> names;
    names.reserve(presets_.size());
    for (const auto& [name, _] : presets_) {
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

Element BulletPresetManager::ResolveElement(const SpiritData& spirit, const BulletPreset& preset) const {
    if (spirit.canUseAnyElement) {
        return preset.element;
    }
    return spirit.element;
}

bool BulletPresetManager::ExecuteMagic(
    DynamicObject* caster,
    DynamicObject* target,
    const MagicData& magic,
    const SpiritData& spirit)
{
    if (!caster) return false;

    const BulletPreset* preset = GetPreset(magic.bulletPresetName);
    if (!preset) {
        return false;
    }

    Element finalElem = ResolveElement(spirit, *preset);
    float finalPower = (preset->power + magic.power) * spirit.damageMultiplier;
    bool finalHoming = preset->isHoming || magic.isHoming;
    bool finalPiercing = preset->isPiercing || magic.isPiercing;
    BehaviorType finalBehavior = magic.behaviorType;
    TargetType finalTarget = magic.targetType;

    std::vector<StatusEffect> mergedEffects = preset->statusEffects;
    mergedEffects.insert(mergedEffects.end(), magic.statusEffects.begin(), magic.statusEffects.end());

    int count = std::max(1, preset->count);
    for (int i = 0; i < count; ++i) {
        ResolvedBulletContext ctx;
        ctx.caster = caster;
        ctx.target = target;
        ctx.bulletIndex = i;
        ctx.totalCount = count;

        if (!preset->trajectories.empty()) {
            ctx.trajectoryPath = preset->trajectories[i % preset->trajectories.size()];
        }

        ctx.arrivalTime = preset->arrivalTime;
        ctx.finalPower = finalPower;
        ctx.finalElement = finalElem;
        ctx.behaviorType = finalBehavior;
        ctx.targetType = finalTarget;
        ctx.isHoming = finalHoming;
        ctx.isPiercing = finalPiercing;
        ctx.mergedEffects = mergedEffects;

        float spawnDelay = preset->interval * static_cast<float>(i);
        if (spawnDelay <= 0.0f) {
            if (spawnCallback_) {
                spawnCallback_(ctx);
            }
        }
        else {
            pendingSpawns_.push_back(PendingBulletSpawn{ spawnDelay, std::move(ctx) });
        }
    }

    return true;
}

void BulletPresetManager::Update(float deltaTime) {
    if (pendingSpawns_.empty()) return;

    for (auto it = pendingSpawns_.begin(); it != pendingSpawns_.end(); ) {
        it->delayRemaining -= deltaTime;
        if (it->delayRemaining <= 0.0f) {
            if (spawnCallback_) {
                spawnCallback_(it->context);
            }
            it = pendingSpawns_.erase(it);
        }
        else {
            ++it;
        }
    }
}

#include "Spirit.h"
#include <fstream>
#include <filesystem>
#include <algorithm>

namespace fs = std::filesystem;

bool SpiritManager::LoadFromDirectory(const std::string& dirPath) {
    loadedDirectory_ = dirPath;
    spirits_.clear();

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

bool SpiritManager::SaveAllToDirectory(const std::string& dirPath) const {
    fs::create_directories(dirPath);

    bool allSucceeded = true;
    for (int id : GetAllSpiritIds()) {
        const auto& s = spirits_.at(id);
        std::string safeName = s.name.empty() ? ("Spirit_" + std::to_string(s.spiritId)) : s.name;
        fs::path outPath = fs::path(dirPath) / (safeName + ".json");
        if (!SaveSpiritToFile(id, outPath.string())) {
            allSucceeded = false;
        }
    }
    return allSucceeded;
}

bool SpiritManager::LoadFromFile(const std::string& filePath) {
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

bool SpiritManager::SaveSpiritToFile(int spiritId, const std::string& filePath) const {
    const SpiritData* s = GetSpiritById(spiritId);
    if (!s) return false;

    fs::path p(filePath);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path());
    }

    std::ofstream ofs(filePath);
    if (!ofs.is_open()) {
        return false;
    }

    ofs << SerializeSpiritToJson(*s).dump(4);
    return true;
}

SpiritData SpiritManager::ParseSingleSpirit(const json& sj) const {
    SpiritData s;
    s.spiritId = sj.value("spiritId", 0);
    s.name = sj.value("name", "Spirit");
    s.element = static_cast<Element>(sj.value("element", 0));
    s.isEnemyOnly = sj.value("isEnemyOnly", false);
    s.canUseAnyElement = sj.value("canUseAnyElement", false);
    s.damageMultiplier = sj.value("damageMultiplier", 1.0f);

    if (sj.contains("learnedMagics") && sj["learnedMagics"].is_array()) {
        for (const auto& mj : sj["learnedMagics"]) {
            s.learnedMagics.push_back(MagicJsonHelper::DeserializeMagicData(mj));
        }
    }

    if (sj.contains("equippedMagicIds") && sj["equippedMagicIds"].is_array()) {
        auto eq = sj["equippedMagicIds"].get<std::vector<int>>();
        for (int i = 0; i < 4 && i < static_cast<int>(eq.size()); ++i) {
            s.equippedMagicIds[i] = eq[i];
        }
    }
    else {
        for (int i = 0; i < 4 && i < static_cast<int>(s.learnedMagics.size()); ++i) {
            s.equippedMagicIds[i] = s.learnedMagics[i].id;
        }
    }
    return s;
}

void SpiritManager::DeserializeFromJson(const json& j) {
    // 1. まとめ形式 { "spirits": [ ... ] }
    if (j.contains("spirits") && j["spirits"].is_array()) {
        for (const auto& sj : j["spirits"]) {
            SpiritData s = ParseSingleSpirit(sj);
            spirits_[s.spiritId] = std::move(s);
        }
        return;
    }

    // 2. 1精霊 = 1JSONファイル形式 { "spiritId": ..., "name": ..., "learnedMagics": [...] }
    if (j.contains("spiritId") || j.contains("learnedMagics")) {
        SpiritData s = ParseSingleSpirit(j);
        spirits_[s.spiritId] = std::move(s);
    }
}

json SpiritManager::SerializeSpiritToJson(const SpiritData& s) const {
    json magicsArr = json::array();
    for (const auto& m : s.learnedMagics) {
        magicsArr.push_back(MagicJsonHelper::SerializeMagicData(m));
    }

    return json{
        {"spiritId", s.spiritId},
        {"name", s.name},
        {"element", static_cast<int>(s.element)},
        {"isEnemyOnly", s.isEnemyOnly},
        {"canUseAnyElement", s.canUseAnyElement},
        {"damageMultiplier", s.damageMultiplier},
        {"equippedMagicIds", s.equippedMagicIds},
        {"learnedMagics", magicsArr}
    };
}

json SpiritManager::SerializeToJson() const {
    json spiritsArr = json::array();
    for (int id : GetAllSpiritIds()) {
        spiritsArr.push_back(SerializeSpiritToJson(spirits_.at(id)));
    }
    return json{ {"spirits", spiritsArr} };
}

void SpiritManager::RegisterSpirit(const SpiritData& spirit) {
    spirits_[spirit.spiritId] = spirit;
}

const SpiritData* SpiritManager::GetSpiritById(int spiritId) const {
    auto it = spirits_.find(spiritId);
    return (it != spirits_.end()) ? &it->second : nullptr;
}

SpiritData* SpiritManager::GetSpiritByIdMutable(int spiritId) {
    auto it = spirits_.find(spiritId);
    return (it != spirits_.end()) ? &it->second : nullptr;
}

const SpiritData* SpiritManager::GetSpiritByName(const std::string& name) const {
    for (const auto& [_, s] : spirits_) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

std::vector<const SpiritData*> SpiritManager::GetPlayerSpirits() const {
    std::vector<const SpiritData*> result;
    for (int id : GetAllSpiritIds()) {
        const auto& s = spirits_.at(id);
        if (!s.isEnemyOnly) {
            result.push_back(&s);
        }
    }
    return result;
}

const SpiritData* SpiritManager::GetEnemyEvilSpirit() const {
    for (const auto& [_, s] : spirits_) {
        if (s.isEnemyOnly) return &s;
    }
    return nullptr;
}

std::vector<int> SpiritManager::GetAllSpiritIds() const {
    std::vector<int> ids;
    ids.reserve(spirits_.size());
    for (const auto& [id, _] : spirits_) ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    return ids;
}
#pragma once
#include "../../../Magic/Magic.h"
#include "ISingleton.h"
#include "FileSystem.h"
#include <array>
#include <unordered_map>
#include <vector>
#include <string>

// 精霊データ（全9種：プレイヤー用8種 ＋ Enemy用邪悪精霊1種）
struct SpiritData {
    int spiritId = 0;                          // 0～7: 8精霊, 8: Enemy用邪悪精霊
    std::string name = "FireSpirit";           // 精霊名
    Element element = Element::Fire;           // 精霊が司る属性
    bool isEnemyOnly = false;                  // Enemy専用かどうか
    bool canUseAnyElement = false;             // trueなら全属性OK（邪悪精霊用）
    float damageMultiplier = 1.0f;             // 精霊のダメージ倍率

    // その精霊が持つ全魔法プール（16種など）
    std::vector<MagicData> learnedMagics;

    // 遊ぶときにその中から4つ選んでセットするスロット（MagicData::id を格納、-1は未装備）
    std::array<int, 4> equippedMagicIds = { -1, -1, -1, -1 };

    // --- ヘルパーメソッド ---
    const MagicData* FindMagicById(int magicId) const {
        for (const auto& m : learnedMagics) {
            if (m.id == magicId) return &m;
        }
        return nullptr;
    }

    const MagicData* FindMagicByName(const std::string& magicName) const {
        for (const auto& m : learnedMagics) {
            if (m.name == magicName) return &m;
        }
        return nullptr;
    }

    // 16種のプールから4スロットの好きな位置にセット
    bool EquipMagicToSlot(int slotIndex, int magicId) {
        if (slotIndex < 0 || slotIndex >= 4) return false;
        if (!FindMagicById(magicId)) return false;
        equippedMagicIds[slotIndex] = magicId;
        return true;
    }

    // 装備中のスロット(0～3)の魔法を取得
    const MagicData* GetEquippedMagic(int slotIndex) const {
        if (slotIndex < 0 || slotIndex >= 4) return nullptr;
        int id = equippedMagicIds[slotIndex];
        return (id >= 0) ? FindMagicById(id) : nullptr;
    }
};

// 全9種の精霊マスターデータを管理する Manager
class SpiritManager : public ISingleton<SpiritManager> {
public:
    friend ISingleton<SpiritManager>;

    // 指定ディレクトリ内の全 .json を自動走査してロード（1精霊 = 1JSONファイル）
    bool LoadFromDirectory(const std::string& dirPath = "Assets/Data/Spirits");
    // 全精霊をそれぞれ <dirPath>/<spirit.name>.json として一括保存
    bool SaveAllToDirectory(const std::string& dirPath = "Assets/Data/Spirits") const;

    // 単体JSONファイルのロード / セーブ
    bool LoadFromFile(const std::string& filePath);
    bool SaveSpiritToFile(int spiritId, const std::string& filePath) const;

    // JSONオブジェクトとの直接変換（単体形式・配列形式の両対応）
    void DeserializeFromJson(const json& j);
    json SerializeSpiritToJson(const SpiritData& s) const;
    json SerializeToJson() const;

    void RegisterSpirit(const SpiritData& spirit);
    void Clear() { spirits_.clear(); }

    const SpiritData* GetSpiritById(int spiritId) const;
    SpiritData* GetSpiritByIdMutable(int spiritId);
    const SpiritData* GetSpiritByName(const std::string& name) const;
    std::vector<const SpiritData*> GetPlayerSpirits() const; // 8種のみ取得
    const SpiritData* GetEnemyEvilSpirit() const;            // Enemy用邪悪精霊を取得
    std::vector<int> GetAllSpiritIds() const;

    const std::string& GetLoadedDirectory() const { return loadedDirectory_; }

private:
    SpiritData ParseSingleSpirit(const json& sj) const;

private:
    std::unordered_map<int, SpiritData> spirits_;
    std::string loadedDirectory_ = "Assets/Data/Spirits";
};
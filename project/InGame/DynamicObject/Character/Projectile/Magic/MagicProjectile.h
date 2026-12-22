#pragma once
#include "../../../Magic/Magic.h"
#include "../../Player/Spirit/Spirit.h"
#include "ISingleton.h"
#include <unordered_map>
#include <vector>
#include <functional>
#include <string>

class BulletPresetManager : public ISingleton<BulletPresetManager> {
public:
    friend ISingleton<BulletPresetManager>;

    using BulletSpawnCallback = std::function<void(const ResolvedBulletContext& ctx)>;

    // 指定ディレクトリ内の全 .json を自動走査してロード（1弾プリセット = 1JSONファイル）
    bool LoadFromDirectory(const std::string& dirPath = "Assets/Data/Bullets");
    // 全弾プリセットをそれぞれ <dirPath>/<preset.name>.json として一括保存
    bool SaveAllToDirectory(const std::string& dirPath = "Assets/Data/Bullets") const;

    // 単体JSONファイルのロード / セーブ
    bool LoadFromFile(const std::string& filePath);
    bool SavePresetToFile(const std::string& presetName, const std::string& filePath) const;

    // JSONオブジェクトとの直接変換（単体形式・配列形式の両対応）
    void DeserializeFromJson(const json& j);
    json SerializeToJson() const;

    void Update(float deltaTime); // インターバル付きの連続発射キューを処理

    // --- 弾プリセットの登録・取得・削除 ---
    void RegisterPreset(const BulletPreset& preset);
    void RemovePreset(const std::string& name);
    void Clear() { presets_.clear(); }

    const BulletPreset* GetPreset(const std::string& name) const;
    BulletPreset* GetPresetMutable(const std::string& name);
    std::vector<std::string> GetPresetNames() const;

    void SetSpawnCallback(BulletSpawnCallback callback) { spawnCallback_ = std::move(callback); }

    // 魔法発動のメイン関数：弾プリセットを選び、MagicData と SpiritData をぶち込んで発射
    bool ExecuteMagic(
        DynamicObject* caster,
        DynamicObject* target,
        const MagicData& magic,
        const SpiritData& spirit
    );

    const std::string& GetLoadedDirectory() const { return loadedDirectory_; }

private:
    struct PendingBulletSpawn {
        float delayRemaining = 0.0f;
        ResolvedBulletContext context;
    };

    Element ResolveElement(const SpiritData& spirit, const BulletPreset& preset) const;

private:
    std::unordered_map<std::string, BulletPreset> presets_;
    std::vector<PendingBulletSpawn> pendingSpawns_;
    BulletSpawnCallback spawnCallback_;
    std::string loadedDirectory_ = "Assets/Data/Bullets";
};
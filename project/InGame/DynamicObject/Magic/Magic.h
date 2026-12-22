#pragma once
#include "../../../UsefulTool/Component/Status/GameplayTypes.h"
#include "FileSystem.h"
#include <vector>
#include <string>

class DynamicObject;

// --- 誰を対象にするか ---
enum class TargetType {
    Enemy,      // 敵（ホーミング弾やターゲット指定）
    Self,       // 自分（バフや回復など）
    Area        // 指定座標・周囲（設置魔法など）
};

// --- どうやって発動するか（挙動） ---
enum class BehaviorType {
    Projectile, // 弾を飛ばす（エルミートスプライン軌道を使う）
    Instant,    // 即時発動（自分へのバフや、即着弾の雷など）
    Aura        // 自分の周囲に展開して追従する
};

// =========================================================
// 1. 球プリセット（BulletPresetManager で保管するベースデータ）
// =========================================================
struct BulletPreset {
    std::string name = "DefaultBullet";        // プリセット名（検索キー）
    int count = 1;                             // 全部で何個の弾か
    std::vector<std::string> trajectories;     // 弾の数分の軌道（スプラインJSONパス等）
    float interval = 0.0f;                     // 弾同士の発射インターバル（秒）
    float arrivalTime = 1.0f;                  // 到達までの時間（スプライン進行時間）
    float power = 10.0f;                       // 弾の基礎攻撃力

    BehaviorType behaviorType = BehaviorType::Projectile;
    std::vector<StatusEffect> statusEffects;   // 弾固有の状態異常・バフ
    TargetType targetType = TargetType::Enemy;
    bool isHoming = false;                     // ホーミングするかどうか
    bool isPiercing = false;                   // 貫通するかどうか
    Element element = Element::None;           // プリセット属性（邪悪精霊などでそのまま活きる）
};

// =========================================================
// 2. 魔法データ（精霊ごとに16種など所持し、4つ選んで使う）
// =========================================================
struct MagicData {
    int id = 0;                                // 識別ID
    std::string name = "Magic";                // 魔法名
    float castTime = 0.0f;                     // 詠唱時間（秒）
    float cooldownTime = 1.0f;                 // クールタイム（秒）
    BehaviorType behaviorType = BehaviorType::Projectile;

    float power = 0.0f;                        // 魔法の威力（弾の基礎攻撃力に加算/乗算）
    std::vector<StatusEffect> statusEffects;   // 魔法が付与する状態異常・バフ
    TargetType targetType = TargetType::Enemy;

    std::string bulletPresetName = "";         // 使用する弾プリセットの名前
    bool isHoming = false;                     // 魔法側からのホーミング指定
    bool isPiercing = false;                   // 魔法側からの貫通指定
};

// =========================================================
// 3. 発射時に BulletPreset + MagicData + SpiritData を合成した結果
//    （弾生成関数・ProjectileComponent にそのままぶち込むデータ）
// =========================================================
struct ResolvedBulletContext {
    DynamicObject* caster = nullptr;           // 発射者
    DynamicObject* target = nullptr;           // 狙う対象（ホーミング用）

    int bulletIndex = 0;                       // 何発目の弾か (0 ～ totalCount - 1)
    int totalCount = 1;                        // 全部で何発か
    std::string trajectoryPath = "";           // この弾が辿るエルミート軌道JSONパス
    float arrivalTime = 1.0f;                  // 到達までの時間

    float finalPower = 10.0f;                  // 合成後の最終攻撃力
    Element finalElement = Element::None;      // 精霊から決定された最終属性
    BehaviorType behaviorType = BehaviorType::Projectile;
    TargetType targetType = TargetType::Enemy;
    bool isHoming = false;                     // 合成後ホーミングフラグ
    bool isPiercing = false;                   // 合成後貫通フラグ
    std::vector<StatusEffect> mergedEffects;   // 弾＋魔法の統合バフ・デバフ
};

// =========================================================
// JSON シリアライズ / デシリアライズ ヘルパー
// =========================================================
namespace MagicJsonHelper {
    inline json SerializeStatusEffect(const StatusEffect& e) {
        return json{
            {"statusType", static_cast<int>(e.statusType)},
            {"multiplier", e.multiplier},
            {"duration", e.duration}
        };
    }

    inline StatusEffect DeserializeStatusEffect(const json& j) {
        StatusEffect e{};
        e.statusType = static_cast<StatusType>(j.value("statusType", 0));
        e.multiplier = j.value("multiplier", 1.0f);
        e.duration = j.value("duration", 5.0f);
        return e;
    }

    inline json SerializeBulletPreset(const BulletPreset& b) {
        json effects = json::array();
        for (const auto& e : b.statusEffects) effects.push_back(SerializeStatusEffect(e));
        return json{
            {"name", b.name},
            {"count", b.count},
            {"trajectories", b.trajectories},
            {"interval", b.interval},
            {"arrivalTime", b.arrivalTime},
            {"power", b.power},
            {"behaviorType", static_cast<int>(b.behaviorType)},
            {"statusEffects", effects},
            {"targetType", static_cast<int>(b.targetType)},
            {"isHoming", b.isHoming},
            {"isPiercing", b.isPiercing},
            {"element", static_cast<int>(b.element)}
        };
    }

    inline BulletPreset DeserializeBulletPreset(const json& j) {
        BulletPreset b;
        b.name = j.value("name", "DefaultBullet");
        b.count = j.value("count", 1);
        if (j.contains("trajectories") && j["trajectories"].is_array()) {
            b.trajectories = j["trajectories"].get<std::vector<std::string>>();
        }
        b.interval = j.value("interval", 0.0f);
        b.arrivalTime = j.value("arrivalTime", 1.0f);
        b.power = j.value("power", 10.0f);
        b.behaviorType = static_cast<BehaviorType>(j.value("behaviorType", 0));
        if (j.contains("statusEffects") && j["statusEffects"].is_array()) {
            for (const auto& ej : j["statusEffects"]) {
                b.statusEffects.push_back(DeserializeStatusEffect(ej));
            }
        }
        b.targetType = static_cast<TargetType>(j.value("targetType", 0));
        b.isHoming = j.value("isHoming", false);
        b.isPiercing = j.value("isPiercing", false);
        b.element = static_cast<Element>(j.value("element", 0));
        return b;
    }

    inline json SerializeMagicData(const MagicData& m) {
        json effects = json::array();
        for (const auto& e : m.statusEffects) effects.push_back(SerializeStatusEffect(e));
        return json{
            {"id", m.id},
            {"name", m.name},
            {"castTime", m.castTime},
            {"cooldownTime", m.cooldownTime},
            {"behaviorType", static_cast<int>(m.behaviorType)},
            {"power", m.power},
            {"statusEffects", effects},
            {"targetType", static_cast<int>(m.targetType)},
            {"bulletPresetName", m.bulletPresetName},
            {"isHoming", m.isHoming},
            {"isPiercing", m.isPiercing}
        };
    }

    inline MagicData DeserializeMagicData(const json& j) {
        MagicData m;
        m.id = j.value("id", 0);
        m.name = j.value("name", "Magic");
        m.castTime = j.value("castTime", 0.0f);
        m.cooldownTime = j.value("cooldownTime", 1.0f);
        m.behaviorType = static_cast<BehaviorType>(j.value("behaviorType", 0));
        m.power = j.value("power", 0.0f);
        if (j.contains("statusEffects") && j["statusEffects"].is_array()) {
            for (const auto& ej : j["statusEffects"]) {
                m.statusEffects.push_back(DeserializeStatusEffect(ej));
            }
        }
        m.targetType = static_cast<TargetType>(j.value("targetType", 0));
        m.bulletPresetName = j.value("bulletPresetName", "");
        m.isHoming = j.value("isHoming", false);
        m.isPiercing = j.value("isPiercing", false);
        return m;
    }
}
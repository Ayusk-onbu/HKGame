#pragma once
#include "InputHandler.h"
#include "DataBindingHub.h"
#include "EventManager.h"
#include <string>
#include <vector>
#include <functional>

class DynamicObject;
struct ActionNode;

enum class ActionStatus {
	Running,// 実行中
	Success,// 行動完了
	Failure // 失敗・中断
};

struct ActionContext {
	DynamicObject* owner = nullptr;
	const ActionNode* node = nullptr;
	const CommandState& input;
	float deltaTime = 0.0f;
	float elapsedTime = 0.0f; // 経過時間
	float normalizedTime = 0.0f;// (0.0 ～ 1.0)
	bool isCurrentNode = false;// 
};

struct ActionNode {
	// 構造に必要な情報
	int id = 0;
	std::string name = "Action";
	std::vector<int> nextNodeIds;// 遷移先のID

	// 使用する関数名
	std::string evalFuncName = "";// 評価関数名
	std::string enterFuncName = "";// 開始処理名
	std::string updateFuncName = "";// 更新処理名
	std::string exitFuncName = "";// 終了時名

	// 自由に使うための汎用パラメータ
	float param1 = 0.0f;
	float param2 = 0.0f;
	std::string paramStr = "";// DataBindゲット用

	// 行動パラメータ
	float duration = 0.0f;// 0.0fなら無制限
	float cancelableTime = 0.0f;// この時間以降派生評価
	float activeBonus = 0.25f;// 実行中なら評価値にボーナスをつける(継続目的)
	float baseScore = 0.0f;// 基本スコア

	// 移動システムへの介入
	bool allowMovement = false;
	float speedMultiplier = 1.0f;

	// 既存コンポーネントとの連携用
	std::string animName = "";// 再生する名前
	bool animLoop = false;
	float motionMultiplier = 1.0f;
	bool resetHitHistory = false;// ヒット履歴を残すかどうか
	std::string onEnterEvent = "";// 開始時のイベント
	std::string onExitEvent = "";// 終了時のイベント

	// エディタ上の表示座標（JSON保存対応）
	float editorPosX = 0.0f;
	float editorPosY = 0.0f;
	bool hasEditorPos = false;

	// 評価実行
	float Evaluate(const ActionContext& ctx)const;
};
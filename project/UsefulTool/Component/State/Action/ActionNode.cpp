#include "ActionNode.h"
#include "ActionLogicRegistry.h"

float ActionNode::Evaluate(const ActionContext& ctx)const {
	if (evalFuncName.empty())return 0.0f;

	auto evalFunc = ActionLogicRegistry::GetInstance()->GetEval(evalFuncName);
	if (!evalFunc)return 0.0f;

	float score = evalFunc(ctx);
	if (score <= 0.0f) {
		return 0.0f;// 0以下は実行不可
	}

	float total = baseScore + score;
	// 実行中なら評価ボーナス
	if (ctx.isCurrentNode) {
		total += activeBonus;
	}
	return total;
}
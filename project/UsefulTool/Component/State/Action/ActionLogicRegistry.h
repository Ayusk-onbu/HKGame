#pragma once
#include "ISingleton.h"
#include "ActionNode.h"
#include <unordered_map>
#include <functional>
#include <string>
#include <vector>

class ActionLogicRegistry :
	public ISingleton<ActionLogicRegistry>
{
public:
	friend ISingleton<ActionLogicRegistry>;

public:

	using EvalFunc = std::function<float(const ActionContext& ctx)>;
	using EnterFunc = std::function<void(const ActionContext& ctx)>;
	using UpdateFunc = std::function<ActionStatus(const ActionContext& ctx)>;
	using ExitFunc = std::function<void(const ActionContext& ctx)>;

public:
	// 初期の一括登録
	void InitializeDegaultLogics();

	// 登録ロジック
	void RegisterEval(const std::string& name, EvalFunc func) { evalFuncs_[name] = std::move(func); }
	void RegisterEnter(const std::string& name, EnterFunc func) { enterFuncs_[name] = std::move(func); }
	void RegisterUpdate(const std::string& name, UpdateFunc func) { updateFuncs_[name] = std::move(func); }
	void RegisterExit(const std::string& name, ExitFunc func) { exitFuncs_[name] = std::move(func); }

	// 名前から関数を取得
	EvalFunc GetEval(const std::string& name)const;
	EnterFunc GetEnter(const std::string& name)const;
	UpdateFunc GetUpdate(const std::string& name)const;
	ExitFunc GetExit(const std::string& name)const;

	// 登録済み一覧の取得
	std::vector<std::string>GetEvalNames()const;
	std::vector<std::string>GetEnterNames()const;
	std::vector<std::string>GetUpdateNames()const;
	std::vector<std::string>GetExitNames()const;

	// ImGui専用
	bool DrawFuncPicker(const char* label, std::string& targetName, const std::vector<std::string>& candidates)const;

private:
	void InitializeEvalLogic();
	void InitializeEnterLogic();
	void InitializeUpdateLogic();
	void InitializeExitLogic();

private:
	std::unordered_map<std::string, EvalFunc> evalFuncs_;
	std::unordered_map<std::string, EnterFunc>enterFuncs_;
	std::unordered_map<std::string, UpdateFunc>updateFuncs_;
	std::unordered_map<std::string, ExitFunc>exitFuncs_;
};
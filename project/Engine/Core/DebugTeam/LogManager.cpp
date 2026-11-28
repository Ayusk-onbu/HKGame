#include "LogManager.h"
#include "Chronos.h"

void LogManager::Initialize() {
	Log::Initialize();
}

void LogManager::Finalize() {
	Log::Finalize();
}

void LogManager::RecordLog(const std::string& message, LogLevel level) {
	// ゲーム開始してからの時間
	float elapsedTime = Chronos::GetInstance()->GetTotalTime();
	std::string elapsedTimeStr = std::format("{}", elapsedTime);

	// 最大数を超えた場合破棄
	if (logs_.size() > kMaxLogs) {
		logs_.pop_front();
	}
	logs_.push_back({elapsedTimeStr, level, message});

	const char* levelStr = level == LogLevel::Info ? "[Info]" :
						   level == LogLevel::Error ? "[Error]" :
						   level == LogLevel::DebugInfo ? "[DebugInfo]" :
													  "[Warn]";

	std::string formatted = std::format("[{}],{},{}", elapsedTimeStr, levelStr, message);

	Log::ViewFile(formatted);
}
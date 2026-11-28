#pragma once
#include "Log.h"
#include "ISingleton.h"
#include <string>
#include <vector>
#include <deque>
#include <chrono>
#include <format>
#include <sstream>
#include <type_traits>

// ログの危険度
enum class LogLevel {
	Info,
	Warning,
	Error,
	DebugInfo,
};

// 送るログのデータ
struct LogEntry {
	std::string timestamp;
	LogLevel level;
	std::string message;
};

class LogManager :
	public ISingleton<LogManager>
{
	friend class ISingleton<LogManager>;
public:
	LogManager() = default;
	~LogManager()override = default;
public:
	void Initialize();
	// 終わってもいい
	void Finalize();

	template<typename T>
	void AddLog(const T& value, LogLevel level = LogLevel::Info) {
		std::string msg = ToStringAny(value);
		RecordLog(msg, level);
	}

	template<typename... Args>
	void AddLogFormat(std::format_string<Args...>fmt, Args&&... args) {
		std::string msg = std::format(fmt, std::forward<Args>(args)...);
		RecordLog(msg, LogLevel::Info);
	}

	const std::deque<LogEntry>& GetLogs()const { return logs_; }
	void Clear() { logs_.clear(); }

private:
	// 保存する際に時間を付与
	void RecordLog(const std::string& message, LogLevel level);

	// どんな型でも変換するためのヘルパー
	template<typename T>
	std::string ToStringAny(const T& value) {
		if constexpr (std::is_same_v<std::decay_t<T>, std::string>) {
			// そのまんま
			return value;
		}
		else if constexpr (std::is_same_v<std::decay<T>, const char*> || std::is_same_v<std::decay<T>, char*>) {
			// 見ての通り
			return std::string(value);
		}
		else if constexpr (std::is_same_v<std::decay<T>, std::wstring> || std::is_same_v<std::decay<T>, const wchar_t*>) {
			// L””に対応
			return ConvertString(value);
		}
		else if constexpr (std::is_arithmetic_v<std::decay<T>>) {
			// 整数型、浮動小数点型
			return std::to_string(value);
		}
		else {
			// 自作構造体でoperator<< を定義していた場合使用可能
			std::ostringstream oss;
			oss << value;
			return oss.str();
		}
	}

private:
	std::deque<LogEntry> logs_;
	static constexpr size_t kMaxLogs = 10000;
};
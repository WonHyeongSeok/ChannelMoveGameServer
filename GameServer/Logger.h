#pragma once
#include <fstream>
#include <mutex>
#include <string>
#include <sstream>
#include <chrono>
#include <iomanip>
#include <filesystem>

// ============================================================
//  Log levels
// ============================================================
enum class LogLevel
{
    INFO,    // Normal operational messages  -> logs/info_YYYYMMDD.txt
    WARNING, // Unexpected but recoverable   -> logs/info_YYYYMMDD.txt
    ERR,     // Errors that need attention   -> logs/error_YYYYMMDD.txt
                                             // (also mirrored to info log)
};

// ============================================================
//  Logger  (singleton)
//
//  Thread-safe file logger with daily log rotation.
//
//  Output files (created inside the "logs/" subdirectory
//  relative to the working directory):
//      logs/info_YYYYMMDD.txt   — INFO + WARNING entries
//      logs/error_YYYYMMDD.txt  — ERROR entries only
//
//  Each line format:
//      [2026-03-02 15:30:00.123] [INFO   ] message text
//
//  Usage (direct):
//      Logger::Instance().Write(LogLevel::INFO, "Server started");
//      Logger::Instance().Write(LogLevel::ERR,  "DB open failed");
//
//  Usage (macros — recommended):
//      LOG_INFO("Player logged in: " << name);
//      LOG_WARN("Session count high: " << count);
//      LOG_ERROR("DB query failed: " << err);
// ============================================================
class Logger
{
public:
    static Logger& Instance();

    // Write a message at the given level.
    // Thread-safe; creates/rotates files automatically.
    void Write(LogLevel level, const std::string& message);

    // Flush both open file streams.
    void Flush();

    // Close file streams (called at shutdown).
    void Close();

private:
    Logger()  = default;
    ~Logger() { Close(); }

    // Returns "YYYYMMDD" for today.
    static std::string TodayString();

    // Returns a timestamp string "[YYYY-MM-DD HH:MM:SS.mmm]".
    static std::string Timestamp();

    // Level label padded to 7 chars.
    static const char* LevelLabel(LogLevel level);

    // Open / rotate files if the date has changed.
    void EnsureFiles();

    std::mutex    _mutex;
    std::ofstream _infoFile;
    std::ofstream _errorFile;
    std::string   _currentDate;  // "YYYYMMDD" of the currently open files
};

// ============================================================
//  Convenience macros
//  Accept streaming expressions: LOG_INFO("x=" << x);
// ============================================================
#define LOG_INFO(expr) \
    do { \
        std::ostringstream _oss; \
        _oss << expr; \
        Logger::Instance().Write(LogLevel::INFO, _oss.str()); \
    } while(0)

#define LOG_WARN(expr) \
    do { \
        std::ostringstream _oss; \
        _oss << expr; \
        Logger::Instance().Write(LogLevel::WARNING, _oss.str()); \
    } while(0)

#define LOG_ERROR(expr) \
    do { \
        std::ostringstream _oss; \
        _oss << expr; \
        Logger::Instance().Write(LogLevel::ERR, _oss.str()); \
    } while(0)

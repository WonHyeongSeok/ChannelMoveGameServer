#include "pch.h"
#include "Logger.h"

// ============================================================
//  Singleton
// ============================================================
Logger& Logger::Instance()
{
    static Logger instance;
    return instance;
}

// ============================================================
//  Write
// ============================================================
void Logger::Write(LogLevel level, const std::string& message)
{
    std::lock_guard<std::mutex> lock(_mutex);

    EnsureFiles();

    std::string ts    = Timestamp();
    const char* label = LevelLabel(level);

    // Format:  [timestamp] [LEVEL  ] message
    std::string line = ts + " [" + label + "] " + message + "\n";

    // Always write to info file (INFO / WARNING / ERROR all go here)
    if (_infoFile.is_open())
        _infoFile << line;

    // Errors are additionally written to the dedicated error file
    if (level == LogLevel::ERR && _errorFile.is_open())
        _errorFile << line;

    // Mirror to console
    if (level == LogLevel::ERR)
        std::cerr << line;
    else
        std::cout << line;

    // Flush immediately on errors so nothing is lost on crash
    if (level == LogLevel::ERR)
    {
        if (_infoFile.is_open())  _infoFile.flush();
        if (_errorFile.is_open()) _errorFile.flush();
    }
}

// ============================================================
//  Flush
// ============================================================
void Logger::Flush()
{
    std::lock_guard<std::mutex> lock(_mutex);
    if (_infoFile.is_open())  _infoFile.flush();
    if (_errorFile.is_open()) _errorFile.flush();
}

// ============================================================
//  Close
// ============================================================
void Logger::Close()
{
    std::lock_guard<std::mutex> lock(_mutex);
    if (_infoFile.is_open())  _infoFile.close();
    if (_errorFile.is_open()) _errorFile.close();
}

// ============================================================
//  EnsureFiles
//  Opens new files when the date changes (daily rotation).
//  Caller must already hold _mutex.
// ============================================================
void Logger::EnsureFiles()
{
    std::string today = TodayString();
    if (today == _currentDate && _infoFile.is_open())
        return;

    // Close previous files if open
    if (_infoFile.is_open())  _infoFile.close();
    if (_errorFile.is_open()) _errorFile.close();

    _currentDate = today;

    // Create "logs/" directory if it does not exist
    std::filesystem::create_directories("logs");

    std::string infoPath  = "logs/info_"  + today + ".txt";
    std::string errorPath = "logs/error_" + today + ".txt";

    // Open in append mode so log continues across restarts on the same day
    _infoFile.open(infoPath,  std::ios::app);
    _errorFile.open(errorPath, std::ios::app);

    if (!_infoFile.is_open())
        std::cerr << "[Logger] Failed to open info log: " << infoPath << std::endl;

    if (!_errorFile.is_open())
        std::cerr << "[Logger] Failed to open error log: " << errorPath << std::endl;
}

// ============================================================
//  TodayString  — "YYYYMMDD"
// ============================================================
std::string Logger::TodayString()
{
    auto now   = std::chrono::system_clock::now();
    auto timet = std::chrono::system_clock::to_time_t(now);

    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &timet);
#else
    localtime_r(&timet, &tm);
#endif

    char buf[16];
    std::strftime(buf, sizeof(buf), "%Y%m%d", &tm);
    return buf;
}

// ============================================================
//  Timestamp  — "[YYYY-MM-DD HH:MM:SS.mmm]"
// ============================================================
std::string Logger::Timestamp()
{
    auto now  = std::chrono::system_clock::now();
    auto ms   = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now.time_since_epoch()) % 1000;
    auto timet = std::chrono::system_clock::to_time_t(now);

    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &timet);
#else
    localtime_r(&timet, &tm);
#endif

    std::ostringstream oss;
    oss << std::put_time(&tm, "[%Y-%m-%d %H:%M:%S");
    oss << '.' << std::setfill('0') << std::setw(3) << ms.count() << ']';
    return oss.str();
}

// ============================================================
//  LevelLabel — fixed-width label for alignment
// ============================================================
const char* Logger::LevelLabel(LogLevel level)
{
    switch (level)
    {
    case LogLevel::INFO:    return "INFO   ";
    case LogLevel::WARNING: return "WARNING";
    case LogLevel::ERR:     return "ERROR  ";
    default:                return "UNKNOWN";
    }
}

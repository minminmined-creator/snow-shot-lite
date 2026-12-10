#ifndef SNOW_SHOT_DIAGNOSTICS_DIAGNOSTICS_H
#define SNOW_SHOT_DIAGNOSTICS_DIAGNOSTICS_H

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>

class QProcessEnvironment;

namespace snow_shot::diagnostics {

#ifdef Q_OS_WIN
using WindowsEventVisitor = std::function<bool(const QString&)>;
using WindowsEventReader =
    std::function<quint32(const QDateTime&, const QDateTime&, const WindowsEventVisitor&)>;
#endif

struct DiagnosticsOptions {
    QStringList directories;
    QString version;
    QString revision;
    QString buildConfiguration;
    bool installMessageHandler = true;
    bool mirrorToConsole = true;
    bool waitForInitialFlush = true;
    qsizetype queueBytes = 4 * 1024 * 1024;
    qsizetype queueRecords = 4096;
    qint64 segmentBytes = 10 * 1024 * 1024;
    qint64 dailyBytes = 50 * 1024 * 1024;
    qint64 totalBytes = 256 * 1024 * 1024;
    std::function<QDateTime()> clock = [] { return QDateTime::currentDateTime(); };
    std::function<bool(const QString&)> removeFile;
    std::function<bool(const QString&, const QByteArray&)> appendFile;
#ifdef Q_OS_WIN
    WindowsEventReader windowsEventReader;
#endif
};

struct DiagnosticsStatus {
    QString directory;
    QString currentFile;
    QString fallbackReason;
    QString lastError;
    QString sessionId;
    bool loggingAvailable = false;
    bool exporting = false;
    qint64 bytes = 0;
    quint64 droppedRecords = 0;

    friend bool operator==(const DiagnosticsStatus& a, const DiagnosticsStatus& b) {
        return a.directory == b.directory && a.currentFile == b.currentFile &&
               a.fallbackReason == b.fallbackReason && a.lastError == b.lastError &&
               a.sessionId == b.sessionId && a.loggingAvailable == b.loggingAvailable &&
               a.exporting == b.exporting && a.bytes == b.bytes &&
               a.droppedRecords == b.droppedRecords;
    }
};

struct LogExportResult {
    bool success = false;
    QString path;
    QString error;
};

// Owns the session marker and emergency file during Qt startup.
class DiagnosticsStartup final {
  public:
    explicit DiagnosticsStartup(DiagnosticsOptions options);
    ~DiagnosticsStartup();
    DiagnosticsStartup(DiagnosticsStartup&&) noexcept;

  private:
    friend class DiagnosticsService;
    struct Data;
    std::unique_ptr<Data> m_data;
};

class DiagnosticsService final : public QObject {
    Q_OBJECT
  public:
    explicit DiagnosticsService(QObject* parent = nullptr);
    ~DiagnosticsService() override;
    static DiagnosticsService& instance();
    bool initialize(DiagnosticsOptions options);
    bool startPrepared(DiagnosticsStartup&& startup);
    void shutdown();
    DiagnosticsOptions options() const;
    DiagnosticsStatus status() const;
    QStringList directories() const;
    QProcessEnvironment childProcessEnvironment() const;
    void record(QtMsgType level, const QString& category, const QString& event,
                const QString& message = {}, const QJsonObject& fields = {},
                const QMessageLogContext& context = {}) noexcept;
    bool flush(std::chrono::milliseconds timeout = std::chrono::seconds(2));
    void requestMaintenance();
    std::shared_future<LogExportResult> exportDay(const QDate& date);
    std::shared_future<LogExportResult> exportLogs();
    void protectSnapshot(const QString& path);
    void discardSnapshot(const QString& path);
    static QString sanitize(QString text);

  signals:
    void statusChanged();

  private:
    struct Impl;
    std::shared_future<LogExportResult> startExport(std::optional<QDate> date);
    // Readers retain their session while a storage migration publishes its replacement.
    std::shared_ptr<Impl> sessionSnapshot() const;
    void publishSession(std::shared_ptr<Impl> session);
    mutable std::mutex m_sessionMutex;
    std::shared_ptr<Impl> m_impl;
};

void logEvent(const QString& category, const QString& event, const QJsonObject& fields = {},
              QtMsgType level = QtInfoMsg) noexcept;

} // namespace snow_shot::diagnostics

Q_DECLARE_METATYPE(snow_shot::diagnostics::DiagnosticsStatus)
#endif

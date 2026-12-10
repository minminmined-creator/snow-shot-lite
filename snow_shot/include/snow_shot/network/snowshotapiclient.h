#ifndef SNOW_SHOT_NETWORK_SNOWSHOTAPICLIENT_H
#define SNOW_SHOT_NETWORK_SNOWSHOTAPICLIENT_H

#include "snow_shot/app/edition.h"
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION || SNOW_SHOT_ENABLE_TABLE_RECOGNITION ||                     \
    SNOW_SHOT_ENABLE_LATEX_RECOGNITION || SNOW_SHOT_ENABLE_IMAGE_CONVERSION ||                     \
    SNOW_SHOT_ENABLE_API_CONFIGURATION
#include "snow_shot/customaimodelconfiguration.h"
#include "snow_shot/texttranslationconfiguration.h"
#endif

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <memory>
#include <optional>

class QJsonObject;
class QJsonValue;
class QNetworkAccessManager;
class QTimer;
class SnowShotApiClient;

struct SnowShotTableResult {
    QString html;
    QString error;
    QString code;
    int httpStatus = 0;

    [[nodiscard]] bool succeeded() const {
        return !html.trimmed().isEmpty() && error.isEmpty();
    }
};

struct SnowShotLatexResult {
    QString latex;
    QString error;
    QString code;
    int httpStatus = 0;

    [[nodiscard]] bool succeeded() const {
        return !latex.trimmed().isEmpty() && error.isEmpty();
    }
};

struct SnowShotChatModel {
    QString id;
    QString name;
    bool supportsReasoning = false;
    QString translationMode = QStringLiteral("default");
    bool supportsVision = false;

    [[nodiscard]] bool operator==(const SnowShotChatModel&) const = default;
};

struct SnowShotChatModelsResult {
    QVector<SnowShotChatModel> models;
    QString error;
    QString code;
    int httpStatus = 0;

    [[nodiscard]] bool succeeded() const {
        return !models.isEmpty() && error.isEmpty();
    }
};

struct SnowShotTranslationRequest {
    QString model;
    QString sourceLanguage;
    QString targetLanguage;
    QString text;
    QString translationMode = QStringLiteral("default");
};

struct SnowShotTranslationResult {
    QString error;
    QString code;
    int httpStatus = 0;
    bool cancelled = false;

    [[nodiscard]] bool succeeded() const {
        return error.isEmpty() && !cancelled;
    }
};

enum class SnowShotImageConversionFormat { Markdown, Html };

struct SnowShotImageConversionRequest {
    QString model;
    QImage image;
    SnowShotImageConversionFormat format = SnowShotImageConversionFormat::Markdown;
};

using SnowShotImageConversionResult = SnowShotTranslationResult;

// Immutable after preparation. Corrections append turns without re-encoding the image or
// changing the model's cached conversation prefix. Never persist this image-bearing context.
class SnowShotTableVisionConversation final {
    friend class SnowShotApiClient;
    QByteArray m_body;
    QString m_reasoningContent;
    QString m_model;
    QString m_fingerprint;
};

#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION || SNOW_SHOT_ENABLE_TABLE_RECOGNITION ||                     \
    SNOW_SHOT_ENABLE_LATEX_RECOGNITION || SNOW_SHOT_ENABLE_IMAGE_CONVERSION ||                     \
    SNOW_SHOT_ENABLE_API_CONFIGURATION
class SnowShotApiClient final : public QObject {
    Q_OBJECT

  public:
    using RequestToken = quint64;
    using Completion = std::function<void(SnowShotTableResult)>;
    using LatexCompletion = std::function<void(SnowShotLatexResult)>;
    using ChatModelsCompletion = std::function<void(SnowShotChatModelsResult)>;
    using TranslationDelta = std::function<void(const QString&)>;
    using TranslationCompletion = std::function<void(SnowShotTranslationResult)>;
    // Reports when a streamed reasoning phase starts or ends.
    using ReasoningProgress = std::function<void(bool)>;

    explicit SnowShotApiClient(QObject* parent = nullptr);
    ~SnowShotApiClient() override;

    [[nodiscard]] bool usesSystemProxy() const;
    void setUseSystemProxy(bool enabled);
    void setProxyConfiguration(const QString& mode, const QString& address);
    void configureNetworkProxy(QNetworkAccessManager& manager) const;
    // The catalog only contains locally configured models; delivery stays asynchronous.
    [[nodiscard]] const QVector<SnowShotChatModel>& cachedChatModels() const;
    [[nodiscard]] RequestToken ensureChatModels(QObject* receiver, ChatModelsCompletion completion);
    [[nodiscard]] RequestToken extractTableVision(const QImage& image, const QString& model,
                                                  QObject* receiver, Completion completion);
    [[nodiscard]] RequestToken
    streamTableVision(const QImage& image, const QString& model,
                      std::shared_ptr<SnowShotTableVisionConversation> conversation,
                      QObject* receiver, TranslationDelta delta, TranslationCompletion completion,
                      ReasoningProgress reasoningProgress = {});
    [[nodiscard]] RequestToken
    correctTableVision(std::shared_ptr<SnowShotTableVisionConversation> conversation,
                       const QString& source, QObject* receiver, TranslationDelta delta,
                       TranslationCompletion completion, ReasoningProgress reasoningProgress = {});
    // Optional progress receives raw content chunks; only completion publishes validated LaTeX.
    [[nodiscard]] RequestToken extractLatexVision(const QImage& image, const QString& model,
                                                  QObject* receiver, LatexCompletion completion,
                                                  TranslationDelta delta = {},
                                                  ReasoningProgress reasoningProgress = {});
    struct FreeTranslationJob;
    // A job groups related Free Translation streams for model health tracking.
    [[nodiscard]] static std::shared_ptr<FreeTranslationJob> createFreeTranslationJob();
    void finishFreeTranslationJob(const FreeTranslationJob& job);
    [[nodiscard]] RequestToken streamTranslation(const SnowShotTranslationRequest& request,
                                                 QObject* receiver, TranslationDelta delta,
                                                 TranslationCompletion completion,
                                                 std::shared_ptr<FreeTranslationJob> job = {});
    [[nodiscard]] RequestToken
    streamImageConversion(const SnowShotImageConversionRequest& request, QObject* receiver,
                          TranslationDelta delta,
                          std::function<void(SnowShotImageConversionResult)> completion,
                          ReasoningProgress reasoningProgress = {});
    void cancel(RequestToken token);
    [[nodiscard]] bool isQueued(RequestToken token) const;
    void setTextTranslationConfigurations(const snow_shot::TextTranslationConfigurations& values);
    [[nodiscard]] bool isTextTranslation(const QString& id) const;
    [[nodiscard]] int translationConcurrency(const QString& id) const;
    void setCustomModels(const snow_shot::CustomAiModels& models);
    [[nodiscard]] bool isCustomModel(const QString& id) const;
    [[nodiscard]] QString fallbackModel(bool vision) const;
    [[nodiscard]] QString builtInVisionModel() const;
    [[nodiscard]] QString modelFingerprint(const QString& id) const;

  signals:
    void proxyConfigurationChanged();
    void chatModelsChanged();
    void customModelInvalidated(const QString& id, bool translation, bool vision);

  public:
    [[nodiscard]] static QString formatFailure(int httpStatus, const QString& failureCode,
                                               const QString& description);

  private:
    friend class SnowShotApiClientTestAccess;
    std::function<QByteArray(const QImage&)> m_tableImagePreparation;
    int m_visionTimeoutMs = 120000;
    struct Request;
    enum class RequestKind {
        ChatModels,
        Translation,
        TableVisionExtract,
        LatexVisionExtract,
        ImageConversion
    };
    void cleanupRequest(Request* request);
    [[nodiscard]] QNetworkAccessManager* networkAccessManager();
    void finishChatModels(RequestToken token, SnowShotChatModelsResult result);
    void finishTranslation(RequestToken token, SnowShotTranslationResult result);
    bool finishExpiredImageRequest(RequestToken token);
    void submitChatStream(RequestToken token, QByteArray body);
    void pumpCustomChatStreams();
    void pumpBuiltInChatStreams();
    void requeueChatStream(RequestToken token, Request& request);
    enum class FreeTranslationOutcome {
        Complete,
        NoContent,
        FirstTextTimeout,
        Unavailable,
        Deadline,
        Failed
    };
    void recordFreeTranslationOutcome(RequestToken token, Request& request,
                                      FreeTranslationOutcome outcome);
    bool tryFreeTranslationFallback(RequestToken token, Request& request,
                                    FreeTranslationOutcome outcome);
    void noteFreeTranslationRateLimit(Request& request);
    bool retryFreeTranslationFailure(RequestToken token, Request& request,
                                     SnowShotTranslationResult& result, const QJsonObject& problem);
    bool checkFreeTranslationDeadlines(RequestToken token);
    void startChatStream(RequestToken token, const QByteArray& body);
    void drainChatStream(RequestToken token);
    void completeChatStream(RequestToken token);
    RequestToken
    streamImageRequest(const QString& model, const QImage& image, const QString& format,
                       const QString& prompt, QObject* receiver, TranslationDelta delta,
                       TranslationCompletion completion, bool absoluteDeadline,
                       ReasoningProgress reasoningProgress = {},
                       std::shared_ptr<SnowShotTableVisionConversation> conversation = {},
                       std::optional<QString> correction = std::nullopt);
    RequestToken rejectRequest(RequestKind kind, QObject* receiver, TranslationDelta delta,
                               TranslationCompletion completion, QString error, QString code);

    const snow_shot::TextTranslationConfiguration* textTranslation(const QString& id) const;
    RequestToken enqueueTextTranslation(const SnowShotTranslationRequest& input, QObject* receiver,
                                        TranslationDelta delta, TranslationCompletion completion);
    void pumpTextTranslations();
    void startTextTranslation(RequestToken token);
    snow_shot::TextTranslationConfigurations m_textTranslations;
    QList<RequestToken> m_translationQueue;
    QList<RequestToken> m_customChatQueue;
    QList<RequestToken> m_builtinChatQueue;
    QElapsedTimer m_builtinChatClock;
    QTimer* m_builtinChatTimer = nullptr;
    qint64 m_builtinChatNextStartMs = 0;
    QHash<QString, qint64> m_builtinChatResumeTimes;
    void rebuildAvailableModels();
    void appendLocalModels(QVector<SnowShotChatModel>& models) const;
    const snow_shot::CustomAiModelConfiguration* customModel(const QString& id) const;
    QString m_freeTranslationBaseUrl;
    int m_freeTranslationFirstTextMs = 3'000;
    int m_freeTranslationDeadlineMs;
    qint64 m_freeTranslationCooldownUntilMs = -1;
    quint64 m_freeTranslationHealthGeneration = 0;
    RequestToken m_freeTranslationProbe = 0;
    int m_freeTranslationTimeoutStreak = 0;
    snow_shot::CustomAiModels m_customModels;
    QVector<SnowShotChatModel> m_availableModels;

    QString m_proxyMode = QStringLiteral("none");
    QString m_proxyAddress;
    RequestToken m_nextToken = 0;
    QHash<RequestToken, Request*> m_requests;
};
#endif

#endif // SNOW_SHOT_NETWORK_SNOWSHOTAPICLIENT_H

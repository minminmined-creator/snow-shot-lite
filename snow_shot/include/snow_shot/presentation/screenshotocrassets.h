#ifndef SNOW_SHOT_PRESENTATION_SCREENSHOTOCRASSETS_H
#define SNOW_SHOT_PRESENTATION_SCREENSHOTOCRASSETS_H

#include <QObject>
#include <QString>

#include <memory>

enum class ScreenshotOcrModelType {
    ExtraSmall,
    Small,
    Medium,
    RussianV5,
    KoreanV5,
};

[[nodiscard]] QString screenshotOcrModelTypeValue(ScreenshotOcrModelType type);
[[nodiscard]] ScreenshotOcrModelType screenshotOcrModelTypeFromValue(const QString& value);
[[nodiscard]] constexpr bool screenshotOcrModelIsLanguageSpecific(ScreenshotOcrModelType type) {
    return type == ScreenshotOcrModelType::RussianV5 || type == ScreenshotOcrModelType::KoreanV5;
}

enum class ScreenshotOcrAssetPhase {
    Unchecked,
    Verifying,
    ReadyOffline,
    ReadyCached,
    Failed,
};

struct ScreenshotOcrAssetStatus {
    ScreenshotOcrAssetPhase phase = ScreenshotOcrAssetPhase::Unchecked;
    QString component = {};
    QString error = {};
};

struct ScreenshotOcrResolvedAssets {
    ScreenshotOcrModelType modelType = ScreenshotOcrModelType::Small;
    QString modelId;
    QString runtimeVersion;
    QString runtimeDirectory;
    QString processPath;
    QString detectorModelPath;
    QString recognizerModelPath;
    QString dictionaryPath;
    bool offline = false;
    QString paragraphModelPath;

    [[nodiscard]] bool valid() const;
};

class ScreenshotOcrAssets final : public QObject {
    Q_OBJECT

  public:
    struct Options {
        // The trusted descriptor and the offline payload live here.
        QString offlineRoot;
        // Optional second local lookup root for assets installed by earlier versions.
        QString cacheRoot;
        ScreenshotOcrModelType modelType = ScreenshotOcrModelType::Small;
        // macOS ships executable code with the app. Empty selects offlineRoot/../..
        // (the executable directory containing assets/ocr).
        QString bundledRuntimeRoot = {};
        // Executable code must come from the immutable application payload.
        bool requireBundledRuntime = false;
        // Acquire only the runtime and the independent paragraph model.
        bool paragraphGrouping = false;
    };

    explicit ScreenshotOcrAssets(Options options, QObject* parent = nullptr);
    ~ScreenshotOcrAssets() override;

    // Purely local discovery and integrity validation; never performs I/O outside the machine.
    void prepare();
    void setModelType(ScreenshotOcrModelType modelType);

  signals:
    void statusChanged(const ScreenshotOcrAssetStatus& status);
    void ready(const ScreenshotOcrResolvedAssets& assets);
    void failed(const QString& error);

  private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

Q_DECLARE_METATYPE(ScreenshotOcrAssetStatus)
Q_DECLARE_METATYPE(ScreenshotOcrResolvedAssets)

#endif // SNOW_SHOT_PRESENTATION_SCREENSHOTOCRASSETS_H

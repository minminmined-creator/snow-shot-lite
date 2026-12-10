#include "snow_shot/app/distribution.h"
#include "snow_shot/platform/applicationqos.h"
#include "snow_shot/runtime/runtimeactivitytracker.h"
#include "snow_shot/presentation/screenshotocrassets.h"
#include "screenshotocrprotocol.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QThread>

#include <algorithm>
#include <iterator>
#include <optional>
#include <mutex>
#include <utility>

namespace {
namespace protocol = snow_shot::ocr::protocol;
constexpr auto kManifestName = "asset-manifest.json";
#if defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
constexpr auto kPlatform = "macos-arm64";
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_X86_64)
constexpr auto kPlatform = "macos-x64";
#elif defined(Q_OS_WIN) && defined(Q_PROCESSOR_ARM_64)
constexpr auto kPlatform = "windows-arm64";
#else
constexpr auto kPlatform = "windows-x64";
#endif
constexpr auto kInterruptedError = "OCR asset preparation was interrupted";
constexpr int kShutdownJoinTimeoutMs = 10'000;

// The asset worker polls this between phases; ~Impl() stops it with
// requestInterruption() plus quit(), so hashing and validation check the flag.
bool interruptionRequested() {
    const QThread* thread = QThread::currentThread();
    return thread != nullptr && thread->isInterruptionRequested();
}

struct FileDescriptor {
    QString name;
    qint64 size = -1;
    QByteArray sha256;
};

struct ModelDescriptor {
    bool paragraph = false;
    ScreenshotOcrModelType type = ScreenshotOcrModelType::Small;
    QString id;
    QString detector;
    QString recognizer;
    QString dictionary;
    QList<FileDescriptor> files;
};

struct Descriptor {
    QJsonObject paragraphModel;
    bool bundled = false;
    QString executable;
    QString runtimeVersion;
    QString platform;
    QList<FileDescriptor> runtimeFiles;
    QList<ModelDescriptor> models;
};

struct ModelContract {
    ScreenshotOcrModelType type;
    const char* value;
    const char* id;
    const char* detector;
    const char* recognizer;
    const char* dictionary;
};

constexpr ModelContract kModelContracts[] = {
    {ScreenshotOcrModelType::ExtraSmall, "extra_small", "ppocrv6-tiny-cd609a1",
     "PP-OCRv6_det_tiny.onnx", "PP-OCRv6_rec_tiny.onnx", "ppocrv6_tiny_dict.txt"},
    {ScreenshotOcrModelType::Small, "small", "ppocrv6-small-463ea9f", "PP-OCRv6_det_small.onnx",
     "PP-OCRv6_rec_small.onnx", "ppocrv6_dict.txt"},
    {ScreenshotOcrModelType::Medium, "medium", "ppocrv6-medium-f5063c6", "PP-OCRv6_det_medium.onnx",
     "PP-OCRv6_rec_medium.onnx", "ppocrv6_dict.txt"},
    {ScreenshotOcrModelType::RussianV5, "russian_v5", "ppocrv5-eslav-bdfaaff",
     "PP-OCRv6_det_small.onnx", "eslav_PP-OCRv5_mobile_rec.onnx", "ppocrv5_eslav_dict.txt"},
    {ScreenshotOcrModelType::KoreanV5, "korean_v5", "ppocrv5-korean-6ec2f5c",
     "PP-OCRv6_det_small.onnx", "korean_PP-OCRv5_mobile_rec.onnx", "ppocrv5_korean_dict.txt"},
};

const ModelContract* modelContract(const QString& value) {
    for (const auto& model : kModelContracts) {
        if (value == QLatin1StringView(model.value))
            return &model;
    }
    return nullptr;
}

QString formatError(const QString& context, const QString& detail = {}) {
    return detail.isEmpty() ? context : QStringLiteral("%1: %2").arg(context, detail);
}

bool safeRelativePath(const QString& path) {
    const QString normalized = QDir::fromNativeSeparators(path);
    if (normalized.isEmpty() || normalized.startsWith(u'/') ||
        normalized.contains(QStringLiteral("//")) || normalized.contains(QChar(u'\0')) ||
        QDir::isAbsolutePath(normalized)) {
        return false;
    }
    const QStringList parts = normalized.split(u'/');
    return std::all_of(parts.cbegin(), parts.cend(), [](const QString& part) {
        return !part.isEmpty() && part != QStringLiteral(".") && part != QStringLiteral("..") &&
               !part.contains(QChar(u':'));
    });
}

QByteArray sha256File(const QString& path, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr)
            *error = file.errorString();
        return {};
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    // Hash in bounded chunks so model-sized files stay interruptible.
    char buffer[256 * 1024];
    while (true) {
        if (interruptionRequested()) {
            if (error != nullptr)
                *error = QString::fromLatin1(kInterruptedError);
            return {};
        }
        const qint64 count = file.read(buffer, sizeof(buffer));
        if (count < 0) {
            if (error != nullptr)
                *error = file.errorString();
            return {};
        }
        if (count == 0)
            break;
        hash.addData(QByteArrayView(buffer, count));
    }
    return hash.result();
}

bool validateFileMetadata(const QString& path, const FileDescriptor& descriptor, QString* error) {
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink()) {
        if (error != nullptr)
            *error = QStringLiteral("missing file %1").arg(descriptor.name);
        return false;
    }
    if (descriptor.size < 0 || info.size() != descriptor.size) {
        if (error != nullptr) {
            *error = QStringLiteral("invalid size for %1 (expected %2, got %3)")
                         .arg(descriptor.name)
                         .arg(descriptor.size)
                         .arg(info.size());
        }
        return false;
    }
    return true;
}

bool verifyFile(const QString& path, const FileDescriptor& descriptor, QString* error) {
    if (!validateFileMetadata(path, descriptor, error))
        return false;
    QString hashError;
    const QByteArray actual = sha256File(path, &hashError);
    if (actual.isEmpty() || actual != descriptor.sha256) {
        if (error != nullptr) {
            *error = hashError.isEmpty()
                         ? QStringLiteral("invalid SHA-256 for %1").arg(descriptor.name)
                         : formatError(QStringLiteral("could not hash %1").arg(descriptor.name),
                                       hashError);
        }
        return false;
    }
    return true;
}

std::optional<FileDescriptor> parseFile(const QJsonObject& object, QString* error) {
    FileDescriptor result;
    result.name = object.value(QStringLiteral("name")).toString();
    result.size = object.value(QStringLiteral("size")).toInteger(-1);
    const QByteArray encodedSha256 =
        object.value(QStringLiteral("sha256")).toString().toLatin1().toLower();
    result.sha256 = QByteArray::fromHex(encodedSha256);
    if (!safeRelativePath(result.name) || result.size <= 0 || encodedSha256.size() != 64 ||
        result.sha256.size() != 32 || result.sha256.toHex() != encodedSha256) {
        if (error != nullptr)
            *error = QStringLiteral("invalid OCR asset file descriptor");
        return std::nullopt;
    }
    return result;
}

std::optional<Descriptor> loadDescriptor(const QString& root, QString* error) {
    QFile file(QDir(root).filePath(QString::fromLatin1(kManifestName)));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr)
            *error =
                formatError(QStringLiteral("OCR asset manifest is missing"), file.errorString());
        return std::nullopt;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error != nullptr)
            *error = formatError(QStringLiteral("OCR asset manifest is invalid"),
                                 parseError.errorString());
        return std::nullopt;
    }
    const QJsonObject rootObject = document.object();
    const QJsonObject runtime = rootObject.value(QStringLiteral("runtime")).toObject();
    Descriptor result;
    result.paragraphModel = rootObject.value(QStringLiteral("paragraph_model")).toObject();
    result.runtimeVersion = runtime.value(QStringLiteral("version")).toString();
    result.platform = runtime.value(QStringLiteral("platform")).toString();
#ifdef Q_OS_MACOS
    result.bundled = true;
#endif
    result.executable = result.bundled
                            ? QStringLiteral("snow-ocr-process")
                            : QStringLiteral("snow-ocr-process-%1-%2.exe")
                                  .arg(result.runtimeVersion, QString::fromLatin1(kPlatform));
    const bool currentRuntime =
        result.runtimeVersion == QLatin1StringView(protocol::kRuntimeVersion);
    // The previous Windows workers speak protocol 8. Only 1.5.4 lacks language-specific models.
    const bool legacyRuntime =
        !result.bundled &&
        (result.runtimeVersion == QLatin1StringView(protocol::kWindowsV6OnlyRuntimeVersion) ||
         std::ranges::any_of(protocol::kWindowsLegacyFullModelRuntimeVersions,
                             [&result](const char* version) {
                                 return result.runtimeVersion == QLatin1StringView(version);
                             }));
    if (rootObject.value(QStringLiteral("schema")).toInt() != (result.bundled ? 3 : 2) ||
        (!currentRuntime && !legacyRuntime) || result.platform != QString::fromLatin1(kPlatform) ||
        rootObject.value(QStringLiteral("default_model")).toString() != QStringLiteral("small")) {
        if (error != nullptr)
            *error = QStringLiteral("unsupported OCR asset manifest version");
        return std::nullopt;
    }
    if (result.bundled) {
        if (runtime.value(QStringLiteral("delivery")).toString() != QStringLiteral("bundled") ||
            runtime.value(QStringLiteral("protocol")).toInt() !=
                snow_shot::ocr::protocol::kProtocolVersion ||
            runtime.value(QStringLiteral("executable")).toString() != result.executable ||
            runtime.contains(QStringLiteral("archive"))) {
            if (error != nullptr)
                *error = QStringLiteral("incompatible bundled OCR runtime");
            return std::nullopt;
        }
    }
    const auto parseFiles = [&](const QJsonArray& values,
                                 QList<FileDescriptor>* destination) {
        for (const QJsonValue& value : values) {
            auto parsed = parseFile(value.toObject(), error);
            if (!parsed.has_value())
                return false;
            if (std::any_of(destination->cbegin(), destination->cend(), [&](const auto& existing) {
                    return existing.name.compare(parsed->name, Qt::CaseInsensitive) == 0;
                })) {
                if (error != nullptr)
                    *error = QStringLiteral("duplicate OCR asset descriptor");
                return false;
            }
            destination->push_back(std::move(*parsed));
        }
        return true;
    };
    if (!parseFiles(runtime.value(QStringLiteral("files")).toArray(), &result.runtimeFiles) ||
        result.runtimeFiles.size() != (result.bundled ? 1 : 2)) {
        if (error != nullptr && error->isEmpty())
            *error = QStringLiteral("incomplete OCR asset manifest");
        return std::nullopt;
    }
    const auto contains = [](const QList<FileDescriptor>& files, const QString& name) {
        return std::any_of(files.cbegin(), files.cend(),
                           [&](const auto& item) { return item.name == name; });
    };
    if (!contains(result.runtimeFiles, result.executable) ||
        (!result.bundled &&
         !contains(result.runtimeFiles, QStringLiteral("runtime-manifest.json")))) {
        if (error != nullptr)
            *error = QStringLiteral("OCR asset manifest has unexpected contents");
        return std::nullopt;
    }
    const QJsonArray models = rootObject.value(QStringLiteral("models")).toArray();
    if (models.size() != static_cast<qsizetype>(std::size(kModelContracts))) {
        if (error != nullptr)
            *error = QStringLiteral("incomplete OCR asset manifest");
        return std::nullopt;
    }
    QSet<int> modelTypes;
    QSet<QString> modelIds;
    for (const QJsonValue& value : models) {
        if (!value.isObject()) {
            if (error != nullptr)
                *error = QStringLiteral("invalid OCR model descriptor");
            return std::nullopt;
        }
        const QJsonObject object = value.toObject();
        const auto* contract = modelContract(object.value(QStringLiteral("type")).toString());
        if (!contract) {
            if (error != nullptr)
                *error = QStringLiteral("unsupported OCR model type");
            return std::nullopt;
        }
        ModelDescriptor model;
        model.type = contract->type;
        model.id = object.value(QStringLiteral("id")).toString();
        model.detector = object.value(QStringLiteral("detector")).toString();
        model.recognizer = object.value(QStringLiteral("recognizer")).toString();
        model.dictionary = object.value(QStringLiteral("dictionary")).toString();
        if (modelTypes.contains(static_cast<int>(model.type)) || modelIds.contains(model.id) ||
            model.id != QLatin1StringView(contract->id) ||
            model.detector != QLatin1StringView(contract->detector) ||
            model.recognizer != QLatin1StringView(contract->recognizer) ||
            model.dictionary != QLatin1StringView(contract->dictionary) ||
            !parseFiles(object.value(QStringLiteral("files")).toArray(), &model.files) ||
            model.files.size() != 3 || !contains(model.files, model.detector) ||
            !contains(model.files, model.recognizer) || !contains(model.files, model.dictionary)) {
            if (error != nullptr && error->isEmpty())
                *error = QStringLiteral("invalid OCR model descriptor");
            return std::nullopt;
        }
        modelTypes.insert(static_cast<int>(model.type));
        modelIds.insert(model.id);
        result.models.push_back(std::move(model));
    }
    return result;
}

const ModelDescriptor* modelDescriptor(const Descriptor& descriptor, ScreenshotOcrModelType type) {
    const auto found =
        std::find_if(descriptor.models.cbegin(), descriptor.models.cend(),
                     [type](const ModelDescriptor& model) { return model.type == type; });
    return found == descriptor.models.cend() ? nullptr : &*found;
}

QString runtimeDirectory(const QString& root, const Descriptor& descriptor) {
    if (descriptor.bundled)
        return root;
    return QDir(root).filePath(
        QStringLiteral("runtimes/%1/%2").arg(descriptor.runtimeVersion, descriptor.platform));
}

QString modelDirectory(const QString& root, const ModelDescriptor& model) {
    return QDir(root).filePath(QStringLiteral("models/%1").arg(model.id));
}

bool validateCompletionMarker(const QString& directory, const QString& component, QString* error) {
    QFile marker(QDir(directory).filePath(QStringLiteral(".complete.json")));
    if (!marker.open(QIODevice::ReadOnly)) {
        if (error != nullptr)
            *error = QStringLiteral("missing completion marker for %1").arg(component);
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(marker.readAll());
    const QJsonObject object = document.object();
    if (!document.isObject() || object.value(QStringLiteral("schema")).toInt() != 1 ||
        object.value(QStringLiteral("component")).toString() != component) {
        if (error != nullptr)
            *error = QStringLiteral("invalid completion marker for %1").arg(component);
        return false;
    }
    return true;
}

bool validateComponent(const QString& directory, const QList<FileDescriptor>& files,
                       const QString& component, bool requireMarker, QString* error) {
    // Installed assets were hashed before publication. Startup checks their metadata
    // and completion marker without rereading the full runtime and model payloads.
    const bool filesValid =
        std::all_of(files.cbegin(), files.cend(), [&](const FileDescriptor& file) {
            return validateFileMetadata(QDir(directory).filePath(file.name), file, error);
        });
    return filesValid && (!requireMarker || validateCompletionMarker(directory, component, error));
}

bool verifyComponentIntegrity(const QString& directory, const QList<FileDescriptor>& files,
                              QString* error) {
    return std::all_of(files.cbegin(), files.cend(), [&](const FileDescriptor& file) {
        return verifyFile(QDir(directory).filePath(file.name), file, error);
    });
}

bool validateBundledRuntime(const QString& directory, const Descriptor& descriptor,
                            QString* error) {
    if (!validateComponent(directory, descriptor.runtimeFiles, descriptor.runtimeVersion, false,
                           error) ||
        !QFileInfo(QDir(directory).filePath(descriptor.executable)).isExecutable()) {
        return false;
    }
#ifdef Q_OS_MACOS
    // Bundled runtimes use thin, little-endian Mach-O files matching the app.
    // Check both binaries before launching, rather than relying on Rosetta or dyld.
#if defined(Q_PROCESSOR_ARM_64)
    const QByteArray expectedHeader = QByteArray::fromHex("cffaedfe0c000001");
#else
    const QByteArray expectedHeader = QByteArray::fromHex("cffaedfe07000001");
#endif
    for (const auto& item : descriptor.runtimeFiles) {
        QFile file(QDir(directory).filePath(item.name));
        if (!file.open(QIODevice::ReadOnly))
            return false;
        const QByteArray header = file.read(32);
        if (header.size() != 32 || header.first(8) != expectedHeader) {
            return false;
        }
    }
#endif
    return true;
}

ScreenshotOcrResolvedAssets resolved(const QString& runtimeRoot, const QString& modelRoot,
                                     const Descriptor& descriptor, const ModelDescriptor& model,
                                     bool offline) {
    ScreenshotOcrResolvedAssets result;
    result.modelType = model.type;
    result.modelId = model.id;
    result.runtimeVersion = descriptor.runtimeVersion;
    result.runtimeDirectory = runtimeDirectory(runtimeRoot, descriptor);
    result.processPath = QDir(result.runtimeDirectory).filePath(descriptor.executable);
    const QString models = modelDirectory(modelRoot, model);
    if (model.paragraph) {
        result.paragraphModelPath = QDir(models).filePath(model.files.front().name);
    } else {
        result.detectorModelPath = QDir(models).filePath(model.detector);
        result.recognizerModelPath = QDir(models).filePath(model.recognizer);
        result.dictionaryPath = QDir(models).filePath(model.dictionary);
    }
    result.offline = offline;
    return result;
}

} // namespace

QString screenshotOcrModelTypeValue(ScreenshotOcrModelType type) {
    for (const auto& model : kModelContracts) {
        if (type == model.type)
            return QString::fromLatin1(model.value);
    }
    return QStringLiteral("small");
}

ScreenshotOcrModelType screenshotOcrModelTypeFromValue(const QString& value) {
    const auto* model = modelContract(value.trimmed().toLower());
    return model ? model->type : ScreenshotOcrModelType::Small;
}

bool ScreenshotOcrResolvedAssets::valid() const {
    return !modelId.isEmpty() && !runtimeVersion.isEmpty() && QFileInfo(processPath).isFile() &&
           (!paragraphModelPath.isEmpty() ? QFileInfo(paragraphModelPath).isFile()
                                          : QFileInfo(detectorModelPath).isFile() &&
                                                QFileInfo(recognizerModelPath).isFile() &&
                                                QFileInfo(dictionaryPath).isFile());
}

class ScreenshotOcrAssets::Impl final {
  public:
    Impl(ScreenshotOcrAssets* owner, Options options)
        : m_owner(owner), m_options(std::move(options)) {}
    ~Impl() {
        if (m_thread == nullptr)
            return;
        m_thread->requestInterruption();
        m_thread->quit();
        // Every worker phase polls the interruption flag, so this normally
        // returns within milliseconds. The deadline only makes a wedged
        // worker observable; blocking remains the safe fallback because the
        // worker captures this object and must not be terminated or abandoned.
        if (!m_thread->wait(kShutdownJoinTimeoutMs)) {
            qWarning() << "the OCR asset worker is still running after" << kShutdownJoinTimeoutMs
                       << "ms; waiting for it to finish";
            m_thread->wait();
        }
        delete m_thread;
    }

    void prepare() {
        // The worker's queued finished handler exclusively owns thread cleanup.
        if (m_thread != nullptr) {
            m_prepareRequested = true;
            return;
        }
        m_prepareRequested = false;
        setStatus({ScreenshotOcrAssetPhase::Verifying, QStringLiteral("assets")});
        const Options options = m_options;
        const quint64 generation = m_generation;
        QPointer<ScreenshotOcrAssets> owner(m_owner);
        m_thread = QThread::create(snow_shot::runtime::trackRuntimeWork(
            [this, owner, options, generation]() {
                QString error;
                ScreenshotOcrResolvedAssets assets;
                const bool success = acquire(options, &assets, &error);
                if (owner == nullptr)
                    return;
                QMetaObject::invokeMethod(
                    owner,
                    snow_shot::runtime::trackRuntimeWork(
                        [this, owner, generation, success, assets, error]() {
                            if (owner == nullptr || generation != m_generation)
                                return;
                            if (success) {
                                setStatus({assets.offline ? ScreenshotOcrAssetPhase::ReadyOffline
                                                          : ScreenshotOcrAssetPhase::ReadyCached,
                                           QStringLiteral("assets")});
                                emit owner->ready(assets);
                            } else {
                                setStatus({ScreenshotOcrAssetPhase::Failed,
                                           QStringLiteral("assets"), error});
                                emit owner->failed(error);
                            }
                        }),
                    Qt::QueuedConnection);
            }));
        QObject::connect(m_thread, &QThread::finished, m_owner, [this]() {
            if (m_thread == nullptr)
                return;
            m_thread->wait();
            delete m_thread;
            m_thread = nullptr;
            if (m_prepareRequested)
                prepare();
        });
        snow_shot::platform::configureApplicationQoSThread(m_thread);
        m_thread->start();
    }

    void setModelType(ScreenshotOcrModelType value) {
        if (m_options.modelType == value)
            return;
        m_options.modelType = value;
        ++m_generation;
        m_prepareRequested = false;
        setStatus({ScreenshotOcrAssetPhase::Unchecked, QStringLiteral("assets")});
    }

  private:
    void setStatus(ScreenshotOcrAssetStatus status) {
        ScreenshotOcrAssetStatus current;
        {
            std::lock_guard lock(m_statusMutex);
            m_status = std::move(status);
            current = m_status;
        }
        emit m_owner->statusChanged(current);
    }

    bool acquire(const Options& options, ScreenshotOcrResolvedAssets* assets, QString* error) {
        if (interruptionRequested()) {
            if (error != nullptr)
                *error = QString::fromLatin1(kInterruptedError);
            return false;
        }
        auto descriptor = loadDescriptor(options.offlineRoot, error);
        const bool requireBundledRuntime =
            options.requireBundledRuntime || snow_shot::app::distribution::isStoreManaged();
        if (!descriptor.has_value()) {
            if (requireBundledRuntime)
                *error = QStringLiteral("store_runtime_invalid");
#ifdef Q_OS_MACOS
            *error = QStringLiteral("bundled_runtime_invalid");
#endif
            return false;
        }
        const ModelDescriptor* model = modelDescriptor(*descriptor, options.modelType);
        ModelDescriptor paragraph;
        if (options.paragraphGrouping) {
            const auto object = descriptor->paragraphModel;
            paragraph.id = object.value(QStringLiteral("id")).toString();
            const auto files = object.value(QStringLiteral("files")).toArray();
            if (paragraph.id != QStringLiteral("line2para-1-2-956253e") || files.size() != 1) {
                *error = QStringLiteral("invalid paragraph model descriptor");
                return false;
            }
            auto file = parseFile(files.first().toObject(), error);
            if (!file || file->name != QStringLiteral("line2para_1_2-epoch12-signed-1.625.onnx"))
                return false;
            paragraph.files.push_back(std::move(*file));
            paragraph.paragraph = true;
            model = &paragraph;
        }
        if (model == nullptr) {
            *error = QStringLiteral("selected OCR model is unavailable");
            return false;
        }
        if (!model->paragraph && screenshotOcrModelIsLanguageSpecific(model->type) &&
            descriptor->runtimeVersion ==
                QLatin1StringView(protocol::kWindowsV6OnlyRuntimeVersion)) {
            *error = QStringLiteral("ocr_model_requires_new_runtime");
            return false;
        }
        QString validationError;
        const QString offlineRuntimeRoot =
            descriptor->bundled
                ? (options.bundledRuntimeRoot.isEmpty()
                       ? QDir::cleanPath(
                             QDir(options.offlineRoot).absoluteFilePath(QStringLiteral("../..")))
                       : options.bundledRuntimeRoot)
                : options.offlineRoot;
        const bool offlineRuntime =
            descriptor->bundled
                ? validateBundledRuntime(offlineRuntimeRoot, *descriptor, &validationError)
                : validateComponent(runtimeDirectory(offlineRuntimeRoot, *descriptor),
                                    descriptor->runtimeFiles, descriptor->runtimeVersion, true,
                                    &validationError);
        if (requireBundledRuntime &&
            (!offlineRuntime ||
             !verifyComponentIntegrity(runtimeDirectory(offlineRuntimeRoot, *descriptor),
                                       descriptor->runtimeFiles, &validationError))) {
            *error = QStringLiteral("store_runtime_invalid");
            return false;
        }
        if (descriptor->bundled && !offlineRuntime) {
            *error = QStringLiteral("bundled_runtime_invalid");
            return false;
        }

        const auto modelAvailable = [&](const ModelDescriptor& candidate, QString* root) {
            if (validateComponent(modelDirectory(options.offlineRoot, candidate), candidate.files,
                                  candidate.id, true, &validationError)) {
                *root = options.offlineRoot;
                return true;
            }
            if (!options.cacheRoot.trimmed().isEmpty() &&
                validateComponent(modelDirectory(options.cacheRoot, candidate), candidate.files,
                                  candidate.id, true, &validationError)) {
                *root = options.cacheRoot;
                return true;
            }
            return false;
        };
        QString modelRoot;
        const ModelDescriptor* selected = model;
        bool modelFound = modelAvailable(*model, &modelRoot);
        if (!modelFound && !model->paragraph &&
            !screenshotOcrModelIsLanguageSpecific(model->type)) {
            for (const auto type :
                 {ScreenshotOcrModelType::Small, ScreenshotOcrModelType::ExtraSmall,
                  ScreenshotOcrModelType::Medium}) {
                const auto* candidate = modelDescriptor(*descriptor, type);
                if (candidate == nullptr || candidate == model || interruptionRequested())
                    continue;
                if (modelAvailable(*candidate, &modelRoot)) {
                    selected = candidate;
                    modelFound = true;
                    break;
                }
            }
        }
        if (!modelFound) {
            *error = validationError.isEmpty()
                         ? QStringLiteral("OCR components are unavailable locally")
                         : validationError;
            return false;
        }

        QString runtimeRoot = offlineRuntimeRoot;
        if (!offlineRuntime) {
            if (requireBundledRuntime || descriptor->bundled ||
                options.cacheRoot.trimmed().isEmpty() ||
                !validateComponent(runtimeDirectory(options.cacheRoot, *descriptor),
                                   descriptor->runtimeFiles, descriptor->runtimeVersion, true,
                                   &validationError)) {
                *error = validationError.isEmpty()
                             ? QStringLiteral("OCR components are unavailable locally")
                             : validationError;
                return false;
            }
            runtimeRoot = options.cacheRoot;
        }
        if (interruptionRequested()) {
            if (error != nullptr)
                *error = QString::fromLatin1(kInterruptedError);
            return false;
        }
        *assets = resolved(runtimeRoot, modelRoot, *descriptor, *selected,
                           offlineRuntime && modelRoot == options.offlineRoot);
        return true;
    }

    ScreenshotOcrAssets* m_owner = nullptr;
    Options m_options;
    mutable std::mutex m_statusMutex;
    ScreenshotOcrAssetStatus m_status;
    QThread* m_thread = nullptr;
    quint64 m_generation = 0;
    bool m_prepareRequested = false;
};

ScreenshotOcrAssets::ScreenshotOcrAssets(Options options, QObject* parent)
    : QObject(parent), m_impl(std::make_unique<Impl>(this, std::move(options))) {}

ScreenshotOcrAssets::~ScreenshotOcrAssets() = default;

void ScreenshotOcrAssets::prepare() {
    m_impl->prepare();
}

void ScreenshotOcrAssets::setModelType(ScreenshotOcrModelType modelType) {
    m_impl->setModelType(modelType);
}

#include "snow_shot/app/edition.h"
#include "snow_shot/app/applicationcontroller.h"
#ifdef Q_OS_WIN
#include "snow_shot/platform/windows/shellbatchfile.h"
#include "snow_shot/platform/windows/shellcontextmenuregistration.h"
#include "snow_shot/app/supportedpinfiles.h"
#include <QTextStream>
#endif
#include "snow_shot/app/distribution.h"
#include "snow_shot/app/shellimagelaunch.h"
#include "snow_shot/app/shelllaunchcoordinator.h"
#include "snow_shot/runtime/memoryoptimizationcontroller.h"
#include "snow_shot/runtime/memoryoptimizationuisafety.h"
#include "snow_shot/app/applicationrestart.h"
#include "snow_shot/app/applicationactiongate.h"
#include "snow_shot/app/applicationinputguard.h"
#include "snow_shot/presentation/apppermissionservice.h"
#ifdef Q_OS_MACOS
#include "snow_shot/platform/macos/applicationactivation.h"
#include "snow_shot/presentation/permissionguidecontroller.h"
#endif
#include "snow_shot/platform/windows/administratorlaunch.h"
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
#include "snow_shot/translation/translationservice.h"
#endif
#include "snow_shot/presentation/languagemanager.h"
#include "snow_shot/presentation/styles/thememanager.h"
#include "theme/theme_manager.h"
#include "snow_shot/presentation/screenshotexportcoordinator.h"
#include "snow_shot/presentation/collagewindowcoordinator.h"
#include "snow_shot/presentation/imagesplitwindow.h"
#include "snow_shot/presentation/imageeditingwindow.h"
#include "snow_shot/presentation/imagecompressionwindow.h"
#include "snow_shot/presentation/screenshotexportartifact.h"
#include "../presentation/services/historybatchexport_p.h"

#include "snow_shot/presentation/globalshortcutmanager.h"
#include "snow_shot/presentation/globalcanvascontroller.h"
#include "snow_shot/presentation/globalmousemanager.h"
#include "snow_shot/presentation/mainwindow.h"
#include "snow_shot/presentation/pinnedwindowgroupmanager.h"
#include "snow_shot/presentation/pinnedwindowstackingcoordinator.h"
#include "snow_shot/presentation/windowgroupswitchercontroller.h"
#include "../presentation/radialmenu/radialmenucontroller.h"
#include "snow_shot/presentation/screenshotcontroller.h"
#include "snow_shot/presentation/screenshotautofiltercontroller.h"
#include "snow_shot/presentation/directcapturecontroller.h"
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
#include "snow_shot/presentation/selectedtexttranslationcoordinator.h"
#endif
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
#include "snow_shot/presentation/selectedtexttranslationcontroller.h"
#endif
#include "snow_shot/presentation/screenshotocrrecognitionservice.h"
#include "snow_shot/presentation/screenshotpinnedwindow.h"
#include "snow_shot/presentation/screenrecordingfolder.h"
#include "snow_shot/presentation/systemtraycontroller.h"
#include "snow_shot/presentation/floatingtoolbarcontroller.h"
#include "snow_shot/presentation/globalactiontraits.h"
#include "snow_shot/app/mcp/mcpruntimelifecycle.h"
#include "snow_shot/app/mcp/mcpruntimegraph.h"
#include "snow_shot/app/operationadmission.h"
#include "snow_shot/app/quiescencesession.h"
#include "snow_shot/app/deferredstartup.h"
#include "snow_shot/presentation/screenshotqrrecognitionservice.h"
#include "snow_shot/presentation/screenshotclipboardcontent.h"
#include "snow_shot/presentation/screenshothistorytypes.h"
#include "snow_shot/storage/capturehistoryrepository.h"
#include "snow_shot/storage/pinnedwindowrepository.h"
#include "snow_shot/presentation/settings/settingsbackend.h"
#include "snow_shot/presentation/settings/settingsregistry.h"
#include "snow_shot/presentation/settings/settingsruntimesession.h"
#include "snow_shot/platform/selectedfiles.h"
#include "snow_shot/platform/screenshotnative.h"
#include "snow_shot/storage/applicationstorage.h"
#include "snow_shot/storage/settingsadapters.h"
#include "widgets/message.h"

#include <QApplication>
#include <QEvent>
#include <QDir>
#include <QJsonArray>
#include <QJsonValue>
#include <QPointer>
#include <QScopeGuard>
#include <QScreen>
#include <QTimer>
#include <QtMath>
#include <QUuid>

#include <memory>
#include <utility>
#include <future>
#include <thread>
#include <vector>
#ifdef Q_OS_WIN
#include "snow_shot/platform/windows/windowalwaysontop.h"
#include <qt_windows.h>
#endif

namespace snow_shot::app {
namespace {
const QString kPinBorderWidthKey = QStringLiteral("pin_to_screen/border_width");
const QString kPinBorderColorKey = QStringLiteral("pin_to_screen/border_color");
const QString kPinBorderActiveColorKey = QStringLiteral("pin_to_screen/border_active_color");
const QString kPinLockedBorderColorKey = QStringLiteral("pin_to_screen/locked_border_color");
const QString kPinShadowColorKey = QStringLiteral("pin_to_screen/shadow_color");
const QString kPinShadowActiveColorKey = QStringLiteral("pin_to_screen/shadow_active_color");
const QString kPinLockedShadowColorKey = QStringLiteral("pin_to_screen/locked_shadow_color");
const QString kTrayEnabledKey = QStringLiteral("tray/enabled");
const QString kTrayUseSystemIconColorKey = QStringLiteral("tray/use_system_icon_color");
const QString kTrayIconKey = QStringLiteral("tray/icon");
const QString kTrayCustomIconKey = QStringLiteral("tray/custom_icon");
const QString kTrayDarkIconKey = QStringLiteral("tray/dark_icon");
const QString kTrayDarkCustomIconKey = QStringLiteral("tray/dark_custom_icon");
#if SNOW_SHOT_ENABLE_EXTENDED_FEATURES
const QString kTranslationPageEnabledKey =
    QStringLiteral("extended_features/translation_page_enabled");
#endif
const QString kTrayLeftClickActionKey = QStringLiteral("tray/left_click_action");
const QString kTrayMiddleClickActionKey = QStringLiteral("tray/middle_click_action");
const QString kTrayMenuOptionsKey = QStringLiteral("tray/menu_options");
const QString kScreenshotDelaySecondsKey = QStringLiteral("screenshot/delay_seconds");
const QString kFullscreenSuppressionKey =
    QStringLiteral("global_shortcuts/disable_on_focused_fullscreen_window");
const QString kOcrModelTypeKey = QStringLiteral("text_recognition/model_type");
const QString kOcrTextDetectionProcessingKey =
    QStringLiteral("text_recognition/text_detection_processing");
const QString kMcpEnabledKey = QStringLiteral("mcp/enabled");

QStringList stringList(const QJsonValue& value) {
    QStringList result;
    for (const QJsonValue& item : value.toArray()) {
        result.push_back(item.toString());
    }
    return result;
}

storage::PinnedWindowRepository* initializedPinnedWindowRepository() {
    auto& applicationStorage = storage::ApplicationStorage::instance();
    if (!applicationStorage.isInitialized()) {
        static_cast<void>(applicationStorage.initialize());
    }
    return applicationStorage.isInitialized() ? &applicationStorage.pinnedWindows() : nullptr;
}
} // namespace

class ApplicationController::Impl {
  public:
    using CaptureOrigin = ScreenshotController::CaptureOrigin;
    enum class QuickActionRouting { Default, TryActiveScreenshot };
    enum class OwnedPause { None, Relocation };

    Impl(ApplicationController& owner, QApplication& application)
        : q(owner), app(application), restartCoordinator(application),
          groupManager(initializedPinnedWindowRepository()),
          systemTray(presentation::settings::builtInTrayCommandManifest(), &groupManager, &q) {
        QObject::connect(&floatingToolbar,
                         &presentation::FloatingToolbarController::actionRequested, &q,
                         [this](const QString& action) { dispatchFloatingAction(action); });
        QObject::connect(&floatingToolbar,
                         &presentation::FloatingToolbarController::customizeRequested, &q, [this] {
                             ensureMainWindow().showSettingsLocation(
                                 QStringLiteral("desktop-tools"),
                                 QStringLiteral("floating-toolbar"));
                         });
        QObject::connect(
            &floatingToolbar, &presentation::FloatingToolbarController::contentDropped, &q,
            [this](ScreenshotClipboardContentSnapshot snapshot, QStringList paths) {
                if (storage::ApplicationStorage::instance().directoryChanging())
                    return;
                static_cast<void>(actionGate.dispatch(
                    [this, snapshot = std::move(snapshot), paths = std::move(paths)]() mutable {
                        if (auto* controller = ensureScreenshotController())
                            controller->pinDroppedContent(std::move(snapshot), std::move(paths));
                    }));
            });
        QObject::connect(
            &floatingToolbar, &presentation::FloatingToolbarController::imageContentDropped, &q,
            [this](presentation::FloatingToolbarImageAction action,
                   ScreenshotClipboardContentSnapshot snapshot, QStringList paths,
                   std::shared_ptr<presentation::ImageStitchingImportReservation> reservation) {
                if (storage::ApplicationStorage::instance().directoryChanging())
                    return;
                static_cast<void>(actionGate.dispatch(
                    [this, action, snapshot = std::move(snapshot), paths = std::move(paths),
                     reservation = std::move(reservation)]() mutable {
                        const auto present = [&](auto& coordinator) {
                            if (!paths.isEmpty())
                                coordinator.presentFiles(paths);
                            else
                                coordinator.presentDroppedImage(std::move(snapshot),
                                                                std::move(reservation));
                        };
                        using Action = presentation::FloatingToolbarImageAction;
                        switch (action) {
                        case Action::Stitch:
                            present(ensureImageStitchingWindowCoordinator());
                            break;
                        case Action::Split:
                            present(ensureImageSplitWindowCoordinator());
                            break;
                        case Action::Edit:
                            present(ensureImageEditingWindowCoordinator());
                            break;
                        }
                    }));
            });
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &floatingToolbar,
                         &presentation::FloatingToolbarController::shutdown);
        QObject::connect(
            &systemTray, &presentation::SystemTrayController::screenshotRequested, &q,
            [this]() { dispatchQuickAction(presentation::GlobalShortcutAction::Screenshot); });
        QObject::connect(&systemTray, &presentation::SystemTrayController::showMainWindowRequested,
                         &q, [this]() { showMainWindow(); });
        QObject::connect(
            &systemTray, &presentation::SystemTrayController::restartRequested, &q, [this]() {
                const auto result = restartCoordinator.restart(
                    [this]() { return restartAllowed(); },
                    []() { return storage::ApplicationStorage::instance().flushNow().success; });
                if (!result.success) {
                    systemTray.showWarningMessage(ApplicationController::tr("Restart failed"),
                                                  result.error);
                }
            });
        QObject::connect(&systemTray,
                         &presentation::SystemTrayController::openFunctionSettingsRequested, &q,
                         [this]() { ensureMainWindow().showScreenshotSettings(); });
        QObject::connect(&systemTray, &presentation::SystemTrayController::openAboutRequested, &q,
                         [this]() { ensureMainWindow().showAbout(); });
        QObject::connect(
            &systemTray, &presentation::SystemTrayController::openRecordingFileRequested, &q,
            [](const QString& path) {
                static_cast<void>(presentation::recording::revealScreenRecordingFile(path));
            });
        QObject::connect(&systemTray, &presentation::SystemTrayController::exitRequested, &q, []() {
            if (storage::ApplicationStorage::instance().directoryChanging())
                return;
            QApplication::quit();
        });
        QObject::connect(
            &systemTray, &presentation::SystemTrayController::quickActionRequested, &q,
            [this](presentation::GlobalShortcutAction action) { dispatchQuickAction(action); });
        auto& pinnedStorage = storage::ApplicationStorage::instance();
        QObject::connect(&pinnedStorage, &storage::ApplicationStorage::pinnedWindowShowRequested,
                         &q, [this](const QString& id) {
                             static_cast<void>(actionGate.dispatch([this, id] {
                                 if (auto* controller = ensureScreenshotController())
                                     controller->showPinnedRecord(id);
                             }));
                         });
        QObject::connect(&pinnedStorage, &storage::ApplicationStorage::pinnedWindowsShowRequested,
                         &q, [this](const QStringList& ids) {
                             static_cast<void>(actionGate.dispatch([this, ids] {
                                 if (auto* controller = ensureScreenshotController())
                                     controller->showPinnedRecords(ids);
                             }));
                         });
        QObject::connect(&pinnedStorage, &storage::ApplicationStorage::pinnedWindowDeleteRequested,
                         &q, [this](const QVector<QString>& ids) {
                             static_cast<void>(actionGate.dispatch([this, ids] {
                                 if (auto* controller = ensureScreenshotController())
                                     controller->destroyPinnedRecords(ids);
                             }));
                         });
        QObject::connect(&pinnedStorage, &storage::ApplicationStorage::pinnedWindowsChanged,
                         &groupManager,
                         &presentation::PinnedWindowGroupManager::onPinnedRecordsChanged);
        QObject::connect(
            &groupManager,
            &presentation::PinnedWindowGroupManager::restoreActiveGroupWindowsRequested, &q,
            [this]() {
                static_cast<void>(actionGate.dispatch([this]() {
                    if (ScreenshotController* controller = ensureScreenshotController()) {
                        controller->restoreActivePinnedGroupWindows();
                    }
                }));
            });
        QObject::connect(&globalShortcutManager, &presentation::GlobalShortcutManager::activated,
                         &q, [this](presentation::GlobalShortcutAction action) {
                             if (action != presentation::GlobalShortcutAction::SwitchWindowGroup &&
                                 action != presentation::GlobalShortcutAction::RadialMenu)
                                 dispatchQuickAction(action,
                                                     QuickActionRouting::TryActiveScreenshot,
                                                     CaptureOrigin::GlobalShortcut);
                         });
        QObject::connect(&globalShortcutManager,
                         &presentation::GlobalShortcutManager::bindingActivated, &q,
                         [this](presentation::GlobalShortcutAction action, int registrationId) {
                             if (action == presentation::GlobalShortcutAction::SwitchWindowGroup)
                                 ensureWindowGroupSwitcher().activateShortcut(registrationId);
                             else if (action == presentation::GlobalShortcutAction::RadialMenu)
                                 static_cast<void>(actionGate.dispatch([this, registrationId] {
                                     ensureRadialMenu().activateShortcut(registrationId);
                                 }));
                         });
        QObject::connect(&globalShortcutManager, &presentation::GlobalShortcutManager::stateChanged,
                         &q,
                         [this](presentation::GlobalShortcutAction action,
                                const presentation::GlobalShortcutRegistrationState& state) {
                             systemTray.setGlobalShortcuts(action, state.shortcuts);
                         });
        QObject::connect(&globalShortcutManager,
                         &presentation::GlobalShortcutManager::globalShortcutsEnabledChanged, &q,
                         [this](bool enabled) {
                             systemTray.setQuickActionChecked(
                                 presentation::GlobalShortcutAction::ToggleGlobalShortcuts,
                                 !enabled);
                         });
        QObject::connect(
            &globalShortcutManager,
            &presentation::GlobalShortcutManager::focusedFullscreenSuppressionChanged, &systemTray,
            &presentation::SystemTrayController::setFocusedFullscreenSuppressionActive);
        QObject::connect(
            &globalShortcutManager,
            &presentation::GlobalShortcutManager::focusedFullscreenMouseSuppressionChanged,
            &globalMouseManager,
            &presentation::GlobalMouseManager::setFocusedFullscreenSuppressionActive);
        QObject::connect(&globalMouseManager,
                         &presentation::GlobalMouseManager::globalMouseEnabledChanged, &q,
                         [this](bool enabled) {
                             systemTray.setQuickActionChecked(
                                 presentation::GlobalShortcutAction::ToggleGlobalMouse, !enabled);
                         });
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &systemTray,
                         &presentation::SystemTrayController::hide);
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &globalMouseManager,
                         &presentation::GlobalMouseManager::shutdown);
        QObject::connect(
            &globalMouseManager, &presentation::GlobalMouseManager::operationFailed, &q,
            [this](const QString& message) {
#ifdef Q_OS_MACOS
                const auto state = globalMouseManager.permissionState().status;
                if (state == presentation::GlobalMousePermissionState::Status::ListenRequired ||
                    state ==
                        presentation::GlobalMousePermissionState::Status::AccessibilityRequired)
                    return;
#endif
                systemTray.showCaptureMessage(message, true);
            });
        QObject::connect(&globalMouseManager, &presentation::GlobalMouseManager::dragEvent, &q,
                         [this](const presentation::GlobalMouseDragEvent& event) {
                             using Kind = presentation::GlobalMouseDragEvent::Kind;
                             if (event.kind == Kind::Begin) {
                                 const QPointer<ApplicationController> lifetime(&q);
                                 static_cast<void>(actionGate.beginGesture(
                                     [this, lifetime, id = event.id] {
                                         if (lifetime)
                                             globalMouseManager.cancelGesture(id);
                                     },
                                     [this, event] { dispatchGlobalMouseEvent(event); },
                                     [this, event] {
                                         using Admission =
                                             presentation::AppPermissionService::Admission;
                                         return allowPermissions(
                                             presentation::requiredPermissions(
                                                 event.action, permissions.microphoneEnabled()),
                                             event.fromSettingsButton
                                                 ? Admission::CheckedAtGesturePress
                                                 : Admission::Fresh);
                                     }));
                                 return;
                             }
                             static_cast<void>(actionGate.dispatch(
                                 [this, event]() { dispatchGlobalMouseEvent(event); }));
                         });
        auto& applicationStorage = storage::ApplicationStorage::instance();
        auto* stacking = groupManager.stackingCoordinator();
        QObject::connect(&applicationStorage, &storage::ApplicationStorage::checkpointRequested,
                         stacking, &presentation::PinnedWindowStackingCoordinator::checkpoint);
        QObject::connect(&app, &QCoreApplication::aboutToQuit, stacking,
                         &presentation::PinnedWindowStackingCoordinator::shutdown);
        if (!applicationStorage.isInitialized()) {
            static_cast<void>(applicationStorage.initialize());
        }
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
        translationClient = std::make_unique<SnowShotApiClient>();
        translationService = &translation::TranslationService::forClient(
            *translationClient, applicationStorage.configuration(),
            presentation::LanguageManager::instance().currentLocale());
        QObject::connect(&presentation::LanguageManager::instance(),
                         &presentation::LanguageManager::languageChanged, translationService,
                         [this](const QString&, const QLocale& locale) {
                             translationService->setLocale(locale);
                         });
#endif
        // OCR process ownership is application-scoped. ScreenshotController
        // instances receive a consumer of this service instead of creating a
        // second child process for each controller.
        ScreenshotOcrRecognitionService::Options ocrOptions;
        ocrOptions.offlineRoot =
            QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("assets/ocr"));
        if (applicationStorage.isInitialized() &&
            !applicationStorage.configurationDirectory().trimmed().isEmpty()) {
            ocrOptions.cacheRoot = QDir(applicationStorage.configurationDirectory())
                                       .filePath(QStringLiteral("assets/ocr"));
        }
        ocrOptions.modelType = screenshotOcrModelTypeFromValue(
            applicationStorage.configuration()
                .value(QStringLiteral("text_recognition/model_type"))
                .toString());
        ocrOptions.textDetectionProcessing = screenshotOcrTextDetectionProcessingFromValue(
            applicationStorage.configuration().value(kOcrTextDetectionProcessingKey).toString());
        ocrRecognition = std::make_unique<ScreenshotOcrRecognitionService>(ocrOptions, &q);
        auto& configuration = applicationStorage.configuration();
        platform::windows::setAdministratorRestartGuard([this] { return restartAllowed(); });
#ifdef Q_OS_WIN
        migrationInput = new ApplicationInputGuard(&q);
        app.installEventFilter(migrationInput);
        applicationStorage.setDirectoryChangeHooks(
            [this] {
                if (!inspectAdmission(ApplicationOperation::Relocation).allowed())
                    return storage::StorageResult::failure(ApplicationController::tr(
                        "Finish capturing, recording, exporting, recognizing text, or updating "
                        "before changing storage"));
                auto pause = std::make_unique<DirectoryPause>();
                pause->sourceRoot =
                    storage::ApplicationStorage::instance().configurationDirectory();
                pause->restoredRoot = pause->sourceRoot;
                acquireApplicationPause(pause->resources, *migrationInput);
                auto* context = pause.get();
                // Restored root is assigned by storage after its durable transaction resolves.
                for (auto* window : QApplication::topLevelWidgets()) {
                    if (auto* pin = qobject_cast<ScreenshotPinnedWindow*>(window)) {
                        pin->suspendStorageWrites();
                        pause->resources.acquired(
                            [pin = QPointer<ScreenshotPinnedWindow>(pin), context] {
                                if (pin)
                                    pin->resumeStorageWrites(context->sourceRoot,
                                                             context->restoredRoot);
                            });
                    }
                }
                if (ocrRecognition) {
                    ocrRecognition->suspendStorage();
                    pause->resources.acquired([this, context] {
                        ocrRecognition->resumeStorage(
                            QDir(context->restoredRoot).filePath(QStringLiteral("assets/ocr")));
                    });
                }
                // Suspension can publish checkpoints and retire listeners synchronously.
                // Exclude only our reservation after every participant has finished acquiring.
                if (!inspectAdmission(ApplicationOperation::Relocation, OwnedPause::Relocation)
                         .allowed())
                    return storage::StorageResult::failure(ApplicationController::tr(
                        "Finish capturing, recording, exporting, recognizing text, or updating "
                        "before changing storage"));
                migrationPause = std::move(pause);
                return storage::StorageResult::ok();
            },
            [this](const QString& root) {
                if (migrationPause) {
                    migrationPause->restoredRoot = root;
                    migrationPause.reset();
                }
                reconcileMcpConfiguration();
            },
            [this] {
                if (ocrRecognition)
                    ocrRecognition->drainStorage();
            });
        QObject::connect(&applicationStorage, &storage::ApplicationStorage::directoryChangeFinished,
                         &q, [this] {
                             const auto intent = shellLaunches.takeStorage();
                             if (intent.fileArguments.isEmpty())
                                 return;
                             q.handleLaunchRequest(intent.replayArguments());
                         });
#endif
        applyRuntimeConfiguration(configuration.value(kPinBorderActiveColorKey),
                                  kPinBorderActiveColorKey);
        applyRuntimeConfiguration(configuration.value(kPinLockedBorderColorKey),
                                  kPinLockedBorderColorKey);
        applyRuntimeConfiguration(configuration.value(kPinShadowColorKey), kPinShadowColorKey);
        applyRuntimeConfiguration(configuration.value(kPinShadowActiveColorKey),
                                  kPinShadowActiveColorKey);
        applyRuntimeConfiguration(configuration.value(kPinLockedShadowColorKey),
                                  kPinLockedShadowColorKey);
        applyRuntimeConfiguration(configuration.value(kTrayEnabledKey), kTrayEnabledKey);
        applyRuntimeConfiguration(configuration.value(kTrayUseSystemIconColorKey),
                                  kTrayUseSystemIconColorKey);
        applyRuntimeConfiguration(configuration.value(kTrayIconKey), kTrayIconKey);
        applyRuntimeConfiguration(configuration.value(kTrayCustomIconKey), kTrayCustomIconKey);
        applyRuntimeConfiguration(configuration.value(kTrayDarkIconKey), kTrayDarkIconKey);
        applyRuntimeConfiguration(configuration.value(kTrayDarkCustomIconKey),
                                  kTrayDarkCustomIconKey);
        applyRuntimeConfiguration(configuration.value(kTrayLeftClickActionKey),
                                  kTrayLeftClickActionKey);
        applyRuntimeConfiguration(configuration.value(kTrayMiddleClickActionKey),
                                  kTrayMiddleClickActionKey);
        systemTray.setMenuOptions(stringList(configuration.value(kTrayMenuOptionsKey)));
        applyRuntimeConfiguration(configuration.value(kScreenshotDelaySecondsKey),
                                  kScreenshotDelaySecondsKey);
        applyRuntimeConfiguration(configuration.value(kFullscreenSuppressionKey),
                                  kFullscreenSuppressionKey);
        QObject::connect(&configuration, &storage::ConfigurationStore::valueChanged, &q,
                         [this](const QString& key, const QJsonValue& value) {
                             applyRuntimeConfiguration(value, key);
                         });
        QObject::connect(
            &configuration, &storage::ConfigurationStore::valuesCommitted, &q,
            [this, &configuration](storage::ConfigurationWriteOrigin origin, const auto& before,
                                   const auto& values) {
                const bool trayMenuChanged =
                    values.contains(kTrayMenuOptionsKey) &&
                    values.value(kTrayMenuOptionsKey) != before.value(kTrayMenuOptionsKey);
                bool translationAvailabilityChanged = false;
#if SNOW_SHOT_ENABLE_EXTENDED_FEATURES
                translationAvailabilityChanged = values.contains(kTranslationPageEnabledKey) &&
                                                 values.value(kTranslationPageEnabledKey) !=
                                                     before.value(kTranslationPageEnabledKey);
#endif
                if (trayMenuChanged || translationAvailabilityChanged) {
                    systemTray.setMenuOptions(stringList(configuration.value(kTrayMenuOptionsKey)),
                                              translationAvailabilityChanged ||
                                                  origin ==
                                                      storage::ConfigurationWriteOrigin::Remote);
                }
                const bool modelChanged = values.contains(kOcrModelTypeKey);
                if (started &&
                    (modelChanged || values.contains(kOcrTextDetectionProcessingKey) ||
                     values.contains(QStringLiteral("text_recognition/resident_process")) ||
                     values.contains(QStringLiteral("text_recognition/model_hot_start")) ||
                     values.contains(QStringLiteral("text_recognition/hardware_acceleration")))) {
                    applyOcrConfiguration();
                }
            });
        mcpLifecycle = std::make_unique<mcp::McpRuntimeLifecycle>(mcp::McpRuntimeLifecycle::Hooks{
            [this] { return startMcp(); }, [this](auto done) { mcpGraph.drain(std::move(done)); },
            [this] { mcpGraph.stop(); }});
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &imageCompression,
                         &presentation::ImageCompressionWindowCoordinator::shutdown);
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &q, [this] {
            shuttingDown = true;
            delete historyBatchExport.data();
            deferredStartup.stop();
            mcpLifecycle->shutdown();
        });
        QObject::connect(&configuration, &storage::ConfigurationStore::valueChanged, &q,
                         [this](const QString& key, const QJsonValue&) {
                             if (key == kMcpEnabledKey) {
                                 // Yield so a settings mutation can return through its current
                                 // service graph.
                                 QTimer::singleShot(0, &q, [this] { reconcileMcpConfiguration(); });
                             }
                         });
        reconcileMcpConfiguration();
#ifdef Q_OS_MACOS
        reopenHandler = std::make_unique<platform::macos::ApplicationReopenHandler>(
            [this]() { showMainWindow(); });
#endif
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        auto memoryOptions = runtime::nativeMemoryOptimizationOptions();
        memoryOptions.enabled = [] {
            return storage::ApplicationStorage::instance()
                       .configuration()
                       .value(QStringLiteral("system/memory_optimization_policy"))
                       .toString() == QStringLiteral("smart_control");
        };
        memoryOptions.safe = [this] { return memoryTrimmingIsSafe(); };
        memoryOptimization = std::make_unique<runtime::MemoryOptimizationController>(
            runtime::RuntimeActivityTracker::shared(), std::move(memoryOptions), &q);
#endif
    }

    ~Impl() {
        shuttingDown = true;
        deferredStartup.stop();
        if (mcpLifecycle)
            mcpLifecycle->shutdown();
        storage::ApplicationStorage::instance().waitForDirectoryChange();
        groupManager.stackingCoordinator()->shutdown();
        if (memoryOptimization)
            memoryOptimization->stop();
        floatingToolbar.shutdown();
        mcpGraph.stop();
        platform::windows::setAdministratorRestartGuard({});
        storage::ApplicationStorage::instance().setDirectoryChangeHooks({}, {});
        if (mainWindow != nullptr) {
            mainWindow->setAttribute(Qt::WA_DeleteOnClose, false);
            delete mainWindow;
        }
    }

    [[nodiscard]] OperationAdmission
    inspectAdmission(ApplicationOperation operation,
                     OwnedPause ownedPause = OwnedPause::None) const {
        const auto& applicationStorage = storage::ApplicationStorage::instance();
        OperationFacts facts;
        facts.suspended =
            ownedPause != OwnedPause::Relocation && migrationInput && migrationInput->active;
        facts.storageChanging = applicationStorage.directoryChanging();
        facts.captureBusy = screenshotController && screenshotController->blocksApplicationUpdate(
                                                        ownedPause == OwnedPause::None);
        facts.directCaptureBusy =
            directCaptureController && directCaptureController->blocksApplicationUpdate();
        facts.unsavedEditors =
            imageEditingWindowCoordinator && imageEditingWindowCoordinator->hasUnsavedChanges();
        facts.ocrBusy = ocrRecognition && ocrRecognition->storageBusy();
        facts.mcpBusy = mcpGraph.busy();
        facts.diagnosticsBusy =
            operation == ApplicationOperation::Trim
                ? applicationStorage.status().diagnostics.exporting
                : diagnostics::DiagnosticsService::instance().status().exporting;
        facts.exports =
            historyBatchExport || ScreenshotExportCoordinator::shared().pendingJobCount() != 0;
        facts.administratorPending = platform::windows::administratorOperationPending();
        if (operation == ApplicationOperation::Trim) {
            facts.captureInteracting =
                screenshotController &&
                screenshotController->blocksMemoryTrimming(ownedPause == OwnedPause::None);
            facts.pinOrToolbarInteraction = floatingToolbar.blocksMemoryTrimming();
        }
        if (operation == ApplicationOperation::Trim)
            facts.foreground = runtime::currentProcessOwnsForegroundWindow();
        return inspectOperation(operation, facts);
    }

    [[nodiscard]] bool restartAllowed() const {
        return inspectAdmission(ApplicationOperation::Restart).allowed();
    }

    [[nodiscard]] bool memoryTrimmingIsSafe() const {
        if (!inspectAdmission(ApplicationOperation::Trim).allowed())
            return false;
        return runtime::memoryOptimizationUiIsSafe([this](const QWidget* window) {
            if (const auto* pin = qobject_cast<const ScreenshotPinnedWindow*>(window))
                return !pin->blocksMemoryTrimming();
            return floatingToolbar.ownsIdleSurface(window);
        });
    }

    void restoreApplicationInput(ApplicationInputGuard& input) {
        const QPointer<ApplicationController> lifetime(&q);
        input.active = false;
        reconcileSuspension();
        if (!lifetime)
            return;
        globalMouseManager.setCaptureAvailable(
            !applicationSuspended() &&
            (!screenshotController || screenshotController->captureAvailable()));
        if (!lifetime)
            return;
        systemTray.setEnabled(!applicationSuspended() && storage::ApplicationStorage::instance()
                                                             .configuration()
                                                             .value(kTrayEnabledKey)
                                                             .toBool());
    }

    void acquireApplicationPause(QuiescenceSession& pause, ApplicationInputGuard& input) {
        const QPointer<ApplicationController> lifetime(&q);
        input.active = true;
        pause.acquired([this, lifetime, &input] {
            if (lifetime)
                restoreApplicationInput(input);
        });
        // Close admission before the stacking checkpoint can notify reentrant producers.
        if (screenshotController)
            screenshotController->setCaptureSuspended(true);
        if (!lifetime)
            return;
        mcpGraph.setSourcesSuspended(true);
        if (!lifetime)
            return;
        groupManager.stackingCoordinator()->beginMutation();
        if (!lifetime)
            return;
        pause.acquired([this, lifetime] {
            if (lifetime)
                groupManager.stackingCoordinator()->endMutation();
        });
        reconcileSuspension(); // close delayed/programmatic admission before draining producers
        if (!lifetime)
            return;
        systemTray.setEnabled(false);
        globalMouseManager.setCaptureAvailable(false);
        if (!lifetime)
            return;
        const auto token = globalShortcutManager.suspendRegistrations();
        pause.acquired([this, lifetime, token] {
            if (lifetime)
                globalShortcutManager.resumeRegistrations(token);
        });
    }

    void reportSelectedFilePinFailure(const QString& message) {
        if (!mainWindow || !mainWindow->isVisible() || mainWindow->isMinimized()) {
            systemTray.showWarningMessage(
                ApplicationController::tr("Could not pin selected files to screen"), message);
            return;
        }
        MainWindow& window = ensureMainWindow();
        window.showAndActivate();
        adqt::widgets::AdMessage::Request request;
        request.key = QStringLiteral("pin-selected-files-error");
        request.content = message;
        adqt::widgets::AdMessageService::warning(std::move(request), &window);
    }

#ifdef Q_OS_WIN
    void dispatchShellFiles(const QStringList& arguments, std::function<void()> finished = {}) {
        using platform::windows::ShellAction;
        ShellLaunchCoordinator::FirstFileCompletion completion(std::move(finished));
        QStringList plainPins;
        auto dispatch = [&](ShellAction action, QStringList paths) {
            if (paths.isEmpty())
                return;
            auto ready = completion.take();
            if (!actionGate.dispatch([this, action, paths = std::move(paths), ready]() mutable {
                    switch (action) {
                    case ShellAction::Pin:
                    case ShellAction::Annotate:
                        if (auto* controller = ensureScreenshotController()) {
                            controller->pinFilesToScreen(std::move(paths), std::move(ready),
                                                         action == ShellAction::Annotate);
                            return;
                        }
                        break;
                    case ShellAction::Stitch:
                        ensureImageStitchingWindowCoordinator().presentFiles(paths, true);
                        break;
                    case ShellAction::Split:
                        ensureImageSplitWindowCoordinator().presentFiles(paths, true);
                        break;
                    case ShellAction::Edit:
                        ensureImageEditingWindowCoordinator().presentFiles(paths, true);
                        break;
                    case ShellAction::Compress:
                        imageCompression.presentFiles(paths);
                        break;
                    }
                    if (ready)
                        ready();
                }) &&
                ready)
                ready();
        };
        for (qsizetype i = 0; i + 1 < arguments.size(); i += 2) {
            const auto flag = arguments.at(i);
            const auto operand = arguments.at(i + 1);
            if (flag == u"--edit-with-snow-shot") {
                plainPins.append(operand);
                continue;
            }
            dispatch(ShellAction::Pin, std::exchange(plainPins, {}));
            if (const auto action = shellFileAction(flag)) {
                dispatch(*action, {operand});
                continue;
            }
            if (flag != u"--explorer-selection")
                continue;
            const auto directory = platform::windows::shellBatchDirectory(
                edition::isMini, distribution::isStoreManaged());
            if (directory.empty())
                continue;
            QFile file(directory / operand.toStdWString());
            if (!file.open(QIODevice::ReadOnly))
                continue;
            QTextStream stream(&file);
            stream.setEncoding(QStringConverter::Utf16LE);
            const auto header = stream.readLine();
            bool valid = false;
            const auto index = header.toUInt(&valid);
            if (!valid || index >= platform::windows::shellActionIds.size()) {
                file.remove();
                continue;
            }
            const auto action = static_cast<ShellAction>(index);
            const auto formats = platform::windows::acceptsDocuments(action)
                                     ? supportedPinFileExtensions()
                                     : image::supportedImageFileExtensions();
            QStringList paths;
            while (!stream.atEnd()) {
                const auto path = stream.readLine();
                const QFileInfo info(path);
                if (info.isAbsolute() && formats.contains(info.suffix().toLower()))
                    paths.append(path);
            }
            file.remove();
            dispatch(action, std::move(paths));
        }
        dispatch(ShellAction::Pin, std::move(plainPins));
    }
#endif

    void applyOcrConfiguration() {
        if (ocrRecognition == nullptr)
            return;
        const auto& configuration = storage::ApplicationStorage::instance().configuration();
        ocrRecognition->setRuntimeConfiguration(
            {screenshotOcrModelTypeFromValue(configuration.value(kOcrModelTypeKey).toString()),
             configuration.value(QStringLiteral("text_recognition/resident_process")).toBool(),
             configuration.value(QStringLiteral("text_recognition/model_hot_start")).toBool(),
             screenshotOcrTextDetectionProcessingFromValue(
                 configuration.value(kOcrTextDetectionProcessingKey).toString()),
             configuration.value(QStringLiteral("text_recognition/hardware_acceleration"))
                 .toBool()});
    }

    void reconcileMcpConfiguration() {
        const bool enabled =
            storage::ApplicationStorage::instance().configuration().value(kMcpEnabledKey).toBool();
        if (!enabled)
            app.setProperty("snowShotMcpStartError", QVariant());
        if (mcpLifecycle)
            mcpLifecycle->setEnabled(enabled);
    }

    bool applicationSuspended() const {
        return migrationInput && migrationInput->active;
    }

    bool actionsAvailable() const {
        return !shuttingDown && !applicationSuspended() &&
               !storage::ApplicationStorage::instance().directoryChanging();
    }

    void reconcileSuspension() {
        const bool suspended = applicationSuspended();
        globalMouseManager.setRadialMenuAvailable(!suspended && !shuttingDown);
        if (suspended && radialMenu)
            radialMenu->cancel();
        if (screenshotController)
            screenshotController->setCaptureSuspended(suspended);
        mcpGraph.setSourcesSuspended(suspended);
        if (mcpLifecycle) {
            if (suspended)
                mcpLifecycle->setSuspended(true);
            // Read desired state before reopening: its deferred settings callback may not
            // have run while a synchronous storage completion was waiting for the worker.
            reconcileMcpConfiguration();
            if (!suspended)
                mcpLifecycle->setSuspended(false);
        }
        if (!suspended && !shuttingDown) {
            deferredStartup.resume();
        }
    }

    mcp::McpRuntimeLifecycle::StartOutcome startMcp() {
        app.setProperty("snowShotMcpStartError", QVariant());
        if (shuttingDown || applicationSuspended() ||
            storage::ApplicationStorage::instance().directoryChanging())
            return {};
        auto* controller = ensureScreenshotController();
        ensureDirectCaptureController();
        ensureSettingsRuntime();
        mcp::McpRuntimeGraph::Ports graphPorts;
        graphPorts.screenshots = controller;
        graphPorts.groups = &groupManager;
        auto& sourcePorts = graphPorts.sources;
        sourcePorts.captureAllowed = [this] {
            if (applicationSuspended() || shuttingDown)
                return QStringLiteral("busy");
#ifdef Q_OS_MACOS
            if (!permissions.allow({presentation::AppPermission::ScreenRecording}))
                return QStringLiteral("permission_required");
#endif
            if (screenshotController && screenshotController->captureAcquisitionActive())
                return QStringLiteral("busy");
            return QString();
        };
        sourcePorts.capture = [this](const auto& params, auto done, auto budget) {
            return directCaptureController->mcpCapture(params, std::move(done), std::move(budget));
        };
        sourcePorts.cancelCapture = [this] { directCaptureController->cancelMcpCapture(); };
        sourcePorts.history = &storage::ApplicationStorage::instance().captureHistory();
        sourcePorts.loadPin = [](const QString& id, auto budget) {
            return storage::ApplicationStorage::instance().pinnedWindows().loadRecord(id, budget);
        };
        sourcePorts.livePin =
            [this](const QString& id,
                   auto budget) -> std::optional<mcp::McpSourceResolver::LivePin> {
            const auto* window = groupManager.liveWindow(id);
            if (!window)
                return std::nullopt;
            const auto state = window->automationState();
            const auto size = state.value(QStringLiteral("source_size")).toArray();
            const qint64 width = size.size() == 2 ? size[0].toInt() : 0;
            const qint64 height = size.size() == 2 ? size[1].toInt() : 0;
            const qint64 pixels = width * height;
            if (width <= 0 || height <= 0 || pixels > 64000000) {
                static_cast<void>(budget(-1));
                return std::nullopt;
            }
            if (!budget(pixels * 8 + 64 * 1024 * 1024))
                return std::nullopt;
            return mcp::McpSourceResolver::LivePin{
                window->persistenceSnapshot(), window->recognitionSnapshot(),
                state.value(QStringLiteral("active_tool")).toString()};
        };
        auto& appPorts = graphPorts.application;
        appPorts.storage = &storage::ApplicationStorage::instance();
        appPorts.settings = runtimeSession.get();
        appPorts.permissions = &permissions;
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
        appPorts.translation = translationService;
#endif
        appPorts.restartAllowed = [this] { return restartAllowed(); };
        appPorts.action = [this](const QString& action, const QJsonObject& params) {
            if (action == u"show_main")
                showMainWindow();
            else if (action == u"show_history")
                ensureMainWindow().showScreenshotHistory();
            else if (action == u"show_pinned")
                ensureMainWindow().showPinToScreenManagement();
            else if (action == u"show_translation") {
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
                ensureMainWindow().openTranslationPage();
#else
                return false;
#endif
            } else if (action == u"show_settings") {
                const auto page = params.value(QStringLiteral("page_id")).toString();
                if (page.isEmpty())
                    ensureMainWindow().showScreenshotSettings();
                else if (settingsRegistry->catalog().page(page))
                    ensureMainWindow().showSettingsLocation(
                        page, params.value(QStringLiteral("section_id")).toString());
                else
                    return false;
            } else if (action == u"restart") {
                return restartCoordinator
                    .restart(
                        [this] { return restartAllowed(); },
                        [] { return storage::ApplicationStorage::instance().flushNow().success; })
                    .success;
            } else if (action == u"quit") {
                if (!restartAllowed())
                    return false;
                app.quit();
            } else
                return false;
            return true;
        };
        appPorts.historyAction = [this, controller](const QString& id, const QString& action) {
            if (controller->blocksApplicationUpdate())
                return false;
            if (action == u"edit")
                return editHistoryRecord(id);
            else if (action == u"pin")
                controller->pinHistoryRecord(id);
            else
                return false;
            return true;
        };
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
        graphPorts.selectedText = [](QObject* lifetime, auto done) -> std::function<void()> {
            auto* capture = new presentation::SelectedTextTranslationController(lifetime);
            QObject::connect(capture, &presentation::SelectedTextTranslationController::textReady,
                             capture, [capture, done = std::move(done)](const QString& text) {
                                 done(text, {});
                                 capture->deleteLater();
                             });
            capture->capture();
            return [capture = QPointer<presentation::SelectedTextTranslationController>(capture)] {
                if (capture) {
                    capture->cancel();
                    capture->deleteLater();
                }
            };
        };
#endif
        auto& documentPorts = graphPorts.documents;
        documentPorts.recognition = ocrRecognition.get();
        documentPorts.qrRecognition = controller->mcpQrRecognition();
        documentPorts.api = apiClient();
        documentPorts.autoFilter = ScreenshotAutoFilterController::detectRegions;
        documentPorts.pin = [controller](QImage image, auto done) {
            ScreenshotClipboardContent content;
            content.image = std::move(image);
            return controller->mcpPinContent(std::move(content), std::move(done));
        };
        const auto historyEntryFromSource = [](mcp::McpDocumentService::Source source) {
            ScreenshotHistoryEntry entry;
            entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            entry.createdUtc = QDateTime::currentDateTimeUtc();
            entry.persistent = false;
            entry.recordedCanvasBounds = source.canvasBounds.toAlignedRect();
            if (source.images.isEmpty() && !source.image.isNull()) {
                if (entry.recordedCanvasBounds.isEmpty())
                    entry.recordedCanvasBounds = QRect(QPoint(), source.image.size());
                source.images.append({source.image, QRectF(entry.recordedCanvasBounds)});
            }
            entry.selection = source.selection.value_or(ScreenshotSelectionParams{});
            if (!source.selection)
                entry.selection.selection = entry.recordedCanvasBounds;
            entry.canvasHistory = std::move(source.documentHistory);
            entry.documentSession = std::move(source.documentSession);
            entry.originalContent = std::move(source.originalContent);
            entry.recognitionResults = std::move(source.recognitionResults);
            entry.tool = std::move(source.tool);
            for (const auto& image : source.images) {
                ScreenshotHistoryDisplay display;
                display.stableId = QStringLiteral("mcp:%1").arg(entry.displays.size());
                display.name = display.stableId;
                display.image = image.image;
                display.sourceCanvasRect = image.canvasRect.toAlignedRect();
                display.sourceCanvasOrigin = display.sourceCanvasRect->topLeft();
#ifdef Q_OS_MACOS
                display.canvasUsesPoints = true;
#endif
                display.backingScale = image.canvasRect.width() > 0
                                           ? image.image.width() / image.canvasRect.width()
                                           : 1.0;
                entry.displays.append(std::move(display));
            }
            return entry;
        };
        documentPorts.present = [this, controller, historyEntryFromSource](auto source, auto done) {
            if (source.presentInImageEditing) {
                if (!actionsAvailable() || source.images.size() != 1)
                    return false;
                // Image editing owns the full base and its editable annotations. The screenshot
                // selection describes an export region within that document.
                presentation::ImageEditingSource edited;
                edited.canvasRect = source.images.front().canvasRect;
                edited.image = std::move(source.images.front().image);
                edited.canvasSession = std::move(source.documentSession);
                edited.canvasHistory = std::move(source.documentHistory);
                edited.recognition = std::move(source.recognitionResults);
                return ensureImageEditingWindowCoordinator().presentDocument(std::move(edited),
                                                                             std::move(done));
            }
            return controller->mcpPresentDocument(historyEntryFromSource(std::move(source)),
                                                  std::move(done));
        };
        documentPorts.pinDocument =
            [controller, historyEntryFromSource](auto source, QImage background, auto done) {
                return controller->mcpPinDocument(historyEntryFromSource(std::move(source)),
                                                  std::move(background), std::move(done));
            };
        auto& ports = graphPorts.session;
        ports.state = [controller] { return controller->mcpState(); };
        ports.command = [controller](const QString& method, const QJsonObject& params,
                                     mcp::ScreenshotMcpSession::Ports::CommandCompletion done) {
            controller->mcpCommand(method, params, std::move(done));
        };
        ports.cancelCommand = [controller] { controller->mcpCancelCommand(); };
        ports.detached = [controller] { controller->mcpDetached(); };
        ports.begin = [this, controller](const QJsonObject& options, QString* error) {
            if (directCaptureController->blocksApplicationUpdate()) {
                if (error)
                    *error = QStringLiteral("busy");
                return false;
            }
#ifdef Q_OS_MACOS
            if (!permissions.allow({presentation::AppPermission::ScreenRecording})) {
                if (error)
                    *error = QStringLiteral("permission_required");
                return false;
            }
#endif
            return controller->mcpBegin(options, error);
        };
        ports.cancel = [this, controller]() {
            controller->mcpCancelCapture();
            if (directCaptureController)
                directCaptureController->cancelMcpCapture();
        };
        ports.selection = [controller](const QJsonObject& params, QString* error) {
            return controller->mcpSetSelection(params, error);
        };
        ports.tool = [controller](const QString& tool, QString* error) {
            return controller->mcpSetTool(tool, error);
        };
        ports.annotations = [controller](const QByteArray& bytes, QJsonObject* result,
                                         QString* error) {
            return controller->mcpApplyAnnotations(bytes, result, error);
        };
        ports.history = [controller](bool redo) {
            if (redo)
                controller->mcpRedoCanvasEdit();
            else
                controller->mcpUndoCanvasEdit();
        };
        ports.artifact = [controller](qreal scale) { return controller->mcpExportArtifact(scale); };
        ports.pin = [controller](auto artifact, auto completion) {
            return controller->mcpPinArtifact(std::move(artifact), std::move(completion));
        };
        ports.direct = [this](const QJsonObject& params, auto completion) {
            return directCaptureController->mcpCapture(params, std::move(completion));
        };
        auto outcome = mcpGraph.start(std::move(graphPorts));
        if (!outcome.available) {
            app.setProperty("snowShotMcpStartError", QVariant::fromValue(mcpGraph.startupError()));
            qWarning("Unable to start Snow Shot MCP server: %s", qPrintable(outcome.error));
        }
        return outcome;
    }

    void start(const QStringList& initialArguments, std::function<void()> maintenance) {
        if (started) {
            return;
        }
        started = true;

#ifdef Q_OS_MACOS
        permissions.setMicrophoneEnabled(storage::RecordingSettings().microphoneEnabled());
        globalMouseManager.usePermissionSnapshot(false, false);
        QObject::connect(&permissions, &presentation::AppPermissionService::changed, &q, [this] {
            const auto& snapshot = permissions.snapshot();
            globalMouseManager.usePermissionSnapshot(
                snapshot.granted(presentation::AppPermission::InputMonitoring),
                snapshot.granted(presentation::AppPermission::Accessibility));
        });
        QObject::connect(&permissions, &presentation::AppPermissionService::refreshed, &q, [this] {
            const auto missing = permissions.takeStartupMissing();
            if (!missing.isEmpty())
                ensureMainWindow().showAppPermissions(
                    presentation::appPermissionId(missing.first()));
        });
        QObject::connect(&globalMouseManager,
                         &presentation::GlobalMouseManager::permissionRefreshRequested,
                         &permissions, &presentation::AppPermissionService::refresh);
        permissions.refresh();
#endif
        systemTray.show();
        globalShortcutManager.initialize();
        globalMouseManager.setCaptureAvailable(ensureScreenshotController()->captureAvailable());
        globalMouseManager.setRadialMenuAvailable(actionsAvailable());
        globalMouseManager.initialize();
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, &globalMouseManager,
                         [this](Qt::ApplicationState state) {
                             if (state == Qt::ApplicationActive) {
#ifdef Q_OS_MACOS
                                 permissions.refresh();
#else
                                 globalMouseManager.refreshPermission();
#endif
                             }
                         });
        const QPointer<ApplicationController> guard(&q);
        auto resume = [guard, maintenance = std::move(maintenance)]() mutable {
            if (guard)
                guard->m_impl->finishStartup(std::move(maintenance));
        };
        if (parseShellImageLaunchRequest(initialArguments).requested)
            q.handleLaunchRequest(initialArguments, std::move(resume));
        else
            resume();
    }

    void finishStartup(std::function<void()> maintenance) {
        deferredStartup.start({std::move(maintenance),
                               [this] {
                                   if (auto* controller = ensureScreenshotController())
                                       controller->prewarmResources();
                               },
                               [this] { restorePinnedWindows(); },
                               [this] { applyOcrConfiguration(); },
                               [this] {
                                   if (distribution::isStoreManaged()) {
                                       if (auto* controller = ensureScreenshotController())
                                           controller->offerRecordingRecovery();
                                   }
                               }});
    }

    ScreenshotController* ensureScreenshotController() {
        if (screenshotController == nullptr) {
            screenshotController = std::make_unique<ScreenshotController>(
                &q, &groupManager, ocrRecognition.get(), apiClient());
            screenshotController->setCaptureSuspended(applicationSuspended());
            screenshotController->setGlobalMouseActivationModifiersQuery(
                [this] { return globalMouseManager.heldActivationModifiers(); });
            QObject::connect(
                &globalMouseManager, &presentation::GlobalMouseManager::dragUpdatePending,
                screenshotController.get(), &ScreenshotController::requestGlobalMouseFrame);
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::globalMouseSampleRequested, &globalMouseManager,
                             &presentation::GlobalMouseManager::deliverPendingDrag);
#ifdef Q_OS_MACOS
            screenshotController->setCaptureBackgroundWindow(mainWindow);
#endif
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::recordingExportNotificationRequested,
                             &systemTray,
                             &presentation::SystemTrayController::showRecordingExportMessage);
            QObject::connect(
                screenshotController.get(), &ScreenshotController::exportTaskFailed, &systemTray,
                [this](const QString& message) { systemTray.showCaptureMessage(message, true); });
            screenshotController->setPrepareCaptureAcquisition([this] {
                return floatingToolbar.beginCaptureActivity(QStringLiteral("selection"));
            });
            screenshotController->setImageEditingPresenter(
                [this](QImage image, std::function<void(bool)> completion) {
                    bool presented = false;
                    static_cast<void>(actionGate.dispatch([&] {
                        presentation::ImageEditingSource source;
                        source.pixelSize = image.size();
                        source.canvasRect = QRectF(QPointF(), QSizeF(source.pixelSize));
                        source.image = std::move(image);
                        source.flattened = true;
                        presented = ensureImageEditingWindowCoordinator().presentDocument(
                            std::move(source), std::move(completion));
                    }));
                    return presented;
                });
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::captureActivityChanged, &floatingToolbar,
                             [this](const QString& source, bool active) {
                                 if (!active || source != u"selection")
                                     floatingToolbar.setCaptureActive(source, active);
                             });
#ifdef Q_OS_MACOS
            screenshotController->setRecordingPermissionCheck(
                [this](bool screen, bool microphone, bool input, bool notify) {
                    presentation::AppPermissions required;
                    if (screen)
                        required.append(presentation::AppPermission::ScreenRecording);
                    if (microphone)
                        required.append(presentation::AppPermission::Microphone);
                    if (input)
                        required.append(presentation::AppPermission::InputMonitoring);
                    return notify ? allowPermissions(required) : permissions.allow(required);
                });
            screenshotController->setRecordingPreviewPermissionSnapshot(permissions.snapshot());
            QObject::connect(&permissions, &presentation::AppPermissionService::changed,
                             screenshotController.get(), [this] {
                                 screenshotController->setRecordingPreviewPermissionSnapshot(
                                     permissions.snapshot());
                             });
#else
            screenshotController->setRecordingPermissionCheck(
                [](bool, bool, bool, bool) { return true; });
#endif
            QObject::connect(
                screenshotController.get(), &ScreenshotController::accessibilityPermissionRequested,
                &q, [this] {
                    permissions.refresh();
                    ensureMainWindow().showAppPermissions(
                        presentation::appPermissionId(presentation::AppPermission::Accessibility));
                });
            QObject::connect(
                screenshotController.get(), &ScreenshotController::selectedFilePinFailed, &q,
                [this](const QString& message) { reportSelectedFilePinFailure(message); });
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::showMainWindowRequested, &q,
                             [this]() { showMainWindow(); });
            QObject::connect(
                screenshotController.get(), &ScreenshotController::imageStitchingRequested, &q,
                [this](const QVector<ScreenshotPinnedImageSnapshot>& snapshots) {
                    static_cast<void>(actionGate.dispatch([this, snapshots] {
                        ensureImageStitchingWindowCoordinator().presentPinnedWindows(snapshots);
                    }));
                });
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::imageSplittingRequested, &q,
                             [this](const presentation::ImageSplitSource& source) {
                                 static_cast<void>(actionGate.dispatch([this, source] {
                                     ensureImageSplitWindowCoordinator().presentSource(source);
                                 }));
                             });
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::imageEditingSourceRequested, &q,
                             [this](const ScreenshotExportSource& source) {
                                 static_cast<void>(actionGate.dispatch([this, source] {
                                     ensureImageEditingWindowCoordinator().presentSource(source);
                                 }));
                             });
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::imageCompressionRequested, &q,
                             [this](const ScreenshotPinnedImageSnapshot& snapshot) {
                                 static_cast<void>(actionGate.dispatch([this, snapshot] {
                                     imageCompression.presentSnapshot(snapshot);
                                 }));
                             });
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::pinnedImageEditingRequested, &q,
                             [this](const QString& id) {
                                 static_cast<void>(actionGate.dispatch([this, id] {
                                     ensureImageEditingWindowCoordinator().presentPinnedRecord(id);
                                 }));
                             });
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::translationPageRequested, &q,
                             [this](const QString& text) {
                                 ensureSelectedTextTranslationCoordinator().presentText(text);
                             });
#endif
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::captureAvailabilityChanged, &globalMouseManager,
                             &presentation::GlobalMouseManager::setCaptureAvailable);
            QObject::connect(screenshotController.get(),
                             &ScreenshotController::globalMouseCaptureEnded, &globalMouseManager,
                             &presentation::GlobalMouseManager::cancelGesture);
        }
        return screenshotController.get();
    }

    void applyRuntimeConfiguration(const QJsonValue& value, const QString& key) {
        if (key == u"system/memory_optimization_policy" && memoryOptimization)
            memoryOptimization->synchronizePolicy();
        if (key == QStringLiteral("screen_recording/enable_microphone"))
            permissions.setMicrophoneEnabled(value.toBool());
        if (key == kPinBorderWidthKey) {
            ScreenshotPinnedWindow::setRuntimeBorderWidth(value.toInt(1));
        } else if (key == kPinBorderColorKey) {
            QColor color = storage::colorFromRgbaString(value.toString());
            if (!color.isValid()) {
                color = QColor(219, 219, 219, 255);
            }
            ScreenshotPinnedWindow::setRuntimeBorderColor(color);
        } else if (key == kPinLockedBorderColorKey) {
            ScreenshotPinnedWindow::setRuntimeLockedBorderColor(
                storage::colorFromRgbaString(value.toString()));
        } else if (key == kPinBorderActiveColorKey) {
            QColor color = storage::colorFromRgbaString(value.toString());
            if (!color.isValid()) {
                color = QColor(105, 177, 255, 255);
            }
            ScreenshotPinnedWindow::setRuntimeBorderActiveColor(color);
        } else if (key == kPinShadowColorKey) {
            ScreenshotPinnedWindow::setRuntimeShadowColor(
                storage::colorFromRgbaString(value.toString()));
        } else if (key == kPinShadowActiveColorKey) {
            ScreenshotPinnedWindow::setRuntimeShadowActiveColor(
                storage::colorFromRgbaString(value.toString()));
        } else if (key == kPinLockedShadowColorKey) {
            ScreenshotPinnedWindow::setRuntimeLockedShadowColor(
                storage::colorFromRgbaString(value.toString()));
        } else if (key == kTrayEnabledKey) {
            const bool enabled = value.isBool() ? value.toBool() : true;
            systemTray.setEnabled(enabled && !applicationSuspended());
            ScreenshotPinnedWindow::setRuntimeTrayEnabled(enabled);
        } else if (key == kTrayUseSystemIconColorKey) {
            systemTray.setUseSystemIconColor(value.toBool(false));
        } else if (key == kTrayIconKey) {
            systemTray.setIconSelection(value.toString(QStringLiteral("default")));
        } else if (key == kTrayCustomIconKey) {
            systemTray.setCustomIconPath(value.toString());
        } else if (key == kTrayDarkIconKey) {
            systemTray.setDarkIconSelection(value.toString(QStringLiteral("inherit")));
        } else if (key == kTrayDarkCustomIconKey) {
            systemTray.setDarkCustomIconPath(value.toString());
        } else if (key == kTrayLeftClickActionKey) {
            systemTray.setLeftClickAction(value.toString(QStringLiteral("screenshot")));
        } else if (key == kTrayMiddleClickActionKey) {
            systemTray.setMiddleClickAction(value.toString(QStringLiteral("screenshot_fixed")));
        } else if (key == kScreenshotDelaySecondsKey) {
            systemTray.setScreenshotDelaySeconds(value.toInt(3));
        } else if (key == kFullscreenSuppressionKey) {
            systemTray.setQuickActionChecked(
                presentation::GlobalShortcutAction::ToggleDisableOnFocusedFullscreenWindow,
                value.toBool());
        }
    }

    MainWindow& ensureMainWindow() {
        if (mainWindow == nullptr) {
            ensureSettingsRuntime();
            mainWindow = new MainWindow(*settingsRegistry, *runtimeSession, nullptr, apiClient());
#ifdef Q_OS_MACOS
            if (screenshotController)
                screenshotController->setCaptureBackgroundWindow(mainWindow);
            QObject::connect(mainWindow, &MainWindow::aboutToShowAndActivate, &q, [this] {
                if (screenshotController)
                    screenshotController->releaseCaptureBackgroundWindow();
            });
#endif
            QObject::connect(mainWindow, &QObject::destroyed, &q,
                             [this]() { mainWindow = nullptr; });
            QObject::connect(mainWindow, &MainWindow::screenshotRequested, &q, [this]() {
                dispatchQuickAction(presentation::GlobalShortcutAction::Screenshot);
            });
            QObject::connect(mainWindow, &MainWindow::quickActionRequested, &q,
                             [this](presentation::GlobalShortcutAction action) {
                                 dispatchQuickAction(action, QuickActionRouting::Default,
                                                     CaptureOrigin::GlobalShortcut);
                             });
            QObject::connect(
                mainWindow, &MainWindow::globalMouseDragRequested, &q,
                [this](presentation::settings::SettingsGlobalMouseAction action) {
                    static_cast<void>(actionGate.dispatch(
                        [this, action]() { globalMouseManager.beginButtonDrag(action); },
                        [this, action] {
                            return allowPermissions(presentation::requiredPermissions(
                                action, permissions.microphoneEnabled()));
                        }));
                });
            auto* recordDrag = new ScreenshotPinnedDragExport(mainWindow);
            QObject::connect(
                mainWindow, &MainWindow::imageDragRequested, recordDrag,
                [this, recordDrag](QObject* gesture, presentation::HistoryExportEntries entries) {
                    presentation::startHistoryImageDrag(
                        *recordDrag, std::move(entries), groupManager,
                        [window = QPointer(mainWindow)](QString error) {
                            if (error.isEmpty() || !window)
                                return;
                            adqt::widgets::AdMessage::Request message;
                            message.content =
                                QCoreApplication::translate("ScreenshotController",
                                                            "The screenshot could not be saved: %1")
                                    .arg(error);
                            adqt::widgets::AdMessageService::error(std::move(message), window);
                        },
                        [] { return QApplication::mouseButtons().testFlag(Qt::LeftButton); },
                        gesture);
                });
            QObject::connect(mainWindow, &MainWindow::screenshotHistoryEditRequested, &q,
                             [this](const QString& recordId) {
                                 static_cast<void>(actionGate.dispatch(
                                     [this, recordId]() { editHistoryRecord(recordId); }));
                             });
            QObject::connect(mainWindow, &MainWindow::screenshotHistoryPinRequested, &q,
                             [this](const QString& recordId) {
                                 static_cast<void>(actionGate.dispatch([this, recordId]() {
                                     if (ScreenshotController* controller =
                                             ensureScreenshotController()) {
                                         controller->pinHistoryRecord(recordId);
                                     }
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::screenshotHistoryStitchImagesRequested, &q,
                             [this](const QVector<storage::CaptureHistoryRecord>& records) {
                                 static_cast<void>(actionGate.dispatch([this, records] {
                                     ensureImageStitchingWindowCoordinator().present(records);
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::historyBatchExportRequested, &q,
                             [this](const presentation::HistoryBatchExportRequest& request) {
                                 static_cast<void>(actionGate.dispatch([this, request]() mutable {
                                     if (mainWindow && !historyBatchExport) {
                                         historyBatchExport = presentation::startHistoryBatchExport(
                                             mainWindow, std::move(request),
                                             pinnedImageSnapshotRequest(
                                                 ScreenshotPinnedRenderMode::SourceResolution));
                                         if (historyBatchExport)
                                             mainWindow->trackHistoryBatchExport(
                                                 *historyBatchExport);
                                     }
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::screenshotHistorySplitRequested, &q,
                             [this](const storage::CaptureHistoryRecord& record) {
                                 static_cast<void>(actionGate.dispatch([this, record] {
                                     ensureImageSplitWindowCoordinator().presentHistory(record);
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::screenshotHistoryImageEditingRequested, &q,
                             [this](const storage::CaptureHistoryRecord& record) {
                                 static_cast<void>(actionGate.dispatch([this, record] {
                                     ensureImageEditingWindowCoordinator().presentHistory(record);
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::screenshotHistoryImageCompressionRequested,
                             &q, [this](const storage::CaptureHistoryRecord& record) {
                                 static_cast<void>(actionGate.dispatch(
                                     [this, record] { imageCompression.presentHistory(record); }));
                             });
            QObject::connect(mainWindow, &MainWindow::pinnedWindowStitchImagesRequested, &q,
                             [this](const QStringList& recordIds) {
                                 static_cast<void>(actionGate.dispatch([this, recordIds] {
                                     ensureImageStitchingWindowCoordinator().presentPinnedRecords(
                                         recordIds);
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::pinnedWindowSplitRequested, &q,
                             [this](const QString& recordId) {
                                 static_cast<void>(actionGate.dispatch([this, recordId] {
                                     ensureImageSplitWindowCoordinator().presentPinnedRecord(
                                         recordId);
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::pinnedWindowImageEditingRequested, &q,
                             [this](const QString& recordId) {
                                 static_cast<void>(actionGate.dispatch([this, recordId] {
                                     ensureImageEditingWindowCoordinator().presentPinnedRecord(
                                         recordId);
                                 }));
                             });
            QObject::connect(mainWindow, &MainWindow::pinnedWindowImageCompressionRequested, &q,
                             [this](const QString& recordId) {
                                 static_cast<void>(actionGate.dispatch([this, recordId] {
                                     imageCompression.presentPinnedRecord(recordId);
                                 }));
                             });
        }
        return *mainWindow;
    }

    void ensureSettingsRuntime() {
        if (settingsRegistry == nullptr) {
            settingsRegistry = std::make_unique<presentation::settings::SettingsRegistry>(
                presentation::settings::buildBuiltInSettingsRegistry());
        }
        if (settingsBackend == nullptr) {
            settingsBackend = std::make_unique<presentation::settings::BuiltInSettingsBackend>(
                globalShortcutManager, nullptr, &globalMouseManager, &permissions);
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
            settingsBackend->setTranslationService(translationService);
#endif
        }
        if (runtimeSession == nullptr) {
            runtimeSession = std::make_unique<presentation::settings::SettingsRuntimeSession>(
                *settingsRegistry, *settingsBackend);
        }
    }

    bool allowPermissions(const presentation::AppPermissions& requirements,
                          presentation::AppPermissionService::Admission admission =
                              presentation::AppPermissionService::Admission::Fresh) {
#ifdef Q_OS_MACOS
        return permissions.allow(
            requirements,
            [this](const presentation::AppPermissions& missing) {
                ensureMainWindow().showAppPermissions(
                    presentation::appPermissionId(missing.first()));
            },
            admission);
#else
        Q_UNUSED(admission);
        Q_UNUSED(requirements);
#endif
        return true;
    }

    presentation::RadialMenuController& ensureRadialMenu() {
        if (!radialMenu) {
            radialMenu =
                std::make_unique<presentation::RadialMenuController>(globalShortcutManager);
            QObject::connect(radialMenu.get(), &presentation::RadialMenuController::gestureEnded,
                             &globalMouseManager, &presentation::GlobalMouseManager::cancelGesture);
            QObject::connect(radialMenu.get(), &presentation::RadialMenuController::actionRequested,
                             &q, [this](presentation::GlobalShortcutAction action) {
                                 dispatchQuickAction(action,
                                                     QuickActionRouting::TryActiveScreenshot);
                             });
            QObject::connect(
                radialMenu.get(), &presentation::RadialMenuController::showMainWindowRequested, &q,
                [this] { static_cast<void>(actionGate.dispatch([this] { showMainWindow(); })); });
#ifdef Q_OS_WIN
            QObject::connect(radialMenu.get(),
                             &presentation::RadialMenuController::toggleWindowAlwaysOnTopRequested,
                             &q, [this](QPoint position, WId wheelWindow) {
                                 runtime::RuntimeActivityTracker::shared().markActivity();
                                 static_cast<void>(actionGate.dispatch([position, wheelWindow] {
                                     static_cast<void>(
                                         platform::windows::toggleWindowAtPointAlwaysOnTop(
                                             position, wheelWindow,
                                             &ScreenshotPinnedWindow::toggleAlwaysOnTopForSurface));
                                 }));
                             });
#endif
        }
        return *radialMenu;
    }

    presentation::WindowGroupSwitcherController& ensureWindowGroupSwitcher() {
        if (!windowGroupSwitcher) {
            windowGroupSwitcher = std::make_unique<presentation::WindowGroupSwitcherController>(
                globalShortcutManager, groupManager);
            QObject::connect(
                windowGroupSwitcher.get(),
                &presentation::WindowGroupSwitcherController::errorOccurred, &q,
                [](const QString& message) { adqt::widgets::AdMessageService::error(message); });
        }
        return *windowGroupSwitcher;
    }

    void dispatchFloatingAction(const QString& id) {
        using Quick = presentation::GlobalShortcutAction;
        if (const auto action = presentation::auxiliaryGlobalToolAction(
                id, presentation::AuxiliaryToolSurface::FloatingToolbar)) {
            dispatchQuickAction(*action);
            return;
        }
        runtime::RuntimeActivityTracker::shared().markActivity();
        using Action = ScreenshotController::CaptureAction;
        static const QHash<QString, Action> selectionActions{
            {QStringLiteral("table-recognition"), Action::RecognizeTable},
            {QStringLiteral("barcode-recognition"), Action::RecognizeQr},
            {QStringLiteral("latex-recognition"), Action::RecognizeFormula},
            {QStringLiteral("convert-to-markdown"), Action::ConvertMarkdown},
            {QStringLiteral("convert-to-html"), Action::ConvertHtml},
        };
        const auto action = selectionActions.constFind(id);
        if (action == selectionActions.cend())
            return;
        static_cast<void>(actionGate.dispatch(
            [this, action = *action] {
                if (auto* controller = ensureScreenshotController())
                    static_cast<void>(controller->captureForAction(action));
            },
            [this] {
                return allowPermissions(
                    presentation::requiredPermissions(Quick::Screenshot, false));
            }));
    }

    void dispatchQuickAction(presentation::GlobalShortcutAction action,
                             QuickActionRouting routing = QuickActionRouting::Default,
                             CaptureOrigin origin = CaptureOrigin::Other) {
        runtime::RuntimeActivityTracker::shared().markActivity();
        static_cast<void>(actionGate.dispatch(
            [this, action, routing, origin] {
                dispatchAvailableQuickAction(action, routing, origin);
            },
            [this, action] {
                return allowPermissions(
                    presentation::requiredPermissions(action, permissions.microphoneEnabled()));
            }));
    }

    void dispatchAvailableQuickAction(presentation::GlobalShortcutAction action,
                                      QuickActionRouting routing, CaptureOrigin origin) {
        if (routing == QuickActionRouting::TryActiveScreenshot && screenshotController &&
            screenshotController->handleActiveScreenshotShortcut(action, origin))
            return;
        switch (action) {
        case presentation::GlobalShortcutAction::Screenshot:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->startCapture();
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotDelay:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->startDelayedCapture(storage::ScreenshotSettings().delaySeconds());
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotPinToScreen:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(
                    controller->captureForAction(ScreenshotController::CaptureAction::Pin, origin));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotOcr:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(controller->captureForAction(
                    ScreenshotController::CaptureAction::RecognizeText, origin));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotOcrCopy:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(controller->captureForAction(
                    ScreenshotController::CaptureAction::RecognizeTextAndCopy, origin));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotTranslation:
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->captureAndTranslateText();
            }
#endif
            break;
        case presentation::GlobalShortcutAction::ScreenshotScrolling:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(controller->captureForAction(
                    ScreenshotController::CaptureAction::StartScrolling));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotCopy:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(controller->captureForAction(
                    ScreenshotController::CaptureAction::Copy, origin));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotSave:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(
                    controller->captureForAction(ScreenshotController::CaptureAction::Save));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotQuickSave:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(controller->captureForAction(
                    ScreenshotController::CaptureAction::QuickSave, origin));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotPinWindowToScreen:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                static_cast<void>(
                    controller->captureForAction(ScreenshotController::CaptureAction::PinWindow));
            }
            break;
        case presentation::GlobalShortcutAction::ScreenshotFullScreen:
            ensureDirectCaptureController().captureCurrentMonitor();
            break;
        case presentation::GlobalShortcutAction::ScreenshotFocusedWindow:
            ensureDirectCaptureController().captureFocusedWindow();
            break;
        case presentation::GlobalShortcutAction::ScreenRecord:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->captureAndStartScreenRecording();
            }
            break;
        case presentation::GlobalShortcutAction::ScreenRecordCopy:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->startOrStopScreenRecordingAndCopy();
            }
            break;
        case presentation::GlobalShortcutAction::OpenScreenRecordingFolder:
            static_cast<void>(presentation::recording::openScreenRecordingFolder());
            break;
        case presentation::GlobalShortcutAction::OpenCaptureHistory:
            ensureMainWindow().showScreenshotHistory();
            break;
        case presentation::GlobalShortcutAction::RadialMenu:
            ensureRadialMenu().openPicker();
            break;
        case presentation::GlobalShortcutAction::GlobalCanvas:
            if (!globalCanvasController) {
                globalCanvasController = std::make_unique<presentation::GlobalCanvasController>();
                QObject::connect(globalCanvasController.get(),
                                 &presentation::GlobalCanvasController::activeChanged,
                                 &globalShortcutManager,
                                 &presentation::GlobalShortcutManager::setGlobalCanvasActive);
                QObject::connect(globalCanvasController.get(),
                                 &presentation::GlobalCanvasController::errorOccurred, &q,
                                 [](const QString& message) {
                                     adqt::widgets::AdMessageService::error(message);
                                 });
            }
            globalCanvasController->activate();
            break;
        case presentation::GlobalShortcutAction::SwitchWindowGroup:
            ensureWindowGroupSwitcher().openPicker();
            break;
        case presentation::GlobalShortcutAction::StitchSelectedImages: {
            auto backend = platform::createSelectedFileBackend();
            const auto target = backend->captureTarget();
            ensureImageStitchingWindowCoordinator().presentSelectedFiles(std::move(backend),
                                                                         target);
            break;
        }
        case presentation::GlobalShortcutAction::SplitSelectedImages: {
            auto backend = platform::createSelectedFileBackend();
            const auto target = backend->captureTarget();
            ensureImageSplitWindowCoordinator().presentSelectedFiles(std::move(backend), target);
            break;
        }
        case presentation::GlobalShortcutAction::EditSelectedImages: {
            auto backend = platform::createSelectedFileBackend();
            const auto target = backend->captureTarget();
            ensureImageEditingWindowCoordinator().presentSelectedFiles(std::move(backend), target);
            break;
        }
        case presentation::GlobalShortcutAction::CompressSelectedImages: {
            auto backend = platform::createSelectedFileBackend();
            const auto target = backend->captureTarget();
            imageCompression.presentSelectedFiles(std::move(backend), target);
            break;
        }
        case presentation::GlobalShortcutAction::OpenPinToScreenManagement:
            ensureMainWindow().showPinToScreenManagement();
            break;
        case presentation::GlobalShortcutAction::OpenSettings:
            showGeneralSettings();
            break;
        case presentation::GlobalShortcutAction::TranslateSelectedText:
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
            if (storage::ExtendedFeaturesSettings().translationPageEnabled()) {
                const auto localSelection =
                    mainWindow && !storage::ExtendedFeaturesSettings().standaloneTranslationWindow()
                        ? mainWindow->selectedTextBeforeTranslation()
                        : std::nullopt;
                ensureSelectedTextTranslationCoordinator().capture(localSelection);
            }
#endif
            break;
        case presentation::GlobalShortcutAction::ToggleWindowUnderCursorAlwaysOnTop:
#ifdef Q_OS_WIN
            static_cast<void>(platform::windows::toggleWindowUnderCursorAlwaysOnTop(
                &ScreenshotPinnedWindow::toggleAlwaysOnTopForSurface));
#endif
            break;
        case presentation::GlobalShortcutAction::PinSelectedFiles: {
            const auto target = platform::createSelectedFileBackend()->captureTarget();
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->pinSelectedFilesToScreen(target);
            }
            break;
        }
        case presentation::GlobalShortcutAction::RestoreLastClosedWindows:
            if (ScreenshotController* controller = ensureScreenshotController())
                controller->restoreLastClosedPinnedWindow();
            break;
        case presentation::GlobalShortcutAction::HideShowAllWindows:
            if (ScreenshotController* controller = ensureScreenshotController())
                controller->togglePinnedWindowsVisibility();
            break;
        case presentation::GlobalShortcutAction::PinClipboardContent:
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->pinClipboardContentToScreen();
            }
            break;
        case presentation::GlobalShortcutAction::ToggleGlobalShortcuts:
            globalShortcutManager.setGlobalShortcutsEnabled(
                !globalShortcutManager.globalShortcutsEnabled());
            break;
        case presentation::GlobalShortcutAction::ToggleGlobalMouse:
            globalMouseManager.setGlobalMouseEnabled(!globalMouseManager.globalMouseEnabled());
            break;
        case presentation::GlobalShortcutAction::ToggleDisableOnFocusedFullscreenWindow: {
            storage::GlobalShortcutSettings shortcutSettings;
            shortcutSettings.setDisableOnFocusedFullscreenWindow(
                !shortcutSettings.disableOnFocusedFullscreenWindow());
            break;
        }
        }
    }

    ScreenshotPinnedImageSnapshotRequest pinnedImageSnapshotRequest(
        ScreenshotPinnedRenderMode mode = ScreenshotPinnedRenderMode::WindowAppearance) {
        return [this, mode](const QString& id, storage::PinnedImageExportOptions options,
                            auto complete) {
            if (auto* pin = groupManager.liveWindow(id)) {
                pin->requestRenderedImageSnapshot(
                    [complete = std::move(complete)](ScreenshotPinnedImageSnapshot snapshot) {
                        complete(std::move(snapshot));
                    },
                    mode, options);
            } else {
                complete(std::nullopt);
            }
        };
    }

    bool editHistoryRecord(const QString& id) {
        const auto records = storage::ApplicationStorage::instance().captureHistory().records();
        const auto found = std::find_if(records.cbegin(), records.cend(),
                                        [&id](const auto& record) { return record.id == id; });
        if (found == records.cend())
            return false;
        if (found->contentKind == storage::CaptureHistoryContentKind::ScreenshotSession) {
            if (auto* controller = ensureScreenshotController()) {
                controller->editHistoryRecord(id);
                return true;
            }
            return false;
        }
        if (!found->result)
            return false;
        ensureImageEditingWindowCoordinator().presentHistory(*found);
        return true;
    }

    presentation::ImageEditingWindowCoordinator& ensureImageEditingWindowCoordinator() {
        if (!imageEditingWindowCoordinator) {
            presentation::ImageEditingServices services;
            services.pins = &groupManager;
            services.pin = [this](QImage image, auto completion) {
                ScreenshotClipboardContent content;
                content.image = std::move(image);
                return ensureScreenshotController()->mcpPinContent(std::move(content),
                                                                   std::move(completion));
            };
            services.providers = [this] {
                return ScreenshotPinnedRecognitionProviders{
                    ocrRecognition.get(), ensureScreenshotController()->mcpQrRecognition(),
                    apiClient()};
            };
            imageEditingWindowCoordinator =
                std::make_unique<presentation::ImageEditingWindowCoordinator>(std::move(services),
                                                                              &q);
            QObject::connect(&app, &QCoreApplication::aboutToQuit,
                             imageEditingWindowCoordinator.get(),
                             &presentation::ImageEditingWindowCoordinator::shutdown);
        }
        return *imageEditingWindowCoordinator;
    }

    presentation::ImageSplitWindowCoordinator& ensureImageSplitWindowCoordinator() {
        if (!imageSplitWindowCoordinator) {
            presentation::ImageSplitWindowServices services;
            services.requestPinnedSnapshot =
                pinnedImageSnapshotRequest(ScreenshotPinnedRenderMode::SourceResolution);
            services.stitchToPdf = [this](presentation::ImageSplitSnapshot snapshot) {
                return ensureImageStitchingWindowCoordinator().presentSplitImagesAsPdf(
                    std::move(snapshot));
            };
            imageSplitWindowCoordinator =
                std::make_unique<presentation::ImageSplitWindowCoordinator>(&q,
                                                                            std::move(services));
            QObject::connect(&app, &QCoreApplication::aboutToQuit,
                             imageSplitWindowCoordinator.get(),
                             &presentation::ImageSplitWindowCoordinator::shutdown);
        }
        return *imageSplitWindowCoordinator;
    }

    presentation::ImageStitchingWindowCoordinator& ensureImageStitchingWindowCoordinator() {
        if (!imageStitchingWindowCoordinator) {
            presentation::ImageStitchingWindowServices services;
            services.requestPinnedSnapshot = pinnedImageSnapshotRequest();
            services.openImageEditing = [this](ScreenshotExportSource source) {
                static_cast<void>(actionGate.dispatch([this, source = std::move(source)]() mutable {
                    ensureImageEditingWindowCoordinator().presentSource(std::move(source));
                }));
            };
            imageStitchingWindowCoordinator =
                std::make_unique<presentation::ImageStitchingWindowCoordinator>(
                    &q, std::move(services));
            QObject::connect(&app, &QCoreApplication::aboutToQuit,
                             imageStitchingWindowCoordinator.get(),
                             &presentation::ImageStitchingWindowCoordinator::shutdown);
        }
        return *imageStitchingWindowCoordinator;
    }

#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
    presentation::SelectedTextTranslationCoordinator& ensureSelectedTextTranslationCoordinator() {
        if (!selectedTextTranslationCoordinator) {
            selectedTextTranslationCoordinator =
                std::make_unique<presentation::SelectedTextTranslationCoordinator>(
                    storage::ApplicationStorage::instance().configuration(), apiClient());
            QObject::connect(
                selectedTextTranslationCoordinator.get(),
                &presentation::SelectedTextTranslationCoordinator::mainTranslationRequested, &q,
                [this](const QString& text) {
                    if (storage::ExtendedFeaturesSettings().translationPageEnabled()) {
                        ensureMainWindow().showTranslation(text);
                    }
                });
            QObject::connect(
                selectedTextTranslationCoordinator.get(),
                &presentation::SelectedTextTranslationCoordinator::mainTranslationCaptureStarted,
                &q, [this] { ensureMainWindow().beginSelectedTextTranslation(); });
            QObject::connect(
                selectedTextTranslationCoordinator.get(),
                &presentation::SelectedTextTranslationCoordinator::mainTranslationCaptureFinished,
                &q, [this](const QString& text) {
                    if (mainWindow) {
                        mainWindow->finishSelectedTextTranslation(text);
                    }
                });
            QObject::connect(
                selectedTextTranslationCoordinator.get(),
                &presentation::SelectedTextTranslationCoordinator::mainTranslationCaptureCancelled,
                &q, [this] {
                    if (mainWindow) {
                        mainWindow->cancelSelectedTextTranslation();
                    }
                });
            QObject::connect(&app, &QCoreApplication::aboutToQuit,
                             selectedTextTranslationCoordinator.get(),
                             &presentation::SelectedTextTranslationCoordinator::shutdown);
        }
        return *selectedTextTranslationCoordinator;
    }

#endif
    presentation::DirectCaptureController& ensureDirectCaptureController() {
        if (!directCaptureController) {
            directCaptureController = std::make_unique<presentation::DirectCaptureController>(&q);
            QObject::connect(directCaptureController.get(),
                             &presentation::DirectCaptureController::pinRequested, &q,
                             [this](const QImage& image, const QRect& bounds) {
                                 ensureScreenshotController()->pinDirectCapture(image, bounds);
                             });
            QObject::connect(directCaptureController.get(),
                             &presentation::DirectCaptureController::captureActivityChanged,
                             &floatingToolbar,
                             &presentation::FloatingToolbarController::setCaptureActive);
            QObject::connect(directCaptureController.get(),
                             &presentation::DirectCaptureController::operationFailed, &q,
                             [this](const QString& message, bool warning) {
                                 systemTray.showCaptureMessage(message, warning);
                             });
            QObject::connect(&app, &QCoreApplication::aboutToQuit, directCaptureController.get(),
                             &presentation::DirectCaptureController::shutdown);
        }
        return *directCaptureController;
    }

    void showMainWindow() {
        if (storage::ApplicationStorage::instance().directoryChanging())
            return;
        ensureMainWindow().showAndActivate();
    }

    void restorePinnedWindows() {
        static_cast<void>(actionGate.dispatch([this]() {
            if (ScreenshotController* controller = ensureScreenshotController()) {
                controller->restorePinnedWindows();
            }
        }));
    }

    void dispatchGlobalMouseEvent(const presentation::GlobalMouseDragEvent& event) {
        runtime::RuntimeActivityTracker::shared().markActivity();
        using Kind = presentation::GlobalMouseDragEvent::Kind;
        if (event.action == presentation::settings::SettingsGlobalMouseAction::RadialMenu) {
            if (event.kind == Kind::Begin && !actionsAvailable()) {
                globalMouseManager.cancelGesture(event.id);
            } else if (radialMenu || event.kind == Kind::Begin) {
                ensureRadialMenu().handleGesture(event);
            }
            return;
        }
        auto* controller = ensureScreenshotController();
        switch (event.kind) {
        case Kind::Begin:
            if (!controller->beginGlobalMouseCapture(event.action, event.id, event.position,
                                                     event.coordinateSpace)) {
                globalMouseManager.cancelGesture(event.id);
            }
            break;
        case Kind::Update:
            controller->updateGlobalMouseCapture(event.id, event.position);
            break;
        case Kind::Finish:
            controller->finishGlobalMouseCapture(event.id, event.position);
            break;
        case Kind::Cancel:
            controller->cancelGlobalMouseCapture(event.id);
            break;
        }
    }

    void showGeneralSettings() {
        ensureMainWindow().showGeneralSettings();
    }

    ApplicationController& q;
    QApplication& app;
    ApplicationRestartCoordinator restartCoordinator;
    ApplicationInputGuard* migrationInput = nullptr;
    struct DirectoryPause {
        QString sourceRoot;
        QString restoredRoot;
        QuiescenceSession resources;
    };
    std::unique_ptr<DirectoryPause> migrationPause;
    // These services outlive the disposable configuration window.
    presentation::PinnedWindowGroupManager groupManager;
    presentation::SystemTrayController systemTray;
    presentation::FloatingToolbarController floatingToolbar;
    ApplicationActionGate actionGate{[this, lifetime = QPointer<ApplicationController>(&q)] {
        return lifetime && actionsAvailable();
    }};
    presentation::GlobalShortcutManager globalShortcutManager;
    std::unique_ptr<presentation::WindowGroupSwitcherController> windowGroupSwitcher;
    presentation::AppPermissionService permissions;
#ifdef Q_OS_MACOS
    presentation::PermissionGuideController permissionGuide{permissions};
#endif
    presentation::GlobalMouseManager globalMouseManager;
    std::unique_ptr<presentation::RadialMenuController> radialMenu;
    // Settings are intentionally constructed on first window access.  The
    // tray and shortcut manager use only their compact bootstrap data.
    std::unique_ptr<presentation::settings::SettingsRegistry> settingsRegistry;
    std::unique_ptr<presentation::settings::BuiltInSettingsBackend> settingsBackend;
    std::unique_ptr<presentation::settings::SettingsRuntimeSession> runtimeSession;
    SnowShotApiClient* apiClient() const {
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
        return translationClient.get();
#else
        return nullptr;
#endif
    }
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
    std::unique_ptr<SnowShotApiClient> translationClient;
#endif
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
    translation::TranslationService* translationService = nullptr;
#endif
    std::unique_ptr<ScreenshotOcrRecognitionService> ocrRecognition;
    std::unique_ptr<ScreenshotController> screenshotController;
    std::unique_ptr<presentation::GlobalCanvasController> globalCanvasController;
    // Graph cancellation borrows direct capture even when construction unwinds before Impl's
    // destructor can run its explicit shutdown sequence. Destroy both MCP owners first.
    std::unique_ptr<presentation::DirectCaptureController> directCaptureController;
    mcp::McpRuntimeGraph mcpGraph{&q};
    std::unique_ptr<mcp::McpRuntimeLifecycle> mcpLifecycle;
    std::unique_ptr<presentation::ImageStitchingWindowCoordinator> imageStitchingWindowCoordinator;
    presentation::ImageCompressionWindowCoordinator imageCompression{
        pinnedImageSnapshotRequest(ScreenshotPinnedRenderMode::SourceResolution)};
    std::unique_ptr<presentation::ImageSplitWindowCoordinator> imageSplitWindowCoordinator;
    std::unique_ptr<presentation::ImageEditingWindowCoordinator> imageEditingWindowCoordinator;
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
    std::unique_ptr<presentation::SelectedTextTranslationCoordinator>
        selectedTextTranslationCoordinator;
#endif
    QPointer<MainWindow> mainWindow;
    QPointer<QObject> historyBatchExport;
#ifdef Q_OS_MACOS
    std::unique_ptr<platform::macos::ApplicationReopenHandler> reopenHandler;
#endif
    bool started = false;
    bool shuttingDown = false;
    DeferredStartup deferredStartup{q, [this] { return actionsAvailable(); }};
    std::unique_ptr<runtime::MemoryOptimizationController> memoryOptimization;
#ifdef Q_OS_WIN
    ShellLaunchCoordinator shellLaunches;
#endif
};

ApplicationController::ApplicationController(QApplication& application, QObject* parent)
    : QObject(parent), m_impl(std::make_unique<Impl>(*this, application)) {}

ApplicationController::~ApplicationController() = default;

void ApplicationController::start(const QStringList& initialArguments,
                                  std::function<void()> maintenance) {
    m_impl->start(initialArguments, std::move(maintenance));
}

void ApplicationController::showMainWindow() {
    m_impl->showMainWindow();
}

bool ApplicationController::acceptsLaunchRequest(const QStringList& arguments) const {
    static_cast<void>(arguments);
    return true;
}

void ApplicationController::handleLaunchRequest(const QStringList& arguments,
                                                std::function<void()> firstFileFinished) {
    ShellLaunchCoordinator::FirstFileCompletion completion(std::move(firstFileFinished));
#ifdef Q_OS_WIN
    const auto request = ShellLaunchCoordinator::parse(arguments);
    if (request.filesRequested) {
        if (!request.valid) {
            m_impl->reportSelectedFilePinFailure(tr("The selected file path is invalid"));
            return;
        }
        if (storage::ApplicationStorage::instance().directoryChanging() ||
            (m_impl->migrationInput && m_impl->migrationInput->active)) {
            m_impl->shellLaunches.retainStorage(request);
        } else {
            if (!request.fileArguments.isEmpty())
                m_impl->dispatchShellFiles(request.fileArguments, completion.take());
            if (request.foreground)
                m_impl->showMainWindow();
        }
        return;
    }
#endif
    if (storage::ApplicationStorage::instance().directoryChanging() ||
        (m_impl->migrationInput && m_impl->migrationInput->active))
        return;
    if (arguments.contains(QStringLiteral("--autostart"))) {
        return;
    }
    m_impl->showMainWindow();
}

void ApplicationController::restorePinnedWindows() {
    m_impl->restorePinnedWindows();
}
} // namespace snow_shot::app

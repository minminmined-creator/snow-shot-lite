#include "snow_shot/storage/configurationschema.h"
#include "snow_shot/storage/configurationstore.h"
#include "snow_shot/storage/floatingtoolbarsettings.h"
#include "snow_shot/storage/radialmenusettings.h"
#include "snow_shot/storage/settingsadapters.h"
#include "snow_shot/storage/exporttasks.h"
#include "snow_shot/storage/settingsadapters.h"
#include "snow_shot/app/edition.h"
#include "snow_shot/shortcuts/shortcutbinding.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <utility>

namespace {
using snow_shot::storage::ConfigurationSchema;
using snow_shot::storage::ConfigurationSchemaEntry;

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

QString outputDirectory(QStandardPaths::StandardLocation location) {
    const QString directory = QStandardPaths::writableLocation(location);
    return directory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                               : directory;
}

QJsonArray metadata() {
    constexpr const char* kinds[] = {"Boolean",    "Integer",      "String",
                                     "StringList", "ShortcutList", "Structured"};
    QJsonArray result;
    for (const auto& entry : ConfigurationSchema::entries()) {
        QJsonArray allowed;
        for (const auto& item : entry.allowedStringValues)
            allowed.append(item);
        QJsonValue range;
        if (entry.integerRange)
            range = QJsonArray{entry.integerRange->minimum, entry.integerRange->maximum,
                               entry.integerRange->step};
        QJsonValue value = entry.defaultValue;
        // The reference captures all actual factory results. Only these two
        // environment-dependent values use markers; they are checked separately.
        if (entry.key == QStringLiteral("screen_recording/video_save_directory"))
            value = QStringLiteral("$movies-directory");
        else if (entry.key == QStringLiteral("screenshot/image_save_directory"))
            value = QStringLiteral("$pictures-directory");
        result.append(QJsonObject{
            {QStringLiteral("key"), entry.key},
            {QStringLiteral("defaultValue"), value},
            {QStringLiteral("defaultJsonType"), static_cast<int>(entry.defaultValue.type())},
            {QStringLiteral("defaultStringIsNull"),
             entry.defaultValue.isString() && entry.defaultValue.toString().isNull()},
            {QStringLiteral("valueKind"),
             QString::fromLatin1(kinds[static_cast<int>(entry.valueKind)])},
            {QStringLiteral("integerRange"), range},
            {QStringLiteral("allowedStringValues"), allowed},
            {QStringLiteral("maximumListItems"), entry.maximumListItems},
        });
    }
    return result;
}

const QStringList& historyViewModeKeys() {
    static const QStringList keys{QStringLiteral("interface/screenshot_history_view_mode"),
                                  QStringLiteral("interface/pinned_window_management_view_mode")};
    return keys;
}

void publicMetadataMatchesOriginal(const QJsonArray& metadata,
                                   [[maybe_unused]] bool exportTasksOnly = false) {
#ifdef Q_OS_MACOS
    require(
        !ConfigurationSchema::defaultValue(QStringLiteral("system/auto_start_at_boot")).toBool(),
        "macOS login registration defaults off in both editions");
#else
    require(ConfigurationSchema::defaultValue(QStringLiteral("system/auto_start_at_boot")).toBool(),
            "other platforms retain the enabled startup default");
#endif

#ifdef Q_OS_WIN
    const auto includeEntry = [exportTasksOnly](QStringView key) {
        return !exportTasksOnly || key.startsWith(u"export_tasks/");
    };
    QJsonArray actual;
    for (const auto& entry : metadata) {
        const auto key = entry.toObject().value(QStringLiteral("key")).toString();
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
        if (key == snow_shot::storage::TranslationPageSettings::textFontSizeKey) {
            continue;
        }
#endif
        if (includeEntry(key) && !historyViewModeKeys().contains(key) &&
            !key.startsWith(u"silent_execution/"))
            actual.append(entry);
    }
    QFile file(QString::fromUtf8(SNOW_SCHEMA_BASELINE_JSON));
    require(file.open(QIODevice::ReadOnly), "the original schema metadata fixture must open");
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    require(error.error == QJsonParseError::NoError && document.isObject(),
            "the original schema metadata fixture must be valid JSON");
    const auto fixture = document.object();
    require(fixture.value(QStringLiteral("originalSourceSha256")).toString() ==
                QStringLiteral("8ceb23d8125a6c950b33f3a486629fdcb5844939b2f1f1bdff5376ac77c1ca8f"),
            "the reference must come from the frozen original initializer");
    require(fixture.value(QStringLiteral("edition")).toString() ==
                (snow_shot::app::edition::isMini ? QStringLiteral("mini") : QStringLiteral("full")),
            "the reference must match the linked storage edition");
    QJsonArray expected;
    for (const auto& entry : fixture.value(QStringLiteral("entries")).toArray()) {
        if (includeEntry(entry.toObject().value(QStringLiteral("key")).toString()))
            expected.append(entry);
    }
    if (actual.size() != expected.size()) {
        std::cerr << "schema entries: actual=" << actual.size() << " expected=" << expected.size()
                  << '\n';
        const auto keys = [](const QJsonArray& entries) {
            QSet<QString> result;
            for (const auto& entry : entries)
                result.insert(entry.toObject().value(QStringLiteral("key")).toString());
            return result;
        };
        const auto actualKeys = keys(actual);
        const auto expectedKeys = keys(expected);
        for (const auto& key : actualKeys - expectedKeys)
            std::cerr << "missing fixture key: " << key.toStdString() << '\n';
        for (const auto& key : expectedKeys - actualKeys)
            std::cerr << "unexpected fixture key: " << key.toStdString() << '\n';
    }
    require(actual.size() == expected.size(), "schema entry counts must match the original");
    for (qsizetype i = 0; i < expected.size(); ++i) {
        if (actual.at(i) != expected.at(i)) {
            std::cerr
                << "schema metadata changed at entry " << i << ": "
                << actual.at(i).toObject().value(QStringLiteral("key")).toString().toStdString()
                << "\nactual: " << QJsonDocument(actual.at(i).toObject()).toJson().constData()
                << "expected: " << QJsonDocument(expected.at(i).toObject()).toJson().constData();
            std::exit(1);
        }
    }
#else
    // The frozen field-by-field references are native Windows Full/Mini runs.
    // Other hosts still exercise the common contracts and native defaults below.
    require(metadata.size() == ConfigurationSchema::entries().size(),
            "every native entry must expose complete metadata");
#endif
}

void historyViewModesAreValidatedAndPersisted() {
    using snow_shot::storage::ConfigurationStore;
    const auto& keys = historyViewModeKeys();
    const auto list = QStringLiteral("list");
    const auto grid = QStringLiteral("grid");
    for (const auto& key : keys) {
        require(ConfigurationSchema::defaultValue(key) == list &&
                    ConfigurationSchema::normalize(key, list).valid &&
                    ConfigurationSchema::normalize(key, grid).valid &&
                    !ConfigurationSchema::normalize(key, QStringLiteral("unknown")).valid &&
                    !ConfigurationSchema::normalize(key, 1).valid,
                "view settings default to List and accept only supported view names");
    }
    QTemporaryDir directory;
    require(directory.isValid(), "view settings require an isolated configuration directory");
    const QString file = directory.filePath(QStringLiteral("settings.json"));
    ConfigurationStore store(file, true, true);
    require(store.setValue(keys[0], grid) && store.flushNow().success,
            "save the screenshot grid preference");
    ConfigurationStore reopened(file, true, false);
    require(reopened.value(keys[0]) == grid && reopened.value(keys[1]) == list,
            "a saved screenshot view is restored independently of the pinned view");
}

#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
void translationTextSizeIsValidatedAndPersisted() {
    using snow_shot::storage::ConfigurationStore;
    using snow_shot::storage::TranslationPageSettings;
    const auto& key = TranslationPageSettings::textFontSizeKey;
    require(ConfigurationSchema::defaultValue(key) == 0 &&
                ConfigurationSchema::normalize(key, 0).valid &&
                !ConfigurationSchema::normalize(key, 11).valid &&
                ConfigurationSchema::normalize(key, 12).valid &&
                ConfigurationSchema::normalize(key, 48).valid &&
                !ConfigurationSchema::normalize(key, 49).valid,
            "translation size supports theme sizing and bounded logical pixels");
    QTemporaryDir directory;
    require(directory.isValid(), "translation size requires isolated storage");
    const QString file = directory.filePath(QStringLiteral("settings.json"));
    {
        ConfigurationStore store(file, true, true);
        require(store.value(key) == 0 && store.setValue(key, 26) && store.flushNow().success,
                "persist the chosen translation size");
    }
    ConfigurationStore reopened(file, true, false);
    require(reopened.value(key) == 26, "restore the chosen size from disk");
}
#endif

void entryReferencesAndCopiesRemainIndependent() {
    const auto& entries = ConfigurationSchema::entries();
    require(!entries.isEmpty(), "the schema must contain entries");
    const auto* storage = entries.constData();
    QSet<QString> keys;
    bool checkedAllowedValues = false;
    bool checkedObject = false;
    bool checkedArray = false;
    for (const auto& entry : entries) {
        require(!entry.key.isEmpty() && !keys.contains(entry.key),
                "schema keys must remain nonempty and unique");
        keys.insert(entry.key);
        require(ConfigurationSchema::entry(entry.key) == &entry &&
                    ConfigurationSchema::contains(entry.key) &&
                    ConfigurationSchema::defaultValue(entry.key) == entry.defaultValue,
                "indexed lookups must return the canonical entry and default");
        ConfigurationSchemaEntry copy = entry;
        copy.key[0] = QChar(u'#');
        require(copy.key != entry.key && ConfigurationSchema::entry(entry.key) == &entry,
                "copied keys must detach from immutable schema text");
        if (!entry.allowedStringValues.isEmpty() && !entry.allowedStringValues.front().isEmpty()) {
            copy.allowedStringValues[0][0] =
                entry.allowedStringValues.front().front() == QChar(u'#') ? QChar(u'?')
                                                                         : QChar(u'#');
            require(copy.allowedStringValues != entry.allowedStringValues,
                    "copied allowed values must detach from immutable schema text");
            checkedAllowedValues = true;
        }
        if (entry.defaultValue.isObject()) {
            auto object = copy.defaultValue.toObject();
            object.insert(QStringLiteral("schema-test-copy"), true);
            copy.defaultValue = object;
            require(copy.defaultValue != entry.defaultValue,
                    "copied JSON object defaults must remain independent");
            checkedObject = true;
        } else if (entry.defaultValue.isArray()) {
            auto array = copy.defaultValue.toArray();
            array.append(QStringLiteral("schema-test-copy"));
            copy.defaultValue = array;
            require(copy.defaultValue != entry.defaultValue,
                    "copied JSON array defaults must remain independent");
            checkedArray = true;
        }
    }
    auto detachedEntries = entries;
    detachedEntries[0].key = QStringLiteral("schema-test-replacement");
    require(entries.constData() == storage && &ConfigurationSchema::entries() == &entries &&
                ConfigurationSchema::entry(entries.front().key) == &entries.front(),
            "lookups and detached vector copies must preserve canonical entry addresses");
    require(checkedAllowedValues && checkedObject && checkedArray,
            "copy independence must cover option strings and structured defaults");
}

void nativeDefaultsRemainIntact(const QString& movies, const QString& pictures) {
    require(ConfigurationSchema::defaultValue(
                QStringLiteral("screen_recording/video_save_directory")) == movies &&
                ConfigurationSchema::defaultValue(
                    QStringLiteral("screenshot/image_save_directory")) == pictures,
            "directory factories must preserve eager native defaults before application/test-mode "
            "changes");
    require(
        ConfigurationSchema::defaultValue(QStringLiteral("text_recognition/resident_process")) ==
                QJsonValue(!snow_shot::app::edition::isMini) &&
            ConfigurationSchema::defaultValue(
                QStringLiteral("pin_to_screen/automatic_text_recognition")) ==
                QJsonValue(!snow_shot::app::edition::isMini),
        "edition-specific default booleans must remain intact");
#ifdef Q_OS_MACOS
    require(ConfigurationSchema::defaultValue(QStringLiteral("updates/mode")) ==
                    QStringLiteral("next_launch") &&
                ConfigurationSchema::defaultValue(QStringLiteral(
                    "screenshot_ui/selection_display_unit")) == QStringLiteral("logical_pixels"),
            "native macOS update and coordinate defaults must remain intact");
    for (const auto& binding : {std::pair{"global_shortcuts/screenshot", 18u},
                                std::pair{"global_shortcuts/screenshot_copy", 19u},
                                std::pair{"global_shortcuts/pin_clipboard_content", 20u},
                                std::pair{"global_shortcuts/restore_last_closed_windows", 20u}}) {
        const auto values = snow_shot::shortcuts::shortcutBindingsFromJson(
            ConfigurationSchema::defaultValue(QString::fromLatin1(binding.first)), true);
        require(values.size() == 1 &&
                    values.front().physicalKeys.value(
                        snow_shot::shortcuts::ShortcutPlatform::MacOS) == binding.second,
                "macOS physical shortcut bindings must remain attached to their defaults");
    }
#endif
}

void sharedPreferenceSchemaDefaults() {
    using namespace snow_shot::storage;
    const auto mouseRateKey = QStringLiteral("screen_recording/mouse_effects_frame_rate");
    for (const int rate : {30, 60, 120}) {
        require(ConfigurationSchema::normalize(mouseRateKey, rate).valid,
                "the mouse effects range includes both endpoints");
    }
    for (const double rate : {29.0, 60.5, 121.0}) {
        require(!ConfigurationSchema::normalize(mouseRateKey, rate).valid,
                "the mouse effects preference rejects fractional and out of range values");
    }
    for (const auto& key : {QStringLiteral("screenshot_shortcuts/add_screenshot_region"),
                            QStringLiteral("screenshot_shortcuts/subtract_screenshot_region"),
                            QStringLiteral("screenshot_shortcuts/image_editing")}) {
        const auto* entry = ConfigurationSchema::entry(key);
        require(entry && entry->valueKind == ConfigurationValueKind::ShortcutList &&
                    entry->maximumListItems == 2 && entry->defaultValue == QJsonArray{},
                "these capture actions default to unbound shortcuts");
    }
    const QString gridGuideKey = QStringLiteral("screenshot_ui/selection_grid_guide_line_color");
    require(ConfigurationSchema::defaultValue(gridGuideKey) == QStringLiteral("#4096FF00"),
            "the transparent grid default applies in both editions");
}

void boundStylesMigrateOnceAndSurviveRestart() {
    using namespace snow_shot::storage;
    QTemporaryDir directory;
    require(directory.isValid(), "create temporary style settings");
    const auto path = directory.filePath(QStringLiteral("snow-shot.json"));
    const auto textKey = QStringLiteral("drawing/text_style");
    const auto arrowKey = QStringLiteral("drawing/arrow_style");
    const auto serial = QStringLiteral("drawing/serial_number_text_style");
    const auto bubble = QStringLiteral("drawing/speech_bubble_text_style");
    const auto shape = QStringLiteral("drawing/shape_text_style");
    const auto label = QStringLiteral("drawing/arrow_text_style");
    const auto boundArrow = QStringLiteral("drawing/serial_number_arrow_style");
    const QJsonObject text{{QStringLiteral("font_size"), 29},
                           {QStringLiteral("horizontal_align"), 2},
                           {QStringLiteral("vertical_align"), 2},
                           {QStringLiteral("bold"), true}};
    const QJsonObject arrow{{QStringLiteral("stroke_width"), 7}, {QStringLiteral("arrow_type"), 1}};
    const QJsonObject priorShape{{QStringLiteral("font_size"), 17}};
    auto centered = text;
    centered.remove(QStringLiteral("horizontal_align"));
    centered.remove(QStringLiteral("vertical_align"));
    // Exercise opening an actual previous-version preferences file as well as importing it.
    const auto legacyPath = directory.filePath(QStringLiteral("legacy.json"));
    {
        QFile file(legacyPath);
        const QJsonObject document{
            {QStringLiteral("storage"), QJsonObject{{QStringLiteral("schema_version"), 12}}},
            {QStringLiteral("drawing"), QJsonObject{{QStringLiteral("text_style"), text},
                                                    {QStringLiteral("arrow_style"), arrow}}}};
        require(file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(document).toJson()) > 0,
                "write previous-version preferences");
    }
    {
        ConfigurationStore legacy(legacyPath, true, true);
        require(legacy.value(shape) == text && legacy.value(serial) == text &&
                    legacy.value(boundArrow) == arrow && legacy.value(bubble) == centered &&
                    legacy.value(label) == centered && legacy.flushNow().success,
                "opening existing settings seeds all five profiles from saved standalone styles");
    }
    require(ConfigurationStore(legacyPath, true, false).value(shape) == text,
            "the migrated preferences remain after a second launch");
    ConfigurationStore store(path, true, true);
    require(store.applySnapshot({{textKey, text}, {arrowKey, arrow}, {shape, priorShape}}, 12),
            "import the previous schema with custom standalone styles");
    require(store.value(serial) == text && store.value(shape) == priorShape &&
                store.value(label) == centered && store.value(bubble) == centered &&
                store.value(boundArrow) == arrow,
            "migration seeds missing styles, centers the two inside labels and retains existing "
            "settings");
    require(store.setValue(textKey, QJsonObject{}) && store.setValue(arrowKey, QJsonObject{}) &&
                store.setValue(label, priorShape) && store.flushNow().success,
            "persist independent edits before reopening");
    const ConfigurationStore reopened(path, true, false);
    require(reopened.value(textKey).toObject().isEmpty() &&
                reopened.value(arrowKey).toObject().isEmpty() &&
                reopened.value(label) == priorShape && reopened.value(serial) == text &&
                reopened.value(bubble) == centered && reopened.value(boundArrow) == arrow,
            "a restart preserves the migrated profiles independently of later edits");
}

void desktopToolLayouts() {
    using namespace snow_shot::storage;
    using snow_shot::app::edition::textTranslation;
    const auto& wheelIds = radialMenuToolIds();
    const auto floatingIds = floatingToolbarItemIds();
    const auto alwaysOnTop =
        QStringLiteral("global_shortcuts/toggle_window_under_cursor_always_on_top");
    const auto wheelTrigger = QStringLiteral("global_shortcuts/radial_menu");
    const auto openSettings = QStringLiteral("global_shortcuts/open_settings");
    const auto translation = QStringLiteral("global_shortcuts/translate_selected_text");
    const auto shortcutWithoutBinding = QStringLiteral("global_shortcuts/screenshot_quick_save");
    require(wheelIds.contains(shortcutWithoutBinding) &&
                floatingIds.contains(shortcutWithoutBinding) && !wheelIds.contains(wheelTrigger) &&
                !floatingIds.contains(wheelTrigger) && !wheelIds.contains(openSettings) &&
                !floatingIds.contains(openSettings),
            "current shortcut actions are assignable independently of bindings");
    require(wheelIds.contains(translation) == textTranslation &&
                floatingIds.contains(translation) == textTranslation,
            "the tool inventories reflect the linked edition");
    require(!floatingIds.contains(alwaysOnTop) && !floatingIds.contains(radialMenuMainWindowId()),
            "the desktop toolbar excludes wheel-specific tools");
#ifdef Q_OS_WIN
    require(wheelIds.contains(alwaysOnTop) &&
                !radialMenuLayoutToJson(defaultRadialMenuLayout()).contains(alwaysOnTop),
            "Windows Always on Top is assignable and hidden by default");
#else
    require(!wheelIds.contains(alwaysOnTop), "only Windows offers Always on Top");
#endif
    for (const auto& legacy :
         {QStringLiteral("latex-recognition"), QStringLiteral("barcode-recognition"),
          QStringLiteral("table-recognition"), QStringLiteral("convert-to-markdown"),
          QStringLiteral("convert-to-html")}) {
        require(floatingIds.contains(legacy) == snow_shot::app::editionActionToolAvailable(legacy),
                "each existing toolbar-only action keeps its edition support");
    }

    const auto key = radialMenuLayoutKey();
    const auto defaults = ConfigurationSchema::defaultValue(key).toArray();
    require(defaults.size() == 16 &&
                defaults.at(0) == QStringLiteral("global_shortcuts/screenshot") &&
                defaults.at(8) == radialMenuMainWindowId() && defaults.at(9).isNull(),
            "the wheel persists stable slots and explicit gaps");
    QJsonArray badLayout{shortcutWithoutBinding,
                         QJsonValue(),
                         shortcutWithoutBinding,
                         wheelTrigger,
                         42,
                         QStringLiteral("unknown-tool"),
                         radialMenuMainWindowId()};
    const auto normalized = ConfigurationSchema::normalize(key, badLayout);
    const auto repaired = normalized.value.toArray();
    require(normalized.valid && repaired.size() == 16 && repaired.at(0) == shortcutWithoutBinding &&
                repaired.at(1).isNull() && repaired.at(2).isNull() && repaired.at(3).isNull() &&
                repaired.at(4).isNull() && repaired.at(5).isNull() &&
                repaired.at(6) == radialMenuMainWindowId() && repaired.at(15).isNull(),
            "malformed and duplicate assignments clear in place");
    const auto empty = ConfigurationSchema::normalize(key, QJsonArray{});
    require(empty.valid && empty.value.toArray().size() == 16 &&
                empty.value.toArray().at(0).isNull() && empty.value.toArray().at(8).isNull() &&
                !ConfigurationSchema::normalize(key, QJsonObject{}).valid,
            "an empty wheel is stored distinctly from a missing or invalid setting");

    const auto floatingKey = QStringLiteral("floating_toolbar/layout");
    const QJsonArray legacyPositions{
        QJsonArray{QStringLiteral("pin-to-screen"), QStringLiteral("screenshot-delay")},
        QJsonArray{QStringLiteral("text-recognition")}};
    const QJsonArray legacyHidden{
        QStringLiteral("record-screen"),        QStringLiteral("screenshot"),
        QStringLiteral("scrolling-screenshot"), QStringLiteral("text-translation"),
        QStringLiteral("latex-recognition"),    QStringLiteral("barcode-recognition"),
        QStringLiteral("table-recognition")};
    const auto toolbar = ConfigurationSchema::normalize(
        floatingKey, QJsonObject{{QStringLiteral("positions"), legacyPositions},
                                 {QStringLiteral("hidden"), legacyHidden}});
    const auto toolbarLayout = toolbar.value.toObject();
    const auto hidden = toolbarLayout.value(QStringLiteral("hidden")).toArray();
    require(toolbar.valid && toolbarLayout.value(QStringLiteral("positions")) == legacyPositions &&
                hidden.at(0) == QStringLiteral("record-screen") &&
                hidden.at(1) == QStringLiteral("screenshot") &&
                hidden.contains(shortcutWithoutBinding),
            "older toolbar groups and hidden order survive expansion");
    const QJsonArray group{QStringLiteral("pin-to-screen"), shortcutWithoutBinding};
    const auto allVisible =
        QJsonObject{{QStringLiteral("positions"), QJsonArray{QJsonValue(group)}},
                    {QStringLiteral("hidden"), QJsonArray{}}};
    const auto customized =
        ConfigurationSchema::normalize(floatingKey, allVisible).value.toObject();
    require(
        customized.value(QStringLiteral("positions")).toArray().at(0) ==
                allVisible.value(QStringLiteral("positions")).toArray().at(0) &&
            !customized.value(QStringLiteral("hidden")).toArray().contains(shortcutWithoutBinding),
        "a newly assigned toolbar tool can stay visible in a saved group");
}

} // namespace

int main(int argc, char** argv) {
    const QString movies = outputDirectory(QStandardPaths::MoviesLocation);
    const QString pictures = outputDirectory(QStandardPaths::PicturesLocation);
    QCoreApplication application(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    const auto before = metadata();
#ifdef Q_OS_WIN
    if (application.arguments().contains(QStringLiteral("--export-tasks-only"))) {
        publicMetadataMatchesOriginal(before, true);
        return 0;
    }
#endif
    publicMetadataMatchesOriginal(before);
    historyViewModesAreValidatedAndPersisted();
#if SNOW_SHOT_ENABLE_TEXT_TRANSLATION
    translationTextSizeIsValidatedAndPersisted();
#endif
    nativeDefaultsRemainIntact(movies, pictures);
    entryReferencesAndCopiesRemainIndependent();
    desktopToolLayouts();
    sharedPreferenceSchemaDefaults();
    boundStylesMigrateOnceAndSurviveRestart();
    require(metadata() == before, "copy mutation must not change any public schema field");
    return 0;
}

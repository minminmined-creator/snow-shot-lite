// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "snow_shot/presentation/screenshotexportartifact.h"
#include "snow_shot/storage/exporttasks.h"

#include <QDateTime>

#include <functional>
#include <memory>
#include <optional>

struct ScreenshotFileExportOptions {
    ScreenshotImageFileFormat format = ScreenshotImageFileFormat::Png;
    ScreenshotImageEncodingOptions encoding;
    ScreenshotPdfOptions pdf;
    QString filenameFormat;
};

// A completed encoding. Temporary exports retain their directory through every reader.
struct ScreenshotEncodedExport {
    QString path;
    ScreenshotImageFileFormat format = ScreenshotImageFileFormat::Png;
    QByteArray sha256{};
    qint64 byteCount = -1;
    std::shared_ptr<void> lifetime{};
    std::shared_ptr<QFile> reader{};
    QByteArray bytes{};

    [[nodiscard]] bool available() const {
        return !path.isEmpty() || !bytes.isEmpty();
    }
    static ScreenshotEncodedExport fromSave(const ScreenshotImageFileSaveResult& result,
                                            ScreenshotImageFileFormat format) {
        return {result.path, format,       result.encodedSha256, result.encodedByteCount,
                {},          result.reader};
    }
    static ScreenshotEncodedExport fromSave(const ScreenshotExportTaskResult& result,
                                            ScreenshotImageFileFormat format) {
        return {result.savedPath,        format, result.encodedSha256,
                result.encodedByteCount, {},     result.reader};
    }
    static ScreenshotEncodedExport fromClipboard(const ScreenshotExportClipboardResult& result,
                                                 ScreenshotImageFileFormat format, bool reusePng) {
        return {result.payload.filePath(),
                format,
                result.fileSha256,
                result.fileByteCount,
                {},
                {},
                reusePng && result.payload.filePath().isEmpty() ? result.payload.pngBytes()
                                                                : QByteArray{}};
    }
};

[[nodiscard]] ScreenshotFileExportOptions currentScreenshotFileExportOptions();

// Freeze preferences before an asynchronous primary action. The caller supplies only a
// confirmed result. No destination invoked here is a user-command entry point.
struct ScreenshotExportTasks {
    using Artifact = std::shared_ptr<ScreenshotExportArtifact>;
    using Trigger = snow_shot::storage::ExportTrigger;
    using Task = snow_shot::storage::ExportTask;

    static ScreenshotExportTasks
    capture(Trigger trigger, snow_shot::storage::ExportTasks excluded = {},
            snow_shot::storage::ScreenshotType type = snow_shot::storage::ScreenshotType::All);
    void deferClipboardPublication();
    void run(QObject* owner, Artifact image, ScreenshotEncodedExport file = {},
             QImage submittedPrint = {}) const;
    snow_shot::storage::ExportTasks selected;
    Trigger trigger{};
    ScreenshotFileExportOptions options;
    QString directory;
    QDateTime requestedAt;
    snow_shot::storage::ScreenshotExportContext exportContext;
    bool clipboardFile = false;
    ScreenshotClipboardService::PublicationId clipboardPublication = 0;
    Artifact pinSource;
    std::function<void(Artifact)> pin;
    std::function<void(QString)> reportError;
};

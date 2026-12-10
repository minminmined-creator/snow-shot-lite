#ifndef SNOW_SHOT_PRESENTATION_SCREENSHOTRECOGNITIONMODEL_H
#define SNOW_SHOT_PRESENTATION_SCREENSHOTRECOGNITIONMODEL_H

#include "snow_shot/network/snowshotapiclient.h"

#include <QStringView>

// The official recognition service no longer exists. These identities survive only so
// persisted selections and cached entries can be recognized and cleared; nothing ever
// offers them as a usable model again.
[[nodiscard]] inline QString screenshotDedicatedRecognitionModelId() {
    return QStringLiteral("dedicated");
}

[[nodiscard]] inline QString screenshotDefaultVisionRecognitionModelId() {
    return QStringLiteral("snow-shot:vision");
}

[[nodiscard]] inline bool screenshotRemovedRecognitionModelId(QStringView id) {
    return id == screenshotDedicatedRecognitionModelId() ||
           id == screenshotDefaultVisionRecognitionModelId();
}

struct ScreenshotRecognitionModelState {
    QString selection;
    QVector<SnowShotChatModel> models;
    bool loading = false;
    QString error;
    QString effectiveModel;

    [[nodiscard]] bool operator==(const ScreenshotRecognitionModelState&) const = default;
};

#endif // SNOW_SHOT_PRESENTATION_SCREENSHOTRECOGNITIONMODEL_H

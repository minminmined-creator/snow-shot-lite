#ifndef SNOW_SHOT_APP_OPERATIONADMISSION_H
#define SNOW_SHOT_APP_OPERATIONADMISSION_H

#include <cstdint>

namespace snow_shot::app {
enum class ApplicationOperation { Restart, Relocation, Trim };
enum class OperationBlocker : std::uint32_t {
    None = 0,
    Suspended = 1u << 0,
    Storage = 1u << 1,
    Capture = 1u << 2,
    DirectCapture = 1u << 3,
    Editors = 1u << 4,
    Ocr = 1u << 5,
    Mcp = 1u << 6,
    Diagnostics = 1u << 7,
    Export = 1u << 8,
    Interaction = 1u << 9,
    Administrator = 1u << 10
};
struct OperationFacts {
    bool suspended = false;
    bool storageChanging = false;
    bool captureBusy = false;
    bool captureInteracting = false;
    bool directCaptureBusy = false;
    bool unsavedEditors = false;
    bool ocrBusy = false;
    bool mcpBusy = false;
    bool diagnosticsBusy = false;
    bool exports = false;
    bool pinOrToolbarInteraction = false;
    bool foreground = false;
    bool administratorPending = false;
};
struct OperationAdmission {
    std::uint32_t blockers = 0;
    [[nodiscard]] bool allowed() const {
        return blockers == 0;
    }
    [[nodiscard]] bool contains(OperationBlocker blocker) const {
        return (blockers & static_cast<std::uint32_t>(blocker)) != 0;
    }
};
// Inspection is a snapshot, never a reservation. Flush/checkpoint and final rechecks belong to
// the transaction owner. Different operations deliberately protect different resource sets.
[[nodiscard]] inline OperationAdmission inspectOperation(ApplicationOperation operation,
                                                         const OperationFacts& facts) {
    OperationAdmission result;
    const auto block = [&](bool condition, OperationBlocker reason) {
        if (condition)
            result.blockers |= static_cast<std::uint32_t>(reason);
    };
    const bool restartOrRelocation =
        operation == ApplicationOperation::Restart || operation == ApplicationOperation::Relocation;
    const bool trim = operation == ApplicationOperation::Trim;
    const bool relocation = operation == ApplicationOperation::Relocation;
    block((restartOrRelocation || trim) && facts.suspended, OperationBlocker::Suspended);
    block((restartOrRelocation || trim) && facts.storageChanging, OperationBlocker::Storage);
    block(trim ? facts.captureInteracting : facts.captureBusy, OperationBlocker::Capture);
    block(facts.directCaptureBusy, OperationBlocker::DirectCapture);
    block(restartOrRelocation && facts.unsavedEditors, OperationBlocker::Editors);
    block((relocation || trim) && facts.ocrBusy, OperationBlocker::Ocr);
    block((relocation || trim) && facts.mcpBusy, OperationBlocker::Mcp);
    block((relocation || trim) && facts.diagnosticsBusy, OperationBlocker::Diagnostics);
    block(relocation && facts.exports, OperationBlocker::Export);
    block((trim && facts.pinOrToolbarInteraction) || (trim && facts.foreground),
          OperationBlocker::Interaction);
    block(restartOrRelocation && facts.administratorPending, OperationBlocker::Administrator);
    return result;
}
} // namespace snow_shot::app
#endif

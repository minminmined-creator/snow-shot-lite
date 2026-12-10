// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>

#include <functional>
#include <utility>

namespace snow_shot::app {

// GUI-thread owner of accepted launch intent while storage holds admission. Inspection does not
// reserve capacity: accepted paths preserve invocation order, including repeats.
class ShellLaunchCoordinator final {
  public:
    struct Request {
        bool filesRequested = false;
        bool valid = true;
        bool autostart = false;
        bool foreground = false;
        QStringList paths;
        QStringList fileArguments;
        QStringList unsupportedPaths;
    };
    struct Intent {
        QStringList paths;
        QStringList fileArguments;
        bool foreground = false;

        // An empty intent is not a launch.
        [[nodiscard]] QStringList replayArguments() const;
    };

    [[nodiscard]] static Request parse(const QStringList& arguments);
    void retainStorage(const Request& request);
    // Taking transfers ownership before replay, so reentrant input belongs to the next batch.
    [[nodiscard]] Intent takeStorage();

    // The startup continuation is transferred only when a real file presentation owns it.
    // Invalid, unsupported and deferred launches settle it on return, leaving DeferredStartup
    // to observe current suspension before running background work. Completion must not throw.
    class FirstFileCompletion final {
      public:
        explicit FirstFileCompletion(std::function<void()> completion)
            : m_completion(std::move(completion)) {}
        FirstFileCompletion(const FirstFileCompletion&) = delete;
        FirstFileCompletion& operator=(const FirstFileCompletion&) = delete;
        ~FirstFileCompletion() {
            if (m_completion)
                m_completion();
        }
        [[nodiscard]] std::function<void()> take() {
            return std::exchange(m_completion, {});
        }

      private:
        std::function<void()> m_completion;
    };

  private:
    Intent m_storage;
};

} // namespace snow_shot::app

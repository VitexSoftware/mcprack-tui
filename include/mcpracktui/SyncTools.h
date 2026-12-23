#pragma once

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

#include <sys/types.h>

// The installed mcprack-sync-* tools, without any Turbo Vision dependency.
namespace mcpracktui {

struct SyncTool {
    std::string name;              // "cline" for mcprack-sync-cline
    std::string path;              // absolute
    std::string label;             // for the menu
    std::vector<std::string> args; // what runs the synchronisation
};

// Executables mcprack-sync-<name> in the absolute directories of `pathVariable`;
// the first one of a name wins, as in a shell. Nothing is run.
std::vector<SyncTool> findSyncTools(const std::string &pathVariable);

// Menu labels with a unique ASCII hot letter marked as ~x~ where possible.
std::vector<std::string> withHotKeys(const std::vector<std::string> &labels);

// One run of a tool: its own session, stdin /dev/null, stdout and stderr read
// through a pipe without blocking.
class SyncProcess {
public:
    struct Environment {
        std::string url;
        std::string token;
        bool allowInsecure = false;
    };

    SyncProcess() = default;
    ~SyncProcess(); // stops a running tool
    SyncProcess(const SyncProcess &) = delete;
    SyncProcess &operator=(const SyncProcess &) = delete;

    // Empty = started.
    std::string start(const SyncTool &tool, const Environment &environment);
    // Reads what has arrived; true when there is something new to show.
    bool poll();
    // SIGTERM now, SIGKILL after 3 seconds.
    void stop();

    bool running() const { return pid_ > 0; }
    // Valid after the end: the exit code, or 128 + signal.
    int exitCode() const { return exitCode_; }
    // The end of the output with the token replaced by ***.
    std::string output() const;
    bool truncated() const { return truncated_; }

private:
    bool drain();

    pid_t pid_ = -1;
    int fd_ = -1;
    int exitCode_ = -1;
    bool truncated_ = false;
    bool stopping_ = false;
    std::chrono::steady_clock::time_point stopped_;
    std::string token_;
    std::string output_;
};

} // namespace mcpracktui

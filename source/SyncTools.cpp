#include "mcpracktui/SyncTools.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <thread>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace mcpracktui {

namespace fs = std::filesystem;

namespace {

constexpr char kPrefix[] = "mcprack-sync-";
constexpr std::size_t kMaxOutput = 64 * 1024;
constexpr std::size_t kMaxPerPoll = 64 * 1024;

std::string properName(const std::string &name) {
    static const std::map<std::string, std::string> known = {{"claude", "Claude"}, {"cline", "Cline"},
                                                             {"codex", "Codex"},
                                                             {"cursor", "Cursor"}, {"hermes", "Hermes"},
                                                             {"omp", "oh-my-pi"},  {"vibe", "Vibe"},
                                                             {"vscode", "VS Code"}};
    const auto it = known.find(name);
    return it != known.end() ? it->second : name;
}

// Runs `path` in a session of its own, so that it has no terminal to prompt on
// and can be stopped as one group: stdin /dev/null, stdout and stderr `output`.
// Returns 0 or an errno value.
#ifdef POSIX_SPAWN_SETSID
int spawnSession(pid_t &pid, const char *path, char *const argv[], char *const envp[], int output) {
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&actions, output, 1);
    posix_spawn_file_actions_adddup2(&actions, output, 2);
#if defined(__GLIBC__)
#if __GLIBC_PREREQ(2, 34)
    posix_spawn_file_actions_addclosefrom_np(&actions, 3);
#endif
#endif
    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    sigset_t none, defaults;
    sigemptyset(&none);
    sigemptyset(&defaults);
    for (const int s : {SIGINT, SIGQUIT, SIGPIPE, SIGTERM, SIGTSTP, SIGCHLD}) {
        sigaddset(&defaults, s);
    }
    posix_spawnattr_setsigmask(&attributes, &none);
    posix_spawnattr_setsigdefault(&attributes, &defaults);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);

    const int error = ::posix_spawn(&pid, path, &actions, &attributes, argv, envp);
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);
    return error;
}
#else
// posix_spawn() cannot start a session here. Only async-signal-safe calls are
// made between fork() and execve().
int spawnSession(pid_t &pid, const char *path, char *const argv[], char *const envp[], int output) {
    int report[2]; // the errno of a failed child; closed by a successful exec
    if (::pipe2(report, O_CLOEXEC) != 0) {
        return errno;
    }
    sigset_t all, previous;
    sigfillset(&all);
    ::pthread_sigmask(SIG_SETMASK, &all, &previous); // no handler of ours in the child
    pid = ::fork();
    if (pid == 0) {
        struct sigaction action {};
        action.sa_handler = SIG_DFL;
        for (int s = 1; s < NSIG; ++s) {
            struct sigaction current {};
            const bool handled = ::sigaction(s, nullptr, &current) == 0 && current.sa_handler != SIG_DFL &&
                                 current.sa_handler != SIG_IGN;
            if (handled || s == SIGINT || s == SIGQUIT || s == SIGPIPE || s == SIGTERM || s == SIGTSTP ||
                s == SIGCHLD) {
                ::sigaction(s, &action, nullptr);
            }
        }
        sigset_t none;
        sigemptyset(&none);
        ::sigprocmask(SIG_SETMASK, &none, nullptr);
        ::setsid();
        int failed = report[1];
        const int null = ::open("/dev/null", O_RDONLY);
        if (null >= 0 && ::dup2(null, 0) == 0 && ::dup2(output, 1) == 1 && ::dup2(output, 2) == 2 &&
            ::dup2(report[1], 3) == 3 && ::fcntl(3, F_SETFD, FD_CLOEXEC) == 0) {
            failed = 3;
            ::closefrom(4);
            ::execve(path, argv, envp);
        }
        const int error = errno;
        // The parent sees a short read only if this fails too.
        static_cast<void>(!::write(failed, &error, sizeof(error)));
        ::_exit(127);
    }
    int error = pid < 0 ? errno : 0;
    ::pthread_sigmask(SIG_SETMASK, &previous, nullptr);
    ::close(report[1]);
    if (pid > 0) {
        int failure = 0;
        ssize_t n;
        do {
            n = ::read(report[0], &failure, sizeof(failure));
        } while (n < 0 && errno == EINTR);
        if (n == static_cast<ssize_t>(sizeof(failure))) {
            while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
            }
            pid = -1;
            error = failure;
        }
    }
    ::close(report[0]);
    return error;
}
#endif

} // namespace

std::vector<SyncTool> findSyncTools(const std::string &pathVariable) {
    std::map<std::string, std::string> found; // name -> path
    std::size_t start = 0;
    while (start <= pathVariable.size()) {
        const std::size_t end = std::min(pathVariable.find(':', start), pathVariable.size());
        const std::string dir = pathVariable.substr(start, end - start);
        start = end + 1;
        if (dir.empty() || dir[0] != '/') {
            continue; // never run something from the current directory
        }
        std::error_code ec;
        for (fs::directory_iterator it(dir, ec), last; !ec && it != last; it.increment(ec)) {
            const std::string file = it->path().filename().string();
            const std::size_t prefix = sizeof(kPrefix) - 1;
            if (file.size() <= prefix || file.compare(0, prefix, kPrefix) != 0) {
                continue;
            }
            const std::string name = file.substr(prefix);
            const bool plain = std::all_of(name.begin(), name.end(), [](unsigned char c) {
                return std::isalnum(c) != 0 || c == '-' || c == '_';
            });
            std::error_code status;
            if (plain && it->is_regular_file(status) && ::access(it->path().c_str(), X_OK) == 0) {
                found.emplace(name, it->path().string());
            }
        }
    }
    std::vector<SyncTool> tools;
    for (const auto &[name, path] : found) {
        if (name == "claude") { // one tool, two clients
            tools.push_back({name, path, "Claude Desktop", {"sync"}});
            tools.push_back({name, path, "Claude Code", {"--claude-code", "sync"}});
        } else {
            tools.push_back({name, path, properName(name), {"sync"}});
        }
    }
    return tools;
}

std::vector<std::string> withHotKeys(const std::vector<std::string> &labels) {
    std::set<char> used;
    std::vector<std::string> marked;
    for (const auto &label : labels) {
        std::string out = label;
        for (std::size_t i = 0; i < label.size(); ++i) {
            const auto c = static_cast<unsigned char>(label[i]);
            if (c < 0x80 && std::isalnum(c) != 0 && used.insert(static_cast<char>(std::tolower(c))).second) {
                out = label.substr(0, i) + "~" + label[i] + "~" + label.substr(i + 1);
                break;
            }
        }
        marked.push_back(out);
    }
    return marked;
}

SyncProcess::~SyncProcess() {
    if (!running()) {
        return;
    }
    stop();
    while (running()) {
        poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

std::string SyncProcess::start(const SyncTool &tool, const Environment &environment) {
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) {
        return std::strerror(errno);
    }
    ::fcntl(fds[0], F_SETFL, O_NONBLOCK);

    // The settings travel in the environment: arguments show in the process list.
    const std::map<std::string, std::string> ours = {{"MCPRACK_URL", environment.url},
                                                     {"MCPRACK_TOKEN", environment.token},
                                                     {"MCPRACK_ALLOW_INSECURE", environment.allowInsecure ? "1" : "0"},
                                                     {"PYTHONUNBUFFERED", "1"}};
    std::vector<std::string> variables;
    for (char **e = environ; *e != nullptr; ++e) {
        const std::string entry = *e;
        if (ours.count(entry.substr(0, entry.find('='))) == 0) {
            variables.push_back(entry);
        }
    }
    for (const auto &[key, value] : ours) {
        variables.push_back(key + "=" + value);
    }
    std::vector<std::string> arguments{tool.path};
    arguments.insert(arguments.end(), tool.args.begin(), tool.args.end());
    const auto pointers = [](std::vector<std::string> &strings) {
        std::vector<char *> out;
        for (auto &s : strings) {
            out.push_back(&s[0]);
        }
        out.push_back(nullptr);
        return out;
    };

    pid_t pid = -1;
    const int error = spawnSession(pid, tool.path.c_str(), pointers(arguments).data(), pointers(variables).data(),
                                   fds[1]);
    ::close(fds[1]);
    if (error != 0) {
        ::close(fds[0]);
        return std::strerror(error);
    }
    pid_ = pid;
    fd_ = fds[0];
    exitCode_ = -1;
    truncated_ = stopping_ = false;
    token_ = environment.token;
    output_.clear();
    return {};
}

bool SyncProcess::drain() {
    bool changed = false;
    char buffer[4096];
    std::size_t total = 0;
    while (fd_ >= 0 && total < kMaxPerPoll) {
        const ssize_t n = ::read(fd_, buffer, sizeof(buffer));
        if (n > 0) {
            output_.append(buffer, static_cast<std::size_t>(n));
            total += static_cast<std::size_t>(n);
            changed = true;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            if (n == 0) {
                ::close(fd_);
                fd_ = -1;
            }
            break;
        }
    }
    if (changed) {
        for (std::size_t at = 0; !token_.empty() && (at = output_.find(token_, at)) != std::string::npos; at += 3) {
            output_.replace(at, token_.size(), "***");
        }
        if (output_.size() > kMaxOutput) {
            output_.erase(0, output_.size() - kMaxOutput);
            truncated_ = true;
        }
    }
    return changed;
}

bool SyncProcess::poll() {
    if (!running()) {
        return false;
    }
    if (stopping_ && std::chrono::steady_clock::now() - stopped_ >= std::chrono::seconds(3)) {
        ::kill(-pid_, SIGKILL);
    }
    bool changed = drain();
    int status = 0;
    const pid_t done = ::waitpid(pid_, &status, WNOHANG);
    if (done == 0) {
        return changed;
    }
    drain();
    changed = true;
    if (stopping_) {
        ::kill(-pid_, SIGKILL); // whatever the tool started
    }
    if (fd_ >= 0) { // something it started still holds the pipe
        ::close(fd_);
        fd_ = -1;
    }
    exitCode_ = done < 0 ? -1 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    pid_ = -1;
    return changed;
}

void SyncProcess::stop() {
    if (running() && !stopping_) {
        stopping_ = true;
        stopped_ = std::chrono::steady_clock::now();
        ::kill(-pid_, SIGTERM);
    }
}

std::string SyncProcess::output() const {
    // Do not show the first half of a token that is still arriving.
    std::size_t keep = output_.size();
    if (running() && !token_.empty()) {
        for (std::size_t n = std::min(token_.size() - 1, output_.size()); n > 0; --n) {
            if (output_.compare(output_.size() - n, n, token_, 0, n) == 0) {
                keep = output_.size() - n;
                break;
            }
        }
    }
    return output_.substr(0, keep);
}

} // namespace mcpracktui

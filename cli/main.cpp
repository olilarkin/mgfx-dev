#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif

#include "bundle.h"
#ifndef MGFX_CLI_SINGLE
#include "runtime_files.h"
#endif
#include <iostream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#ifdef MGFX_CLI_SINGLE
// macOS and Linux link MGFX statically, so the runtime is part of this
// executable: the launcher starts a second copy of itself with this flag first.
int mgfxRuntimeMain(int argc, char* argv[]);
#endif

namespace {
using Args = std::vector<std::string>;
#ifdef MGFX_CLI_SINGLE
constexpr const char* runtimeFlag = "--mgfx-runtime";
#endif

fs::path executablePath() {
#ifdef _WIN32
    std::wstring name(32768, L'\0');
    auto count = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
    if (!count || count >= name.size()) throw std::runtime_error("Cannot locate executable");
    name.resize(count);
    return name;
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string name(size, '\0');
    if (_NSGetExecutablePath(name.data(), &size)) throw std::runtime_error("Cannot locate executable");
    return fs::canonical(name.c_str());
#else
    return fs::canonical("/proc/self/exe");
#endif
}

#ifdef _WIN32
// The Windows CRT joins spawn arguments into a command line. Escape embedded
// quotes and double trailing backslashes before the closing quote.
std::wstring quote(const std::wstring& value) {
    std::wstring result = L"\"";
    size_t slashes = 0;
    for (auto c : value) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        result.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        result += c;
        slashes = 0;
    }
    result.append(2 * slashes, L'\\');
    return result + L'"';
}
#else
volatile sig_atomic_t child = 0;

void forward(int signal) {
    if (child > 0) kill(child, signal);
}

// The terminal sends Ctrl+C and Ctrl+\ to the whole process group, so the
// runtime gets them directly. The launcher outlives the runtime so it can
// remove extracted files, and passes on signals sent only to itself.
struct SignalScope {
    static constexpr int ignored[] = {SIGINT, SIGQUIT};
    static constexpr int forwarded[] = {SIGTERM, SIGHUP};
    struct sigaction saved[4];

    SignalScope() {
        struct sigaction action {};
        sigemptyset(&action.sa_mask);
        action.sa_handler = SIG_IGN;
        for (int i = 0; i < 2; ++i) sigaction(ignored[i], &action, &saved[i]);
        action.sa_handler = forward;
        for (int i = 0; i < 2; ++i) sigaction(forwarded[i], &action, &saved[2 + i]);
    }
    void restore() const {
        for (int i = 0; i < 2; ++i) sigaction(ignored[i], &saved[i], nullptr);
        for (int i = 0; i < 2; ++i) sigaction(forwarded[i], &saved[2 + i], nullptr);
    }
    ~SignalScope() {
        restore();
        child = 0;
    }
};
#endif

int run(const fs::path& runtime, Args args) {
    if (!fs::is_regular_file(runtime)) throw std::runtime_error("Missing runtime: " + runtime.string());
    args.insert(args.begin(), runtime.string());
#ifdef MGFX_CLI_SINGLE
    args.insert(args.begin() + 1, runtimeFlag);
#endif
#ifdef _WIN32
    std::vector<std::wstring> values;
    for (auto& arg : args) values.push_back(quote(fs::path(arg).wstring()));
    std::vector<const wchar_t*> argv;
    for (auto& value : values) argv.push_back(value.c_str());
    argv.push_back(nullptr);
    auto result = _wspawnv(_P_WAIT, runtime.c_str(), argv.data());
    if (result == -1) throw std::runtime_error("Cannot start runtime");
    return static_cast<int>(result);
#else
    std::vector<char*> argv;
    for (auto& arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    SignalScope signals;
    auto pid = fork();
    if (pid < 0) throw std::runtime_error("Cannot fork");
    if (!pid) {
        signals.restore();
        execv(runtime.c_str(), argv.data());
        _exit(127);
    }
    child = pid;
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) throw std::runtime_error("Cannot wait for runtime");
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#endif
}

void help() {
    std::cout << R"(mgfx )" MGFX_VERSION R"(
  mgfx run <entry.js|app.bundle> [options]
  mgfx compile <entry.js> [--include path]... [--root dir] [-o output] [--bundle-only]
  mgfx --version

Run options include --watch (-w), --quiet (-q), --title, --width, --height,
--headless, --frames, --screenshot, --video, --p5 and --p5-sound.
Use mgfx run --help for all runtime options.

Compile packages the entry and included files relative to --root (default cwd).
--out, --output and -o set the destination. --bundle-only omits the native runtime.
)";
}

void compile(const fs::path& self, const Args& args) {
    fs::path root = fs::current_path(), output, input;
    std::vector<fs::path> includes;
    bool dataOnly = false, quiet = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        auto value = [&]() -> const std::string& {
            if (++i == args.size() || args[i].empty() || args[i].starts_with('-'))
                throw std::runtime_error("Missing value for " + arg);
            return args[i];
        };
        if (arg == "--out" || arg == "--output" || arg == "-o") output = value();
        else if (arg == "--include") includes.emplace_back(value());
        else if (arg == "--root") root = value();
        else if (arg == "--bundle-only") dataOnly = true;
        else if (arg == "-q" || arg == "--quiet") quiet = true;
        else if (arg.starts_with('-') || !input.empty()) throw std::runtime_error("Unexpected argument: " + arg);
        else input = arg;
    }
    if (input.empty()) throw std::runtime_error("Expected a JavaScript entry file");
    Project project{fs::canonical(root), fs::canonical(input), {}};
    auto entry = project.add(project.entry);
#ifdef MGFX_CLI_QUICKJS
    project.collectImports();
#endif
    if (output.empty()) output = input.stem();
    if (dataOnly && !output.has_extension()) output += ".bundle";
#ifdef _WIN32
    if (!dataOnly && output.extension() != ".exe") output += ".exe";
#endif
    output = fs::absolute(output).lexically_normal();
    for (const auto& path : includes) {
        if (fs::is_directory(path)) {
            for (const auto& item : fs::recursive_directory_iterator(path))
                if (item.is_regular_file() && fs::absolute(item.path()).lexically_normal() != output)
                    project.add(item.path());
        } else project.add(path);
    }
#ifndef MGFX_CLI_SINGLE
    if (!dataOnly) {
        for (auto name : runtimeFiles) {
            auto path = self.parent_path() / name;
            if (!fs::is_regular_file(path)) throw std::runtime_error("Missing runtime file: " + path.string());
            project.files.emplace(std::string("runtime/") + name, path);
        }
    }
#endif
    bundle::write(output, dataOnly ? fs::path{} : self, entry, project.files);
    if (!quiet) std::cout << "Wrote " << output << " (" << fs::file_size(output) << " bytes)\n";
}

// The runtime: the executable itself in a single-file build, else the file
// beside it (or, in a standalone executable, extracted into dir).
fs::path runtimePath([[maybe_unused]] const fs::path& self, [[maybe_unused]] const fs::path& dir) {
#ifdef MGFX_CLI_SINGLE
    return self;
#else
    return dir / runtimeFiles[0];
#endif
}

int launch(int argc, char** argv) try {
    auto self = executablePath();
    Args args(argv + 1, argv + argc);
    if (bundle::hasFooter(self)) {
        bundle::TempDirectory temp(fs::temp_directory_path());
        auto entry = bundle::extract(self, temp.path, true);
        auto runtime = runtimePath(self, temp.path / "runtime");
#ifndef MGFX_CLI_SINGLE
        bundle::executable(runtime);
#endif
        args.insert(args.begin(), entry.string());
        return run(runtime, args);
    }
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        help();
        return 0;
    }
    auto command = args.front();
    args.erase(args.begin());
    if (command == "--version" || command == "-v") {
        std::cout << "mgfx " MGFX_VERSION "\n";
    } else if (command == "compile") {
        if (args.size() == 1 && (args[0] == "--help" || args[0] == "-h")) help();
        else compile(self, args);
    } else if (command == "run") {
        if (args.empty()) throw std::runtime_error("Expected a JavaScript file or bundle");
        auto runtime = runtimePath(self, self.parent_path());
        if (fs::path(args.front()).extension() == ".bundle" || bundle::hasFooter(args.front())) {
            bundle::TempDirectory temp(fs::temp_directory_path());
            args.front() = bundle::extract(args.front(), temp.path, false).string();
            return run(runtime, args);
        }
        return run(runtime, args);
    } else throw std::runtime_error("Unknown command: " + command);
    return 0;
} catch (const std::exception& e) {
    std::cerr << "mgfx: " << e.what() << '\n';
    return 1;
}
} // namespace

int main(int argc, char** argv) {
#ifdef MGFX_CLI_SINGLE
    // Before anything else: a standalone executable has a payload too.
    if (argc > 1 && std::string_view(argv[1]) == runtimeFlag) {
        argv[1] = argv[0];
        return mgfxRuntimeMain(argc - 1, argv + 1);
    }
#endif
    return launch(argc, argv);
}

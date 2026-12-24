#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif

#include "bundle.h"
#include "diagnostics.h"
#include "mgfx_types.h"
#include "discovery.h"
#include "raster.h"
#include "tool.h"
#include "typescript.h"
#include "unpacked.h"
#include "web.h"
#include <mgfx/mgfx_log.h>
#include <algorithm>
#include <cctype>
#include <optional>
#include <iostream>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <process.h>

int mgfxScreenSaver(const fs::path& self, int skip);

// The launcher is a byte-for-byte copy of this CLI. Keep its CRT entry point
// but ask Windows to launch the saver without creating a console window.
void bundle::useGuiSubsystem(std::ostream& out) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));
    out.seekp(dos->e_lfanew + offsetof(IMAGE_NT_HEADERS, OptionalHeader.Subsystem));
    const WORD subsystem = IMAGE_SUBSYSTEM_WINDOWS_GUI;
    out.write(reinterpret_cast<const char*>(&subsystem), sizeof(subsystem));
}
#else
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
void writeMacSaver(const fs::path& output, const std::string& entry,
                   const Files& files, const std::string& backend);
#else
int mgfxLinuxScreenSaver(const fs::path& self, int argc, char** argv);
#endif
#endif

int mgfxRuntimeMain(int argc, char* argv[]);
#ifdef MGFX_CLI_EMBED_DLLS
void setDllDirectory(const fs::path& directory);
bool hasDllDirectory();
#endif

namespace {
using Args = std::vector<std::string>;
constexpr const char* runtimeFlag = "--mgfx-runtime";
constexpr const char* jsonRuntimeFlag = "--mgfx-runtime-json";
#ifdef MGFX_CLI_EMBED_MPV
constexpr const char* toolsFlag = "--mgfx-tools";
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
void packWithUpx(const fs::path& staged) {
    constexpr auto missing = "--upx needs upx.exe beside mgfx.exe, on PATH, or specified by MGFX_UPX";
    auto tool = executablePath().parent_path() / "upx.exe";
    if (const char* overridePath = SDL_getenv("MGFX_UPX"); overridePath && *overridePath) {
        std::string_view value(overridePath);
        tool = fs::absolute(fs::path(std::u8string(value.begin(), value.end())));
    } else if (!fs::is_regular_file(tool)) {
        // Search PATH explicitly so a sketch folder cannot implicitly supply the tool.
        std::wstring paths(32768, L'\0'), found(32768, L'\0');
        auto length = GetEnvironmentVariableW(L"PATH", paths.data(), static_cast<DWORD>(paths.size()));
        if (!length || length >= paths.size()) throw std::runtime_error(missing);
        length = SearchPathW(paths.c_str(), L"upx.exe", nullptr, static_cast<DWORD>(found.size()),
                             found.data(), nullptr);
        if (!length || length >= found.size()) throw std::runtime_error(missing);
        tool = found.substr(0, length);
    }
    const auto exe = tool.u8string(), file = staged.u8string();
    const auto* command = reinterpret_cast<const char*>(exe.c_str());
    const auto* target = reinterpret_cast<const char*>(file.c_str());
    const char* pack[] = {command, "--lzma", "-9", target, nullptr};
    const char* test[] = {command, "-t", target, nullptr};
    const auto original = fs::file_size(staged);
    for (auto args : {pack, test}) {
        auto result = mgfx_cli::runTool(args, missing);
        if (result.status != 0)
            throw std::runtime_error(std::string("UPX ") + args[1] + " failed: " + result.output);
    }
    if (!fs::file_size(staged) || fs::file_size(staged) >= original)
        throw std::runtime_error("UPX did not produce a smaller launcher");
}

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

int run(const fs::path& runtime, Args args, const char* flag = nullptr) {
    if (!fs::is_regular_file(runtime)) throw std::runtime_error("Missing runtime: " + runtime.string());
    args.insert(args.begin(), runtime.string());
    if (!flag) flag = mgfx_cli::jsonDiagnostics() ? jsonRuntimeFlag : runtimeFlag;
    args.insert(args.begin() + 1, flag);
#ifdef MGFX_CLI_EMBED_DLLS
    // The parent removes the DLLs after Windows releases the child's mappings.
    bundle::TempDirectory dlls(fs::temp_directory_path());
    args.insert(args.begin() + 2, dlls.path.string());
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
    [[maybe_unused]] auto parent = getpid();
    auto pid = fork();
    if (pid < 0) throw std::runtime_error("Cannot fork");
    if (!pid) {
        // The inherited forwarder would swallow SIGTERM in the child.
        signals.restore();
#ifdef __linux__
        // End with the CLI even when it is killed outright (SIGKILL cannot be
        // forwarded): a headless runtime left behind would run on unseen.
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() != parent) _exit(128 + SIGTERM);
#endif
        execv(runtime.c_str(), argv.data());
        _exit(127);
    }
    child = pid;
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) throw std::runtime_error("Cannot wait for runtime");
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (mgfx_cli::jsonDiagnostics())
        mgfx_cli::report("runtime", "Runtime terminated by signal " + std::to_string(WTERMSIG(status)));
    return 128 + WTERMSIG(status);
#endif
}

void help() {
    std::cout << R"(mgfx )" MGFX_VERSION R"(
  mgfx capabilities [--json]
  mgfx types > mgfx.d.ts
  mgfx init <new-directory> [--ts|--typescript]
  mgfx docs [symbol] [--json]
  mgfx serve --stdio
  mgfx test <entry.js|app.bundle> --reference expected.png [--diff diff.png] [--tolerance N] [--json]
  mgfx render <entry.js|app.bundle> --duration seconds --fps N -o clip.mp4|clip.gif|img-{frame}.png
  mgfx render <entry.js|app.bundle> -o image.png [--seed N] [--time seconds | --frames N]
              [--fps N] [--width N] [--height N] [--events file]
  mgfx run <entry.js|app.bundle> [options]
  mgfx compile <entry.js> [--include path]... [--root dir] [-o output] [--bundle-only | --upx]
  mgfx compile <entry.js> --screensaver [-o output] [--backend auto|gpu|raster]
  mgfx compile <entry.js> --web [-o page.html|folder]
  mgfx --version

Run options include --live, --watch (-w), --quiet (-q), --title, --width, --height,
--headless, --frames, --screenshot, --video, --p5 and --p5-sound.
Use --backend raster for Canvas2D without a display or GPU, optionally with --events.
Use mgfx run --help for all runtime options.
Use --live to reload source edits with preserved parameters and mgfx.state() data.
Use --params preset.json and --save-params values.json with run, render or test.
Use .ts entries with run, render, test and compile (requires esbuild).
Add --diagnostics=json for JSON Lines on stderr.

Compile packages the entry and included files relative to --root (default cwd).
--out, --output and -o set the destination. --bundle-only omits the native runtime.
An output ending in .saver (macOS) or .scr (Windows) also selects --screensaver.
On Linux, --screensaver writes an executable for XScreenSaver or an idle daemon.
--web writes a page for browsers with WebGPU: a single file if the output ends in
.html (the default), otherwise a folder to put on a web server.
--upx compresses Windows .exe and .scr launchers with UPX (MGFX_UPX, beside mgfx.exe or on PATH).
)";
}

// What Finder and Explorer leave in folders
bool isSystemFile(const fs::path& path) {
    const auto name = path.filename();
    return name == ".DS_Store" || name == "Thumbs.db" || name == "desktop.ini";
}

void compile(const fs::path& self, const Args& args, std::string& entryFile) {
    fs::path root = fs::current_path(), output, input;
    std::vector<fs::path> includes;
    bool dataOnly = false, quiet = false, saver = false, web = false;
    bool upx = false;
    std::string backend;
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
        else if (arg == "--screensaver") saver = true;
        else if (arg == "--web") web = true;
        else if (arg == "--upx") upx = true;
        else if (arg == "--backend") backend = value();
        else if (arg == "-q" || arg == "--quiet") quiet = true;
        else if (arg.starts_with('-') || !input.empty()) throw std::runtime_error("Unexpected argument: " + arg);
        else input = arg;
    }
    if (input.empty()) throw std::runtime_error("Expected a JavaScript entry file");
    entryFile = input.string();
    void (*packLauncher)(const fs::path&) = nullptr;
    if (upx) {
        if (dataOnly) throw std::runtime_error("--upx cannot be combined with --bundle-only");
#ifdef _WIN32
        packLauncher = packWithUpx;
#else
        throw std::runtime_error("--upx requires the Windows CLI");
#endif
    }
    auto ext = output.extension().string();
    for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    web = web || ext == ".html";
    if (web) {
        if (dataOnly || saver || upx || !backend.empty())
            throw std::runtime_error("--web cannot be combined with --bundle-only, --screensaver, --upx or --backend");
        if (!mgfx_cli::hasWebRuntime())
            throw std::runtime_error("This build of mgfx has no browser runtime (see MGFX_CLI_WEB_RUNTIME)");
    }
    const bool scr = !web && ext == ".scr";
    const bool macSaver = !web && ext == ".saver";
    saver = saver || scr || macSaver;
    if (saver) {
#ifndef _WIN32
        if (scr) throw std::runtime_error("Compiling .scr screen savers requires the Windows CLI");
#endif
#ifndef __APPLE__
        if (macSaver) throw std::runtime_error("Compiling .saver screen savers requires the macOS CLI");
#endif
        if (dataOnly) throw std::runtime_error("--screensaver cannot be combined with --bundle-only");
        if (backend.empty()) backend = "auto";
        if (backend != "auto" && backend != "gpu" && backend != "raster")
            throw std::runtime_error("Expected --backend auto, gpu or raster");
    } else if (!backend.empty()) {
        throw std::runtime_error("compile --backend requires a screen saver output");
    }
    Project project{fs::canonical(root), fs::canonical(input), {}};
    auto entry = project.add(project.entry);
#ifdef MGFX_CLI_QUICKJS
    if (input.extension() != ".ts") project.collectImports();
#endif
    if (output.empty()) {
        output = input.stem();
        if (web) output += ".html";
    }
    if (dataOnly && !output.has_extension()) output += ".bundle";
#ifdef _WIN32
    if (saver && !scr) output += ".scr";
    else if (!saver && !dataOnly && !web && output.extension() != ".exe") output += ".exe";
#elif defined(__APPLE__)
    if (saver && !macSaver) output += ".saver";
#endif
    output = fs::absolute(output).lexically_normal();
    if (!output.has_filename()) output = output.parent_path();  // a folder with a slash at the end
    for (const auto& path : includes) {
        if (fs::is_directory(path)) {
            for (auto it = fs::recursive_directory_iterator(path); it != fs::recursive_directory_iterator{}; ++it) {
                if (fs::absolute(it->path()).lexically_normal() == output)
                    it.disable_recursion_pending();
                else if (it->is_regular_file() && !isSystemFile(it->path()))
                    project.add(it->path());
            }
        } else project.add(path);
    }
    std::optional<bundle::TempDirectory> temp;
    if (input.extension() == ".ts") {
        temp.emplace(fs::temp_directory_path());
        auto js = temp->path / (input.filename().string() + ".js");
        if (overlapsOutput(output, project.entry))
            throw std::runtime_error("Output overlaps TypeScript entry");
        auto pixi = mgfx_cli::transpile(input, js, project.root, output);
        if (!pixi.empty()) project.addPixi(pixi);
        project.files.erase("project/" + entry);
        entry += ".js";
        if (!project.files.emplace("project/" + entry, js).second ||
            !project.files.emplace("project/" + entry + ".map", js.string() + ".map").second)
            throw std::runtime_error("Included files collide with TypeScript output");
    }
    for (const auto& message : describeUnpacked(findUnpacked(project, output), project.entry))
        mgfx::log::diagnostic("warning", "compile",
                              (mgfx_cli::jsonDiagnostics() ? "" : "mgfx: warning: ") + message);
    if (web) {
        project.files.erase("project/" + entry + ".map");  // the page does not map errors
        mgfx_cli::writeWeb(output, entry, input.stem().string(), project.files);
        if (!quiet) std::cout << "Wrote " << output << "\n";
        return;
    }
#ifdef __APPLE__
    if (saver) {
        writeMacSaver(output, entry, project.files, backend);
        if (!quiet) std::cout << "Wrote " << output << "\n";
        return;
    }
#endif
    bundle::write(output, dataOnly ? fs::path{} : self, entry, project.files, backend, packLauncher);
    if (!quiet) std::cout << "Wrote " << output << " (" << fs::file_size(output) << " bytes)\n";
}

int launch(const fs::path& self, Args args, std::string_view& stage, std::string& file) {
    // Select the format before validating other arguments or extracting a
    // bundle. The child gets it via its private launch flag.
    for (auto it = args.begin(); it != args.end();) {
        if (*it == "--diagnostics=json") {
            mgfx_cli::enableJsonDiagnostics();
            it = args.erase(it);
        } else if (*it == "--diagnostics") {
            it = args.erase(it);
            if (it == args.end() || *it != "json") throw std::runtime_error("Expected --diagnostics=json");
            mgfx_cli::enableJsonDiagnostics();
            it = args.erase(it);
        } else {
            ++it;
        }
    }
    auto checkBundleOptions = [&] {
        if (std::find(args.begin(), args.end(), "--live") != args.end())
            throw std::runtime_error("--live requires a source file");
    };
    if (bundle::hasFooter(self)) {
        checkBundleOptions();
        stage = "bundle";
        bundle::TempDirectory temp(fs::temp_directory_path());
        auto entry = bundle::extract(self, temp.path, true);
        args.insert(args.begin(), entry.string());
        stage = "runtime";
        return run(self, std::move(args));
    }
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        help();
        return 0;
    }
    auto command = args.front();
#ifdef MGFX_CLI_EMBED_MPV
    // These commands execute scripts directly. Give them the same parent-owned
    // DLL directory as "run" so Windows can release libmpv before cleanup.
    if (!hasDllDirectory() && (command == "render" || command == "test" || command == "serve")) {
        if (mgfx_cli::jsonDiagnostics()) args.emplace_back("--diagnostics=json");
        return run(self, std::move(args), toolsFlag);
    }
#endif
    args.erase(args.begin());
    if (command == "--version" || command == "-v") {
        std::cout << "mgfx " MGFX_VERSION "\n";
    } else if (command == "capabilities") {
        if (std::find(args.begin(), args.end(), "--json") != args.end()) mgfx_cli::enableJsonDiagnostics();
        if (args.size() == 1 && args.front() == "--json") {
            mgfx_cli::printCapabilities(true);
        } else if (args.empty()) {
            mgfx_cli::printCapabilities(false);
        } else if (args.size() == 1 && (args.front() == "--help" || args.front() == "-h")) {
            help();
        } else {
            throw std::runtime_error("Expected mgfx capabilities [--json]");
        }
    } else if (command == "init" || command == "docs") {
        mgfx_cli::discover(command, args);
    } else if (command == "serve") {
        if (args != Args{"--stdio"}) throw std::runtime_error("Expected mgfx serve --stdio");
        return mgfx_cli::serve();
    } else if (command == "types") {
        if (args.empty()) std::cout << mgfxTypes;
        else if (args.size() == 1 && (args[0] == "--help" || args[0] == "-h")) help();
        else throw std::runtime_error("Expected mgfx types");
    } else if (command == "render" || command == "test") {
        if (command == "test" && std::find(args.begin(), args.end(), "--json") != args.end())
            mgfx_cli::enableJsonDiagnostics();
        if (args.size() == 1 && (args[0] == "--help" || args[0] == "-h")) {
            help();
            return 0;
        }
        if (args.empty() || args.front().starts_with('-')) throw std::runtime_error("Expected a sketch");
        file = args.front();
        args.erase(args.begin());
        auto options = mgfx_cli::parseRender(args, command == "test");
        for (auto& target : {options.output, options.diff})
            if (fs::exists(target) && fs::equivalent(file, target)) throw std::runtime_error("Output overlaps input");
        stage = "render";
        if (fs::path(file).extension() == ".bundle" || bundle::hasFooter(file)) {
            stage = "bundle";
            bundle::TempDirectory temp(fs::temp_directory_path());
            auto entry = bundle::extract(file, temp.path, false);
            stage = "render";
            return mgfx_cli::render(entry, options);
        }
        return mgfx_cli::render(file, options);
    } else if (command == "compile") {
        stage = "compile";
        if (args.size() == 1 && (args[0] == "--help" || args[0] == "-h")) help();
        else compile(self, args, file);
    } else if (command == "run") {
        if (args.empty()) throw std::runtime_error("Expected a JavaScript file or bundle");
        file = args.front();
        if (fs::path(args.front()).extension() == ".bundle" || bundle::hasFooter(args.front())) {
            checkBundleOptions();
            stage = "bundle";
            bundle::TempDirectory temp(fs::temp_directory_path());
            args.front() = bundle::extract(args.front(), temp.path, false).string();
            stage = "runtime";
            return run(self, std::move(args));
        }
        stage = "runtime";
        return run(self, std::move(args));
    } else throw std::runtime_error("Unknown command: " + command);
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    std::string_view stage = "usage";
    std::string file;
    try {
        // A standalone executable has a payload too. Detect its child first.
        std::string_view flag = argc > 1 ? argv[1] : "";
#ifdef _WIN32
        const auto self = executablePath();
        if (bundle::hasFooter(self, bundle::saverMagic)) {
#ifdef MGFX_CLI_EMBED_DLLS
            // The parent owns any extracted ANGLE/video DLLs until the child exits.
            constexpr auto saverFlag = "--mgfx-saver";
            if (flag != saverFlag)
                return run(self, Args(argv + 1, argv + argc), saverFlag);
            if (argc < 3) return 1;
            setDllDirectory(argv[2]);
            return mgfxScreenSaver(self, 2);
#else
            return mgfxScreenSaver(self, 0);
#endif
        }
#elif !defined(__APPLE__)
        // Linux savers draw in this process, as XScreenSaver expects of a hack.
        if (const auto self = executablePath(); bundle::hasFooter(self, bundle::saverMagic)) {
            stage = "screensaver";
            return mgfxLinuxScreenSaver(self, argc, argv);
        }
#endif
#ifdef MGFX_CLI_EMBED_MPV
        if (flag == toolsFlag) {
            if (argc < 3) return 1;
            setDllDirectory(argv[2]);
            return launch(executablePath(), Args(argv + 3, argv + argc), stage, file);
        }
#endif
        if (flag != runtimeFlag && flag != jsonRuntimeFlag)
            return launch(executablePath(), Args(argv + 1, argv + argc), stage, file);

        if (flag == jsonRuntimeFlag) mgfx_cli::enableJsonDiagnostics();
        stage = "runtime";
#ifdef MGFX_CLI_EMBED_DLLS
        if (argc < 3) return 1;
        setDllDirectory(argv[2]);
        argv[2] = argv[0];
        return mgfxRuntimeMain(argc - 2, argv + 2);
#else
        argv[1] = argv[0];
        return mgfxRuntimeMain(argc - 1, argv + 1);
#endif
    } catch (const ModuleError& e) {
        mgfx_cli::report("compile", e.what(), file, 0, 0, e.stack);
    } catch (const std::exception& e) {
        mgfx_cli::report(stage, e.what(), file);
    }
    return 1;
}

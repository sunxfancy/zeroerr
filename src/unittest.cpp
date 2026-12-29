#include <functional>
#include <map>
#include <fstream>
#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include "zeroerr/unittest.h"
#include "zeroerr/assert.h"
#include "zeroerr/color.h"
#include "zeroerr/internal/fuzz_signal.h"
#include "zeroerr/internal/threadsafe.h"
#include "zeroerr/log.h"

#include <iomanip>
#include <iostream>
#include <memory>
#include <locale>
#include <ostream>
#include <sstream>
#include <regex>
#include <set>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <errno.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifdef ZEROERR_ENABLE_COVERAGE
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <cerrno>
#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifndef ZEROERR_COVERAGE_PYTHON
#define ZEROERR_COVERAGE_PYTHON "python3"
#endif
#ifndef ZEROERR_COVERAGE_SCRIPT
#define ZEROERR_COVERAGE_SCRIPT ""
#endif
#ifndef ZEROERR_COVERAGE_SOURCE_ROOT
#define ZEROERR_COVERAGE_SOURCE_ROOT ""
#endif
#ifndef ZEROERR_COVERAGE_PROFDATA
#define ZEROERR_COVERAGE_PROFDATA "llvm-profdata"
#endif
#ifndef ZEROERR_COVERAGE_COV
#define ZEROERR_COVERAGE_COV "llvm-cov"
#endif

extern "C" {
void __llvm_profile_reset_counters(void);
uint64_t __llvm_profile_get_size_for_buffer(void);
int __llvm_profile_write_buffer(char* buffer);
}
#endif

namespace zeroerr {

[[noreturn]] void detail::emptyTestCallback() { throw std::bad_function_call(); }

#ifdef ZEROERR_ENABLE_COVERAGE
namespace {
int coverageCommand(const UnitTest& config) {
    const char* python_override = std::getenv("ZEROERR_COVERAGE_PYTHON");
    const char* script_override = std::getenv("ZEROERR_COVERAGE_SCRIPT");
    std::filesystem::path script = script_override ? script_override : ZEROERR_COVERAGE_SCRIPT;
    if (!script_override && (script.empty() || !std::filesystem::is_regular_file(script)))
        script = std::filesystem::absolute(config.binary.c_str()).parent_path() / "zeroerr-coverage.py";
    if (!std::filesystem::is_regular_file(script)) {
        std::cerr << "Coverage helper not found. Set ZEROERR_COVERAGE_SCRIPT to coverage-report.py, "
                     "or place zeroerr-coverage.py beside the executable.\n";
        return 2;
    }
    std::vector<std::string> arguments = {
        python_override ? python_override : ZEROERR_COVERAGE_PYTHON,
        script.string(), "--run", config.binary,
        "--llvm-profdata", ZEROERR_COVERAGE_PROFDATA,
        "--llvm-cov", ZEROERR_COVERAGE_COV,
    };
    if (std::string(ZEROERR_COVERAGE_SOURCE_ROOT).size()) {
        arguments.push_back("--source-root");
        arguments.push_back(ZEROERR_COVERAGE_SOURCE_ROOT);
    }
    std::vector<std::string> test_arguments;
    for (const auto& stored_arg : config.coverage_arguments) {
        const std::string arg(stored_arg.c_str());
        if (arg == "--coverage" || arg == "-c") continue;
        const std::pair<const char*, const char*> options[] = {
            {"--coverage-output=", "--output-dir"},
            {"--coverage-include=", "--include"},
            {"--coverage-exclude=", "--exclude"},
        };
        bool consumed = false;
        for (const auto& option : options) {
            const std::string prefix(option.first);
            if (arg.compare(0, prefix.size(), prefix) == 0) {
                arguments.push_back(option.second);
                arguments.push_back(arg.substr(prefix.size()));
                consumed = true;
                break;
            }
        }
        if (!consumed) test_arguments.push_back(arg);
    }
    arguments.push_back("--");
    arguments.insert(arguments.end(), test_arguments.begin(), test_arguments.end());
    // Pass an argv array, never shell-interpolate paths, regexes or test names.
#ifdef _WIN32
    // The Windows spawn API joins argv into a command line without quoting it.
    // Encode each argument using the receiving CRT's backslash/quote rules.
    const std::string program = arguments[0];
    for (auto& arg : arguments) {
        std::string quoted = "\"";
        size_t slashes = 0;
        for (char c : arg) {
            if (c == '\\') { ++slashes; continue; }
            quoted.append(c == '"' ? slashes * 2 + 1 : slashes, '\\');
            quoted += c;
            slashes = 0;
        }
        quoted.append(slashes * 2, '\\');
        arg = quoted + '"';
    }
#endif
    std::vector<char*> argv;
    for (auto& arg : arguments) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
#ifdef _WIN32
    const auto status = _spawnvp(_P_WAIT, program.c_str(), argv.data());
    if (status >= 0) return static_cast<int>(status);
#else
    const pid_t pid = fork();
    if (pid == 0) {
        execvp(argv[0], argv.data());
        std::cerr << "Could not start Python; set ZEROERR_COVERAGE_PYTHON to a Python 3 executable.\n";
        _exit(2);
    }
    if (pid > 0) {
        int status = 0;
        pid_t waited;
        do { waited = waitpid(pid, &status, 0); } while (waited < 0 && errno == EINTR);
        if (waited == pid && WIFEXITED(status)) return WEXITSTATUS(status);
    }
#endif
    std::cerr << "Could not run coverage helper; check Python and ZEROERR_COVERAGE_PYTHON.\n";
    return 2;
}

std::string coverageJsonString(const std::string& value) {
    std::ostringstream out;
    out << '"';
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') out << '\\' << c;
        else if (c < 0x20) {
            out << "\\u00" << "0123456789abcdef"[c >> 4] << "0123456789abcdef"[c & 15];
        } else out << c;
    }
    out << '"';
    return out.str();
}

// Buffer snapshots avoid filename merging and the runtime's exit-time writer
// overwriting the last test. Subcases deliberately share their parent's counters.
class CoverageSession {
    std::filesystem::path directory;
    std::ofstream manifest;
    unsigned sequence = 0;
public:
    explicit CoverageSession(const std::string& output) : directory(output) {
        if (output.empty()) return;
        if (!std::filesystem::create_directories(directory))
            throw std::runtime_error("coverage output directory already exists: " + output);
        manifest.exceptions(std::ios::badbit | std::ios::failbit);
        manifest.imbue(std::locale::classic());
        manifest.open(directory / "manifest.jsonl");
        manifest << "{\"schema\":1,\"granularity\":\"test_case\"}\n";
    }
    void begin() {
        if (manifest.is_open()) __llvm_profile_reset_counters();
    }
    void end(const TestCase& tc, const TestContext& ctx, int result) {
        if (!manifest.is_open()) return;
        std::vector<char> buffer(static_cast<size_t>(__llvm_profile_get_size_for_buffer()));
        if (__llvm_profile_write_buffer(buffer.data()) != 0)
            throw std::runtime_error("could not snapshot Clang coverage counters");
        const std::string profile = "test-" + std::to_string(sequence++) + ".profraw";
        std::ofstream raw;
        raw.exceptions(std::ios::badbit | std::ios::failbit);
        raw.open(directory / profile, std::ios::binary);
        raw.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        raw.close();
        manifest << "{\"name\":" << coverageJsonString(tc.name)
                 << ",\"file\":" << coverageJsonString(tc.file)
                 << ",\"line\":" << tc.line
                 << ",\"seconds\":" << std::setprecision(17) << ctx.duration.count()
                 << ",\"result\":" << result
                 << ",\"profile\":" << coverageJsonString(profile) << "}\n";
        manifest.flush();
    }
    void finish() {
        if (manifest.is_open()) {
            manifest << "{\"complete\":true}\n";
            manifest.close();
        }
    }
};
} // namespace
#endif

namespace detail {
static std::set<TestCase> getRegisteredTests(unsigned type);
}  // namespace detail

// This function update both sum and local.
// Local need to be updated since the reporter needs to know the result of the subcase.
int TestContext::add(TestContext& local) {
    int type = 0;
    if (local.failed_as == 0 && local.warning_as == 0) {
        passed += 1;
        local.passed += 1;
    } else if (local.failed_as == 0) {
        warning += 1;
        local.warning += 1;
        type = 1;
    } else {
        failed += 1;
        local.failed += 1;
        type = 2;
    }
    passed_as += local.passed_as;
    warning_as += local.warning_as;
    failed_as += local.failed_as;

    return type;
}

void TestContext::save_output() {
    std::fstream file;
    file.open("output.txt", std::ios::in);
    std::stringbuf* outbuf = static_cast<std::stringbuf*>(std::cerr.rdbuf());
    if (file.is_open()) {
        std::stringstream buffer;
        buffer << file.rdbuf();
        if (buffer.str() != outbuf->str()) {
            std::cerr << "Output mismatch" << std::endl;
            throw std::runtime_error("Output mismatch");
        } else {
            std::cerr << "Output match" << std::endl;
        }
    } else {
        file.open("output.txt", std::ios::out);
        file << outbuf->str();
    }
    file.close();
}

void TestContext::reset() {
    passed = warning = failed = skipped = 0;
    passed_as = warning_as = failed_as = skipped_as = 0;
    duration.seconds = 0;
}

static inline zeroerr::String getFileName(zeroerr::String file) {
    zeroerr::String fileName(file);
    auto        p = fileName.find_last_of('/');
    if (p == zeroerr::String::npos) p = fileName.find_last_of('\\');
    if (p != zeroerr::String::npos) fileName = fileName.substr(p + 1);
    return fileName;
}

static std::string jsonEscape(const zeroerr::String& value) {
    std::ostringstream out;
    out << '"';
    for (std::size_t i = 0; i < value.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(value[i]);
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\b': out << "\\b"; break;
            case '\f': out << "\\f"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (c < 0x20) {
                    out << "\\u00" << "0123456789abcdef"[c >> 4]
                        << "0123456789abcdef"[c & 15];
                } else {
                    out << static_cast<char>(c);
                }
                break;
        }
    }
    out << '"';
    return out.str();
}

static const char* testResultName(int type) {
    if (type == 0) return "passed";
    if (type == 1) return "warning";
    if (type == 3) return "skipped";
    return "failed";
}

static std::string formatSeconds(double seconds) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out << std::setprecision(6) << seconds;
    return out.str();
}

static bool openReportFile(const zeroerr::String& path, std::ofstream& file) {
    if (path.empty()) return true;
    file.open(path.c_str(), std::ios::out | std::ios::trunc);
    return static_cast<bool>(file);
}

static std::ostream& selectReportStream(UnitTest& ut, std::ofstream& file,
                                        std::ostream& fallback) {
    if (ut.report_output.empty()) return fallback;
    file.open(ut.report_output.c_str(), std::ios::out | std::ios::trunc);
    return file;
}

SubCase::SubCase(zeroerr::String name, zeroerr::String file, unsigned line, TestContext* context,
                 TestList<Decorator*> decorators)
    : TestCase(name, file, line, std::move(decorators)), context(context) {}

void SubCase::operator<<(TestCallback<TestContext*> op) {
    func = op;
    std::stringbuf new_buf;
    context->reporter.subCaseStart(*this, new_buf);
    TestContext     local(context->reporter);
    std::streambuf* orig_buf = std::cerr.rdbuf();
    std::cerr.rdbuf(&new_buf);
    try {
        op(&local);
    } catch (const AssertionData&) {
        // A helper may throw without having received this subcase's context.
        if (local.failed_as == 0) local.failed_as = 1;
    } catch (const FuzzFinishedException&) {
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        if (local.failed_as == 0) {
            local.failed_as = 1;
        }
    }
    std::cerr.rdbuf(orig_buf);
    int type = context->add(local);

    context->reporter.subCaseEnd(*this, new_buf, local, type);
}

struct Filters {
    std::vector<std::regex> name, name_exclude;
    std::vector<std::regex> file, file_exclude;
};

static void printUsage() {
    std::cout << "Usage: <test-binary> [options]\n"
              << "\n"
              << "Options:\n"
              << "  -h, --help                Show this help message\n"
              << "  -v, --verbose             Print all test results\n"
              << "  -q, --quiet               Suppress output for passing tests\n"
              << "  -l, --list-test-cases     List registered test cases\n"
              << "  -b, --bench               Also run benchmark tests\n"
              << "  -f, --fuzz                Also run fuzz tests\n"
              << "      --list-format=FORMAT  Listing format: \"console\" (default), \"plain\", or \"json\"\n"
              << "      --testcase=REGEX      Run only test cases whose name matches REGEX\n"
              << "      --testcase-exclude=REGEX\n"
              << "                            Skip test cases whose name matches REGEX\n"
              << "      --file=REGEX          Run only test cases in files matching REGEX\n"
              << "      --file-exclude=REGEX  Skip test cases in files matching REGEX\n"
              << "      --reporters=NAME      Reporter to use: console, xml, json, junit, or tap\n"
              << "  -x                        Shortcut for --reporters=xml\n"
              << "      --out=PATH            Write reporter output to PATH\n"
              << "      --no-color            Disable colored output\n"
              << "      --log-to-report       Include log messages in the report\n"
              << "  -c, --coverage           Collect coverage and generate a report (Clang build)\n"
              << "      --coverage-output=DIR Write profiles to a new directory\n"
              << "      --coverage-include=REGEX Select source paths for the coverage report\n"
              << "      --coverage-exclude=REGEX Exclude source paths from the coverage report\n";
}

UnitTest& UnitTest::parseArgs(int argc, const char** argv) {
    delete filters;
    filters = new Filters();

    auto add_regex = [&](std::vector<std::regex>& vec, const zeroerr::String& pattern,
                         const char* option) {
        try {
            vec.push_back(std::regex(pattern.c_str()));
        } catch (const std::regex_error& e) {
            std::cerr << "Invalid regex for " << option << ": " << e.what() << std::endl;
            this->invalid_args = true;
        }
    };

    auto convert_to_vec = [=]() {
        std::vector<zeroerr::String> result;
        for (int i = 1; i < argc; i++) {
            result.emplace_back(argv[i]);
        }
        return result;
    };

    auto parse_char = [&](char arg) {
        if (arg == 'c') {
            this->run_coverage = true;
            return true;
        }
        if (arg == 'v') {
            this->silent = false;
            return true;
        }
        if (arg == 'q') {
            this->silent = true;
            return true;
        }
        if (arg == 'b') {
            this->run_bench = true;
            return true;
        }
        if (arg == 'f') {
            this->run_fuzz = true;
            return true;
        }
        if (arg == 'l') {
            this->list_test_cases = true;
            return true;
        }
        if (arg == 'x') {
            this->reporter_name = "xml";
            return true;
        }
        if (arg == 'h') {
            this->show_help = true;
            return true;
        }
        return false;
    };

    auto parse_token = [&](zeroerr::String arg) {
        if (arg == "coverage") {
            this->run_coverage = true;
            return true;
        }
        if (arg.substr(0, 16) == "coverage-output=") {
            this->coverage_output = arg.substr(16);
            if (coverage_output.empty()) {
                std::cerr << "coverage-output needs a directory\n";
                invalid_args = true;
            }
            return true;
        }
        if (arg.find("coverage-include=") == 0 || arg.find("coverage-exclude=") == 0) return true;
        if (arg == "verbose") {
            this->silent = false;
            return true;
        }
        if (arg == "quiet") {
            this->silent = true;
            return true;
        }
        if (arg == "bench") {
            this->run_bench = true;
            return true;
        }
        if (arg == "fuzz") {
            this->run_fuzz = true;
            return true;
        }
        if (arg == "list-test-cases") {
            this->list_test_cases = true;
            return true;
        }
        if (arg == "no-color") {
            this->no_color = true;
#if !defined(ZEROERR_ALWAYS_COLORFUL) && !defined(ZEROERR_DISABLE_COLORFUL)
            disableColorOutput();
#endif
            return true;
        }
        if (arg == "log-to-report") {
            this->log_to_report = true;
            return true;
        }
        if (arg == "help") {
            this->show_help = true;
            return true;
        }
        if (arg.find("list-format=") == 0) {
            this->list_format = arg.substr(12);
            return true;
        }
        if (arg.find("reporters=") == 0) {
            this->reporter_name = arg.substr(10);
            return true;
        }
        if (arg.find("out=") == 0) {
            this->report_output = arg.substr(4);
            if (this->report_output.empty()) {
                std::cerr << "out needs a file path" << std::endl;
                this->invalid_args = true;
            }
            return true;
        }
        // Keep the longest prefixes first. The '='-suffixed comparisons are
        // already unambiguous ("testcase=" != "testcase-exclude="), but a bare
        // prefix check such as `testcase` would swallow `testcase-exclude=...`
        // and parse it as an include filter.
        if (arg.find("testcase-exclude=") == 0) {
            add_regex(filters->name_exclude, arg.substr(17), "--testcase-exclude=");
            return true;
        }
        if (arg.find("testcase=") == 0) {
            add_regex(filters->name, arg.substr(9), "--testcase=");
            return true;
        }
        if (arg.find("file-exclude=") == 0) {
            add_regex(filters->file_exclude, arg.substr(13), "--file-exclude=");
            return true;
        }
        if (arg.find("file=") == 0) {
            add_regex(filters->file, arg.substr(5), "--file=");
            return true;
        }
        if (arg == "zeroerr-timeout-worker") {
            this->timeout_worker = true;
            return true;
        }
        if (arg.find("zeroerr-death-index=") == 0) {
            this->death_index = std::atoi(arg.substr(20).c_str());
            return true;
        }
        std::cerr << "Unknown option: --" << arg << std::endl;
        this->invalid_args = true;
        return false;
    };

    auto parse_pos = [&](const std::vector<zeroerr::String>& args, size_t pos) {
        if (args[pos].size() == 2 && args[pos][0] == '-') {
            return parse_char(args[pos][1]);
        }
        if (args[pos].size() > 2 && args[pos][0] == '-' && args[pos][1] == '-') {
            return parse_token(args[pos].substr(2));
        }
        return false;
    };

    auto args = convert_to_vec();
    coverage_arguments = args;
    for (size_t i = 0; i < args.size(); ++i) parse_pos(args, i);

    binary = argv[0];
    return *this;
}


static zeroerr::String insertIndentation(zeroerr::String str) {
    std::stringstream result;
    std::stringstream ss(str);

    zeroerr::String line;
    while (zeroerr::getline(ss, line)) {
        result << line << std::endl << "    ";
    }

    return result.str();
}

bool UnitTest::run_filter(const TestCase& tc) {
    if (filters == nullptr) return true;
    for (auto& r : filters->name)
        if (!std::regex_match(tc.name.c_str(), r)) return false;
    for (auto& r : filters->name_exclude)
        if (std::regex_match(tc.name.c_str(), r)) return false;
    for (auto& r : filters->file)
        if (!std::regex_match(tc.file.c_str(), r)) return false;
    for (auto& r : filters->file_exclude)
        if (std::regex_match(tc.file.c_str(), r)) return false;
    return true;
}

static bool runOnExecution(const TestCase& tc) {
    for (auto& decorator : tc.decorators) {
        if (decorator->onExecution(tc)) return true;
    }
    return false;
}

static bool runOnFinish(const TestCase& tc, TestContext& ctx) {
    bool contain_changes = false;
    for (auto& decorator : tc.decorators) {
        if (decorator->onFinish(tc, ctx)) {
            contain_changes = true;
        }
    }
    return contain_changes;
}

static float testTimeoutSeconds(const TestCase& tc) {
    float limit = 0.f;
    for (auto* decorator : tc.decorators) {
        if (decorator && decorator->limitSeconds() > limit) limit = decorator->limitSeconds();
    }
    return limit;
}

static std::string regexEscapeExact(const std::string& text) {
    std::string escaped = "^";
    for (char c : text) {
        if (std::strchr(".^$*+?()[]{}|\\", c)) escaped.push_back('\\');
        escaped.push_back(c);
    }
    escaped.push_back('$');
    return escaped;
}

struct IsolatedResult {
    int         exit_code = 1;
    bool        timed_out = false;
    std::string output;
};

#ifdef _WIN32
static std::string quoteWindowsArg(const std::string& arg) {
    std::string quoted = "\"";
    size_t      slashes = 0;
    for (char c : arg) {
        if (c == '\\') {
            ++slashes;
            continue;
        }
        quoted.append(c == '"' ? slashes * 2 + 1 : slashes, '\\');
        quoted += c;
        slashes = 0;
    }
    quoted.append(slashes * 2, '\\');
    return quoted + '"';
}
#endif

static IsolatedResult spawnSelf(const std::vector<std::string>& args, float timeout_seconds,
                                bool capture_stderr) {
    IsolatedResult result;
    if (args.empty()) return result;
#ifdef _WIN32
    SECURITY_ATTRIBUTES inherit{};
    inherit.nLength        = sizeof(inherit);
    inherit.bInheritHandle = TRUE;
    HANDLE read_pipe = nullptr, write_pipe = nullptr;
    if (capture_stderr) {
        if (!CreatePipe(&read_pipe, &write_pipe, &inherit, 0)) return result;
        SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
    }
    std::string command;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i) command.push_back(' ');
        command += quoteWindowsArg(args[i]);
    }
    STARTUPINFOA        startup{};
    PROCESS_INFORMATION process{};
    startup.cb         = sizeof(startup);
    startup.dwFlags    = STARTF_USESTDHANDLES;
    startup.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError  = capture_stderr ? write_pipe : GetStdHandle(STD_ERROR_HANDLE);
    std::vector<char> mutable_command(command.begin(), command.end());
    mutable_command.push_back('\0');
    if (!CreateProcessA(nullptr, mutable_command.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr,
                        &startup, &process)) {
        if (read_pipe) CloseHandle(read_pipe);
        if (write_pipe) CloseHandle(write_pipe);
        return result;
    }
    if (write_pipe) CloseHandle(write_pipe);
    const DWORD wait_ms =
        timeout_seconds > 0.f ? static_cast<DWORD>(timeout_seconds * 1000.f) : INFINITE;
    const DWORD started = GetTickCount();
    while (true) {
        if (capture_stderr && read_pipe) {
            DWORD available = 0;
            while (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
                char  buffer[512];
                DWORD got = 0;
                const DWORD chunk = available < sizeof(buffer) ? available : sizeof(buffer);
                if (!ReadFile(read_pipe, buffer, chunk, &got, nullptr) || got == 0) break;
                result.output.append(buffer, buffer + got);
            }
        }
        const DWORD slice = 20;
        const DWORD waited = WaitForSingleObject(process.hProcess, slice);
        if (waited == WAIT_OBJECT_0) break;
        if (timeout_seconds > 0.f && GetTickCount() - started > wait_ms) {
            result.timed_out = true;
            TerminateProcess(process.hProcess, 1);
            WaitForSingleObject(process.hProcess, INFINITE);
            break;
        }
    }
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    result.exit_code = static_cast<int>(code);
    if (capture_stderr && read_pipe) {
        char  buffer[512];
        DWORD got = 0;
        while (ReadFile(read_pipe, buffer, sizeof(buffer), &got, nullptr) && got > 0)
            result.output.append(buffer, buffer + got);
        CloseHandle(read_pipe);
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return result;
#else
    int pipefd[2] = {-1, -1};
    if (capture_stderr && pipe(pipefd) != 0) return result;
    const pid_t pid = fork();
    if (pid == 0) {
        if (capture_stderr) {
            close(pipefd[0]);
            dup2(pipefd[1], STDERR_FILENO);
            close(pipefd[1]);
        }
        std::vector<char*> argv;
        for (const auto& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    if (pid < 0) {
        if (capture_stderr) {
            close(pipefd[0]);
            close(pipefd[1]);
        }
        return result;
    }
    if (capture_stderr) close(pipefd[1]);
    const auto started = std::chrono::steady_clock::now();
    int        status  = 0;
    while (true) {
        const pid_t waited = waitpid(pid, &status, WNOHANG);
        if (waited == pid) break;
        if (waited < 0 && errno != EINTR) break;
        if (timeout_seconds > 0.f) {
            const double elapsed =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
            if (elapsed > timeout_seconds) {
                kill(pid, SIGKILL);
                waitpid(pid, &status, 0);
                result.timed_out = true;
                break;
            }
        }
        if (capture_stderr) {
            char buffer[512];
            const ssize_t got = read(pipefd[0], buffer, sizeof(buffer));
            if (got > 0) result.output.append(buffer, buffer + got);
        } else {
            usleep(10000);
        }
    }
    if (capture_stderr) {
        char buffer[512];
        ssize_t got = 0;
        while ((got = read(pipefd[0], buffer, sizeof(buffer))) > 0)
            result.output.append(buffer, buffer + got);
        close(pipefd[0]);
    }
    if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) result.exit_code = 128 + WTERMSIG(status);
    return result;
#endif
}

int UnitTest::run() {
    if (show_help) {
        printUsage();
        return 0;
    }
    if (invalid_args) {
        return 1;
    }

    detail::setDeathTestState(binary.c_str(), death_index);

    unsigned types = TestType::test_case;
    if (run_bench) types |= TestType::bench;
    if (run_fuzz) types |= TestType::fuzz_test;
    std::set<TestCase> test_cases = detail::getRegisteredTests(types);

    // Machine-readable listing: one "<name>\t<basename>:<line>" entry per test
    // case on stdout. This is the format consumed by CTest discovery scripts
    // (e.g. EVEngine's cmake/ZeroErrDiscoverTestsImpl.cmake).
    if (list_test_cases && (list_format == "plain" || list_format == "json")) {
        std::ostream* listing = &std::cout;
        std::ofstream listing_file;
        if (!report_output.empty()) {
            listing_file.open(report_output.c_str(), std::ios::out | std::ios::trunc);
            if (!listing_file) {
                std::cerr << "Could not open report output: " << report_output << std::endl;
                return 2;
            }
            listing = &listing_file;
        }
        if (list_format == "json") {
            *listing << "[\n";
            bool first = true;
            for (auto& tc : test_cases) {
                if (!run_filter(tc)) continue;
                if (runOnExecution(tc)) continue;
                if (!first) *listing << ",\n";
                first = false;
                *listing << "  {\"name\":" << jsonEscape(tc.name)
                         << ",\"file\":" << jsonEscape(tc.file)
                         << ",\"line\":" << tc.line << "}";
            }
            *listing << "\n]\n";
        } else {
            for (auto& tc : test_cases) {
                if (!run_filter(tc)) continue;
                if (runOnExecution(tc)) continue;
                *listing << tc.name << '\t' << getFileName(tc.file) << ':' << tc.line << '\n';
            }
        }
        return 0;
    }

    if (run_coverage && !list_test_cases) {
#ifdef ZEROERR_ENABLE_COVERAGE
        try { return coverageCommand(*this); }
        catch (const std::exception& e) {
            std::cerr << "Coverage: " << e.what() << '\n';
            return 2;
        }
#else
        std::cerr << "Configure with Clang and -DZEROERR_ENABLE_COVERAGE=ON, then rerun --coverage.\n";
        return 2;
#endif
    }
#ifndef ZEROERR_ENABLE_COVERAGE
    if (!coverage_output.empty()) {
        std::cerr << "Coverage requires a build with ZEROERR_ENABLE_COVERAGE and Clang instrumentation.\n";
        return 2;
    }
#else
    // Listing must never reset counters or create output files.
    std::unique_ptr<CoverageSession> coverage;
    try {
        coverage.reset(new CoverageSession(list_test_cases ? "" : coverage_output.c_str()));
    } catch (const std::exception& e) {
        std::cerr << "Coverage: " << e.what() << '\n';
        return 2;
    }
    bool coverage_failed = false;
#endif
    if (!report_output.empty()) {
        std::ofstream probe;
        if (!openReportFile(report_output, probe)) {
            std::cerr << "Could not open report output: " << report_output << std::endl;
            return 2;
        }
    }

    IReporter* reporter = IReporter::create(reporter_name, *this);
    if (!reporter) reporter = IReporter::create("console", *this);

    TestContext context(*reporter), sum(*reporter);
    reporter->testStart();
    std::stringbuf new_buf;

    for (auto& tc : test_cases) {
        if (!run_filter(tc)) continue;
        if (runOnExecution(tc)) {
            sum.skipped += 1;
            context.skipped = 1;
            reporter->testCaseStart(tc, new_buf);
            reporter->testCaseEnd(tc, new_buf, context, 3);
            context.reset();
            continue;
        }
        reporter->testCaseStart(tc, new_buf);
        detail::setActiveTestName(tc.name.c_str());
        bool isolate_timeout = false;
        if (!list_test_cases) {
            const float timeout_limit = testTimeoutSeconds(tc);
            isolate_timeout =
                timeout_limit > 0.f && !timeout_worker && death_index < 0
#ifdef ZEROERR_ENABLE_COVERAGE
                && coverage_output.empty() && !run_coverage
#endif
                ;
            auto start = std::chrono::high_resolution_clock::now();
            if (isolate_timeout) {
                // The child also enforces the test timeout. The parent waits a
                // little longer so process startup is not counted as test time.
                IsolatedResult isolated = spawnSelf(
                    {binary.c_str(), std::string("--testcase=") + regexEscapeExact(tc.name.c_str()),
                     "--zeroerr-timeout-worker", "--quiet", "--no-color"},
                    timeout_limit + 2.0f, true);
                auto end = std::chrono::high_resolution_clock::now();
                context.duration.seconds = std::chrono::duration<double>(end - start).count();
                if (!isolated.output.empty()) new_buf.sputn(isolated.output.data(),
                                                            static_cast<std::streamsize>(isolated.output.size()));
                if (isolated.timed_out) {
                    std::ostream err(&new_buf);
                    err << "Timeout: exceeded " << timeout_limit << "s\n";
                    context.failed_as = 1;
                } else if (isolated.exit_code != 0) {
                    context.failed_as = 1;
                } else {
                    context.passed_as = 1;
                }
            } else {
                std::streambuf* orig_buf = std::cerr.rdbuf();
                std::cerr.rdbuf(&new_buf);
                std::cerr << std::endl;
#ifdef ZEROERR_ENABLE_COVERAGE
                coverage->begin();
#endif
                try {
                    tc.func(&context);  // run the test case
                } catch (const AssertionData&) {
                    // Context-free helper assertions must not disappear at the catch.
                    if (context.failed_as == 0) context.failed_as = 1;
                } catch (const FuzzFinishedException&) {
                } catch (const std::exception& e) {
                    std::cerr << e.what() << std::endl;
                    if (context.failed_as == 0) {
                        context.failed_as = 1;
                    }
                }
                auto end         = std::chrono::high_resolution_clock::now();
                context.duration.seconds = std::chrono::duration<double>(end - start).count();
                std::cerr.rdbuf(orig_buf);
            }
        }
        // Isolated workers already enforce the test timeout. Parent wall time
        // includes process startup and must not fail a child that passed.
        const float finished_timeout = testTimeoutSeconds(tc);
        if (!isolate_timeout && finished_timeout > 0.f &&
            context.duration.seconds > finished_timeout && context.failed_as == 0) {
            context.failed_as = 1;
        }
        // Timeout workers report the raw result. The parent applies should_fail
        // and may_fail so those decorators are not inverted twice.
        if (!timeout_worker) runOnFinish(tc, context);
        int type = sum.add(context);
#ifdef ZEROERR_ENABLE_COVERAGE
        if (!list_test_cases) {
            try {
                coverage->end(tc, context, type);
            } catch (const std::exception& e) {
                std::cerr << "Coverage: " << e.what() << '\n';
                coverage_failed = true;
            }
        }
#endif
        reporter->testCaseEnd(tc, new_buf, context, type);
        context.reset();
        new_buf.str("");
    }
    reporter->testEnd(sum);
    delete reporter;
#ifdef ZEROERR_ENABLE_COVERAGE
    try {
        if (!coverage_failed) coverage->finish();
    } catch (const std::exception& e) {
        std::cerr << "Coverage: " << e.what() << '\n';
        coverage_failed = true;
    }
    if (coverage_failed) return 2;
#endif
    return (sum.failed > 0 || sum.failed_as > 0) ? 1 : 0;
}

// sorted by file names and line numbers
bool TestCase::operator<(const TestCase& rhs) const {
    return (file < rhs.file) || (file == rhs.file && line < rhs.line);
}

namespace detail {

std::set<TestCase>& getTestSet(TestType type) {
    static std::set<TestCase> test_set, bench_set, fuzz_set;
    switch (type) {
        case TestType::test_case: return test_set;
        case TestType::bench:     return bench_set;
        case TestType::fuzz_test: return fuzz_set;
        case TestType::sub_case:  return test_set;
    }
    throw std::runtime_error("Invalid test type");
}

static std::set<TestCase> getRegisteredTests(unsigned type) {
    std::set<TestCase> result;
    if (type & TestType::test_case)
        result.insert(getTestSet(test_case).begin(), getTestSet(test_case).end());
    if (type & TestType::bench) result.insert(getTestSet(bench).begin(), getTestSet(bench).end());
    if (type & TestType::fuzz_test)
        result.insert(getTestSet(fuzz_test).begin(), getTestSet(fuzz_test).end());
    return result;
}

regTest::regTest(const TestCase& tc, TestType type) {
    for (auto& decorator : tc.decorators) {
        if (decorator->onStartup(tc)) return;
    }
    getTestSet(type).insert(tc);
}

static std::set<IReporter*>& getRegisteredReporters() {
    static std::set<IReporter*> data;
    return data;
}

regReporter::regReporter(IReporter* reporter) { getRegisteredReporters().insert(reporter); }

}  // namespace detail


class ConsoleReporter : public IReporter {
public:
    std::ofstream file;
    std::ostream& out;

    zeroerr::String getName() const override { return "console"; }

    virtual void testStart() override {
        setlocale(LC_ALL, "en_US.utf8");
        out << "ZeroErr Unit Test" << std::endl;
    }

    virtual void testEnd(const TestContext& sum) override {
        out << "----------------------------------------------------------------"
            << std::endl;
        out << "             " << FgGreen << "PASSED" << Reset << "   |   " << FgYellow
            << "WARNING" << Reset << "   |   " << FgRed << "FAILED" << Reset << "   |   "
            << Dim << "SKIPPED" << Reset << std::endl;
        out << "TEST CASE:   " << std::setw(6) << sum.passed << "       " << std::setw(7)
            << sum.warning << "       " << std::setw(6) << sum.failed << "       "
            << std::setw(7) << sum.skipped << std::endl;
        out << "ASSERTION:   " << std::setw(6) << sum.passed_as << "       " << std::setw(7)
            << sum.warning_as << "       " << std::setw(6) << sum.failed_as << "       "
            << std::setw(7) << sum.skipped_as << std::endl;
    }

    virtual void testCaseStart(const TestCase& tc, std::stringbuf&) override {
        out << "TEST CASE " << Dim << "[" << getFileName(tc.file) << ":" << tc.line << "] "
            << Reset << FgCyan << tc.name << Reset;
    }

    virtual void testCaseEnd(const TestCase&, std::stringbuf& sb, const TestContext&,
                             int type) override {
        if (!(ut.silent && (type == 0 || type == 3)))
            out << "  " << (type == 0 ? "✅" : type == 1 ? "⚠️" : type == 3 ? "⏭️" : "❌")
                << std::endl << insertIndentation(sb.str()) << std::endl;
    }

    virtual void subCaseStart(const TestCase& tc, std::stringbuf&) override {
        out << "SUB CASE " << Dim << "[" << getFileName(tc.file) << ":" << tc.line << "] "
            << Reset << FgCyan << tc.name << Reset << std::endl;
    }

    virtual void subCaseEnd(const TestCase&, std::stringbuf& sb, const TestContext&,
                            int type) override {
        if (!(ut.silent && type == 0)) out << insertIndentation(sb.str()) << std::endl;
    }

    ConsoleReporter(UnitTest& ut)
        : IReporter(ut), out(selectReportStream(ut, file, std::cerr)) {}
};


namespace detail {

// =================================================================================================
// The following code has been taken verbatim from Catch2/include/internal/catch_xmlwriter.h/cpp
// =================================================================================================
class XmlEncode {
public:
    enum ForWhat { ForTextNodes, ForAttributes };
    XmlEncode(const zeroerr::String& str, ForWhat forWhat = ForTextNodes);
    void                 encodeTo(std::ostream& os) const;
    friend std::ostream& operator<<(std::ostream& os, const XmlEncode& xmlEncode);

private:
    zeroerr::String m_str;
    ForWhat     m_forWhat;
};

class XmlWriter {
public:
    class ScopedElement {
    public:
        ScopedElement(XmlWriter* writer);
        ScopedElement(ScopedElement&& other) noexcept;
        ScopedElement& operator=(ScopedElement&& other) noexcept;
        ~ScopedElement();

        ScopedElement& writeText(const zeroerr::String& text, bool indent = true, bool new_line = true);

        template <typename T>
        ScopedElement& writeAttribute(const zeroerr::String& name, const T& attribute) {
            m_writer->writeAttribute(name, attribute);
            return *this;
        }

    private:
        mutable XmlWriter* m_writer = nullptr;
    };

    XmlWriter(std::ostream& os = std::cerr);
    ~XmlWriter();

    XmlWriter(const XmlWriter&)            = delete;
    XmlWriter& operator=(const XmlWriter&) = delete;

    XmlWriter&    startElement(const zeroerr::String& name);
    ScopedElement scopedElement(const zeroerr::String& name);
    XmlWriter&    endElement();

    XmlWriter& writeAttribute(const zeroerr::String& name, const zeroerr::String& attribute);
    XmlWriter& writeAttribute(const zeroerr::String& name, const char* attribute);
    XmlWriter& writeAttribute(const zeroerr::String& name, bool attribute);

    template <typename T>
    XmlWriter& writeAttribute(const zeroerr::String& name, const T& attribute) {
        std::stringstream rss;
        rss << attribute;
        return writeAttribute(name, zeroerr::String(rss.str()));
    }

    XmlWriter& writeText(const zeroerr::String& text, bool indent = true, bool new_line = true);

    void ensureTagClosed(bool new_line = true);
    void writeDeclaration();

private:
    void newlineIfNecessary();

    bool                     m_tagIsOpen    = false;
    bool                     m_needsNewline = false;
    bool                     m_needsIndent  = false;
    std::vector<zeroerr::String> m_tags;
    zeroerr::String              m_indent;
    std::ostream&            m_os;
};

using uchar = unsigned char;

static size_t trailingBytes(unsigned char c) {
    if ((c & 0xE0) == 0xC0) {
        return 2;
    }
    if ((c & 0xF0) == 0xE0) {
        return 3;
    }
    if ((c & 0xF8) == 0xF0) {
        return 4;
    }
    throw std::runtime_error("Invalid multibyte utf-8 start byte encountered");
}

static uint32_t headerValue(unsigned char c) {
    if ((c & 0xE0) == 0xC0) {
        return c & 0x1F;
    }
    if ((c & 0xF0) == 0xE0) {
        return c & 0x0F;
    }
    if ((c & 0xF8) == 0xF0) {
        return c & 0x07;
    }
    throw std::runtime_error("Invalid multibyte utf-8 start byte encountered");
}

static void hexEscapeChar(std::ostream& os, unsigned char c) {
    std::ios_base::fmtflags f(os.flags());
    os << "\\x" << std::uppercase << std::hex << std::setfill('0') << std::setw(2)
       << static_cast<int>(c);
    os.flags(f);
}

XmlEncode::XmlEncode(const zeroerr::String& str, ForWhat forWhat) : m_str(str), m_forWhat(forWhat) {}

void XmlEncode::encodeTo(std::ostream& os) const {
    // Apostrophe escaping not necessary if we always use " to write attributes
    // (see: https://www.w3.org/TR/xml/#syntax)

    for (std::size_t idx = 0; idx < m_str.size(); ++idx) {
        uchar c = m_str[idx];
        switch (c) {
            case '<': os << "&lt;"; break;
            case '&': os << "&amp;"; break;

            case '>':
                // See: https://www.w3.org/TR/xml/#syntax
                if (idx > 2 && m_str[idx - 1] == ']' && m_str[idx - 2] == ']')
                    os << "&gt;";
                else
                    os << c;
                break;

            case '\"':
                if (m_forWhat == ForAttributes)
                    os << "&quot;";
                else
                    os << c;
                break;

            default:
                // Check for control characters and invalid utf-8
                // Escape control characters in standard ascii, see:
                // https://stackoverflow.com/questions/404107/why-are-control-characters-illegal-in-xml-1-0
                if (c < 0x09 || (c > 0x0D && c < 0x20) || c == 0x7F) {
                    hexEscapeChar(os, c);
                    break;
                }

                // Plain ASCII: Write it to stream
                if (c < 0x7F) {
                    os << c;
                    break;
                }

                // UTF-8 territory
                // Check if the encoding is valid and if it is not, hex escape bytes.
                // Important: We do not check the exact decoded values for validity, only the
                // encoding format First check that this bytes is a valid lead byte: This means that
                // it is not encoded as 1111 1XXX Or as 10XX XXXX
                if (c < 0xC0 || c >= 0xF8) {
                    hexEscapeChar(os, c);
                    break;
                }

                auto encBytes = trailingBytes(c);
                // Are there enough bytes left to avoid accessing out-of-bounds memory?
                if (idx + encBytes - 1 >= m_str.size()) {
                    hexEscapeChar(os, c);
                    break;
                }
                // The header is valid, check data
                // The next encBytes bytes must together be a valid utf-8
                // This means: bitpattern 10XX XXXX and the extracted value is sane (ish)
                bool     valid = true;
                uint32_t value = headerValue(c);
                for (std::size_t n = 1; n < encBytes; ++n) {
                    uchar nc = m_str[idx + n];
                    valid &= ((nc & 0xC0) == 0x80);
                    value = (value << 6) | (nc & 0x3F);
                }

                if (
                    // Wrong bit pattern of following bytes
                    (!valid) ||
                    // Overlong encodings
                    (value < 0x80) ||
                    (value < 0x800 &&
                     encBytes > 2) ||  // removed "0x80 <= value &&" because redundant
                    (0x800 < value && value < 0x10000 && encBytes > 3) ||
                    // Encoded value out of range
                    (value >= 0x110000)) {
                    hexEscapeChar(os, c);
                    break;
                }

                // If we got here, this is in fact a valid(ish) utf-8 sequence
                for (std::size_t n = 0; n < encBytes; ++n) {
                    os << m_str[idx + n];
                }
                idx += encBytes - 1;
                break;
        }
    }
}

std::ostream& operator<<(std::ostream& os, const XmlEncode& xmlEncode) {
    xmlEncode.encodeTo(os);
    return os;
}

XmlWriter::ScopedElement::ScopedElement(XmlWriter* writer) : m_writer(writer) {}

XmlWriter::ScopedElement::ScopedElement(ScopedElement&& other) noexcept : m_writer(other.m_writer) {
    other.m_writer = nullptr;
}

XmlWriter::ScopedElement& XmlWriter::ScopedElement::operator=(ScopedElement&& other) noexcept {
    if (m_writer) {
        m_writer->endElement();
    }
    m_writer       = other.m_writer;
    other.m_writer = nullptr;
    return *this;
}

XmlWriter::ScopedElement::~ScopedElement() {
    if (m_writer) m_writer->endElement();
}

XmlWriter::ScopedElement& XmlWriter::ScopedElement::writeText(const zeroerr::String& text, bool indent,
                                                              bool new_line) {
    m_writer->writeText(text, indent, new_line);
    return *this;
}

XmlWriter::XmlWriter(std::ostream& os) : m_os(os) {}

XmlWriter::~XmlWriter() {
    while (!m_tags.empty()) endElement();
}

XmlWriter& XmlWriter::startElement(const zeroerr::String& name) {
    ensureTagClosed();
    newlineIfNecessary();
    m_os << m_indent << '<' << name;
    m_tags.push_back(name);
    m_indent += "  ";
    m_tagIsOpen = true;
    return *this;
}

XmlWriter::ScopedElement XmlWriter::scopedElement(const zeroerr::String& name) {
    ScopedElement scoped(this);
    startElement(name);
    return scoped;
}

XmlWriter& XmlWriter::endElement() {
    newlineIfNecessary();
    m_indent = m_indent.substr(0, m_indent.size() - 2);
    if (m_tagIsOpen) {
        m_os << "/>";
        m_tagIsOpen = false;
    } else {
        if (m_needsIndent)
            m_os << m_indent;
        else
            m_needsIndent = true;
        m_os << "</" << m_tags.back() << ">";
    }
    m_os << std::endl;
    m_tags.pop_back();
    return *this;
}

XmlWriter& XmlWriter::writeAttribute(const zeroerr::String& name, const zeroerr::String& attribute) {
    if (!name.empty() && !attribute.empty())
        m_os << ' ' << name << "=\"" << XmlEncode(attribute, XmlEncode::ForAttributes) << '"';
    return *this;
}

XmlWriter& XmlWriter::writeAttribute(const zeroerr::String& name, const char* attribute) {
    if (!name.empty() && attribute && attribute[0] != '\0')
        m_os << ' ' << name << "=\"" << XmlEncode(attribute, XmlEncode::ForAttributes) << '"';
    return *this;
}

XmlWriter& XmlWriter::writeAttribute(const zeroerr::String& name, bool attribute) {
    m_os << ' ' << name << "=\"" << (attribute ? "true" : "false") << '"';
    return *this;
}

XmlWriter& XmlWriter::writeText(const zeroerr::String& text, bool indent, bool new_line) {
    if (!text.empty()) {
        bool tagWasOpen = m_tagIsOpen;
        ensureTagClosed(new_line);
        if (tagWasOpen && indent) m_os << m_indent;
        m_os << XmlEncode(text);
        m_needsNewline = new_line;
        m_needsIndent  = new_line;
    }
    return *this;
}

void XmlWriter::ensureTagClosed(bool new_line) {
    if (m_tagIsOpen) {
        m_os << ">";
        if (new_line) m_os << std::endl;
        m_tagIsOpen = false;
    }
}

void XmlWriter::writeDeclaration() { m_os << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"; }

void XmlWriter::newlineIfNecessary() {
    if (m_needsNewline) {
        m_os << std::endl;
        m_needsNewline = false;
    }
}

// =================================================================================================
// End of copy-pasted code from Catch
// =================================================================================================
}  // namespace detail

class XmlReporter : public IReporter {
public:
    std::ofstream file;
    std::ostream& out;
    detail::XmlWriter xml;

    struct TestCaseTemp {
        const TestCase* tc;
    };

    std::vector<TestCaseTemp> current;

    virtual zeroerr::String getName() const override { return "xml"; }

    // There are a list of events
    virtual void testStart() override {
        xml.writeDeclaration();
        xml.startElement("ZeroErr")
            .writeAttribute("binary", ut.binary)
            .writeAttribute("version", ZEROERR_VERSION_STR);
        xml.startElement("TestSuite");
    }

    virtual void testCaseStart(const TestCase& tc, std::stringbuf&) override {
        current.push_back({&tc});
        xml.startElement("TestCase")
            .writeAttribute("name", tc.name)
            .writeAttribute("filename", tc.file)
            .writeAttribute("line", tc.line)
            .writeAttribute("skipped", "false");
        if (ut.log_to_report) suspendLog();
    }

    virtual void testCaseEnd(ZEROERR_UNUSED(const TestCase&), std::stringbuf& sb,
                             const TestContext& ctx, int type) override {
        current.pop_back();
        xml.scopedElement("Result")
            .writeAttribute("time", formatSeconds(ctx.duration.count()))
            .writeAttribute("passed", ctx.passed)
            .writeAttribute("warnings", ctx.warning)
            .writeAttribute("failed", ctx.failed)
            .writeAttribute("skipped", type == 3 ? 1 : ctx.skipped)
            .writeAttribute("status", testResultName(type));
        xml.scopedElement("ResultAsserts")
            .writeAttribute("passed", ctx.passed_as)
            .writeAttribute("warnings", ctx.warning_as)
            .writeAttribute("failed", ctx.failed_as)
            .writeAttribute("skipped", ctx.skipped_as);
        xml.scopedElement("Output").writeText(sb.str());

        if (ut.log_to_report) {
            xml.startElement("Log");
            LogIterator begin = LogStream::getDefault().begin();
            LogIterator end   = LogStream::getDefault().end();
            for (auto p = begin; p != end; ++p) {
                xml.startElement("LogEntry")
                    .writeAttribute("function", p->info->function)
                    .writeAttribute("line", p->info->line)
                    .writeAttribute("message", p->info->message)
                    .writeAttribute("category", p->info->category)
                    .writeAttribute("severity", p->info->severity);
                for (auto pair : p->getData()) {
                    xml.scopedElement(pair.first).writeText(pair.second, false, false);
                }
                xml.endElement();
            }
            xml.endElement();
            resumeLog();
        }
        xml.endElement();
    }

    virtual void subCaseStart(const TestCase& tc, std::stringbuf& sb) override {
        testCaseStart(tc, sb);
    }

    virtual void subCaseEnd(const TestCase& tc, std::stringbuf& sb, const TestContext& ctx,
                            int) override {
        testCaseEnd(tc, sb, ctx, 0);
    }

    virtual void testEnd(const TestContext& tc) override {
        xml.endElement();

        xml.startElement("OverallResults")
            .writeAttribute("errors", tc.failed_as)
            .writeAttribute("failures", tc.failed)
            .writeAttribute("tests", tc.passed + tc.failed + tc.warning);
        xml.endElement();

        xml.endElement();
    }

    XmlReporter(UnitTest& ut)
        : IReporter(ut), out(selectReportStream(ut, file, std::cout)), xml(out) {}
};

struct CollectedLog {
    zeroerr::String function;
    unsigned        line = 0;
    zeroerr::String message;
    zeroerr::String category;
    int             severity = 0;
    std::vector<std::pair<zeroerr::String, zeroerr::String> > fields;
};

static std::vector<CollectedLog> snapshotLogs() {
    std::vector<CollectedLog> logs;
    LogIterator begin = LogStream::getDefault().begin();
    LogIterator end   = LogStream::getDefault().end();
    for (auto p = begin; p != end; ++p) {
        CollectedLog entry;
        entry.function = p->info->function;
        entry.line     = p->info->line;
        entry.message  = p->info->message;
        entry.category = p->info->category;
        entry.severity = p->info->severity;
        for (auto pair : p->getData()) entry.fields.push_back(pair);
        logs.push_back(entry);
    }
    return logs;
}

struct CollectedCase {
    zeroerr::String           name;
    zeroerr::String           file;
    unsigned                  line = 0;
    int                       type = 0;
    unsigned                  passed = 0;
    unsigned                  warning = 0;
    unsigned                  failed = 0;
    unsigned                  skipped = 0;
    unsigned                  passed_as = 0;
    unsigned                  warning_as = 0;
    unsigned                  failed_as = 0;
    unsigned                  skipped_as = 0;
    double                    seconds = 0;
    zeroerr::String           output;
    std::vector<CollectedLog> logs;
    std::vector<CollectedCase> subcases;
};

static CollectedCase makeCollectedCase(const TestCase& tc, std::stringbuf& sb,
                                       const TestContext& ctx, int type, bool with_logs) {
    CollectedCase item;
    item.name       = tc.name;
    item.file       = tc.file;
    item.line       = tc.line;
    item.type       = type;
    item.passed     = ctx.passed;
    item.warning    = ctx.warning;
    item.failed     = ctx.failed;
    item.skipped    = type == 3 ? 1 : ctx.skipped;
    item.passed_as  = ctx.passed_as;
    item.warning_as = ctx.warning_as;
    item.failed_as  = ctx.failed_as;
    item.skipped_as = ctx.skipped_as;
    item.seconds    = ctx.duration.count();
    item.output     = sb.str();
    if (with_logs) item.logs = snapshotLogs();
    return item;
}

class JsonReporter : public IReporter {
public:
    std::ofstream              file;
    std::ostream&              out;
    std::vector<CollectedCase> cases;
    std::vector<CollectedCase> stack;

    virtual zeroerr::String getName() const override { return "json"; }

    virtual void testStart() override {}

    virtual void testCaseStart(const TestCase& tc, std::stringbuf&) override {
        CollectedCase item;
        item.name = tc.name;
        item.file = tc.file;
        item.line = tc.line;
        stack.push_back(item);
        if (ut.log_to_report) suspendLog();
    }

    virtual void testCaseEnd(const TestCase& tc, std::stringbuf& sb, const TestContext& ctx,
                             int type) override {
        CollectedCase item = makeCollectedCase(tc, sb, ctx, type, ut.log_to_report);
        if (!stack.empty()) {
            item.subcases = stack.back().subcases;
            stack.pop_back();
        }
        cases.push_back(item);
        if (ut.log_to_report) resumeLog();
    }

    virtual void subCaseStart(const TestCase& tc, std::stringbuf&) override {
        CollectedCase item;
        item.name = tc.name;
        item.file = tc.file;
        item.line = tc.line;
        stack.push_back(item);
    }

    virtual void subCaseEnd(const TestCase& tc, std::stringbuf& sb, const TestContext& ctx,
                            int type) override {
        CollectedCase item = makeCollectedCase(tc, sb, ctx, type, false);
        if (!stack.empty()) {
            item.subcases = stack.back().subcases;
            stack.pop_back();
        }
        if (!stack.empty()) stack.back().subcases.push_back(item);
    }

    void writeLogs(const std::vector<CollectedLog>& logs, const std::string& indent) {
        out << indent << "\"logs\":[";
        for (std::size_t i = 0; i < logs.size(); ++i) {
            if (i) out << ",";
            const CollectedLog& log = logs[i];
            out << "{\"function\":" << jsonEscape(log.function)
                << ",\"line\":" << log.line
                << ",\"message\":" << jsonEscape(log.message)
                << ",\"category\":" << jsonEscape(log.category)
                << ",\"severity\":" << log.severity
                << ",\"fields\":{";
            for (std::size_t j = 0; j < log.fields.size(); ++j) {
                if (j) out << ",";
                out << jsonEscape(log.fields[j].first) << ":"
                    << jsonEscape(log.fields[j].second);
            }
            out << "}}";
        }
        out << "]";
    }

    void writeCase(const CollectedCase& item, const std::string& indent) {
        out << indent << "{\n"
            << indent << "  \"name\":" << jsonEscape(item.name) << ",\n"
            << indent << "  \"file\":" << jsonEscape(item.file) << ",\n"
            << indent << "  \"line\":" << item.line << ",\n"
            << indent << "  \"status\":\"" << testResultName(item.type) << "\",\n"
            << indent << "  \"duration\":" << formatSeconds(item.seconds) << ",\n"
            << indent << "  \"assertions\":{"
            << "\"passed\":" << item.passed_as
            << ",\"warning\":" << item.warning_as
            << ",\"failed\":" << item.failed_as
            << ",\"skipped\":" << item.skipped_as << "},\n"
            << indent << "  \"output\":" << jsonEscape(item.output);
        if (ut.log_to_report) {
            out << ",\n";
            writeLogs(item.logs, indent + "  ");
        }
        if (!item.subcases.empty()) {
            out << ",\n" << indent << "  \"subcases\":[\n";
            for (std::size_t i = 0; i < item.subcases.size(); ++i) {
                if (i) out << ",\n";
                writeCase(item.subcases[i], indent + "    ");
            }
            out << "\n" << indent << "  ]";
        }
        out << "\n" << indent << "}";
    }

    virtual void testEnd(const TestContext& sum) override {
        double total = 0;
        for (std::size_t i = 0; i < cases.size(); ++i) total += cases[i].seconds;
        out << "{\n"
            << "  \"binary\":" << jsonEscape(ut.binary) << ",\n"
            << "  \"version\":" << jsonEscape(ZEROERR_VERSION_STR) << ",\n"
            << "  \"tests\":[\n";
        for (std::size_t i = 0; i < cases.size(); ++i) {
            if (i) out << ",\n";
            writeCase(cases[i], "    ");
        }
        out << "\n  ],\n"
            << "  \"summary\":{"
            << "\"passed\":" << sum.passed
            << ",\"warning\":" << sum.warning
            << ",\"failed\":" << sum.failed
            << ",\"skipped\":" << sum.skipped
            << ",\"assertions\":{"
            << "\"passed\":" << sum.passed_as
            << ",\"warning\":" << sum.warning_as
            << ",\"failed\":" << sum.failed_as
            << ",\"skipped\":" << sum.skipped_as << "}"
            << ",\"duration\":" << formatSeconds(total)
            << "}\n"
            << "}\n";
    }

    JsonReporter(UnitTest& ut)
        : IReporter(ut), out(selectReportStream(ut, file, std::cout)) {}
};

class JunitReporter : public IReporter {
public:
    std::ofstream              file;
    std::ostream&              out;
    std::vector<CollectedCase> cases;

    virtual zeroerr::String getName() const override { return "junit"; }

    virtual void testStart() override {}

    virtual void testCaseStart(const TestCase&, std::stringbuf&) override {
        if (ut.log_to_report) suspendLog();
    }

    virtual void testCaseEnd(const TestCase& tc, std::stringbuf& sb, const TestContext& ctx,
                             int type) override {
        cases.push_back(makeCollectedCase(tc, sb, ctx, type, ut.log_to_report));
        if (ut.log_to_report) resumeLog();
    }

    virtual void subCaseStart(const TestCase&, std::stringbuf&) override {}
    virtual void subCaseEnd(const TestCase&, std::stringbuf&, const TestContext&, int) override {}

    virtual void testEnd(const TestContext& sum) override {
        detail::XmlWriter xml(out);
        double            total = 0;
        for (std::size_t i = 0; i < cases.size(); ++i) total += cases[i].seconds;
        const unsigned tests = sum.passed + sum.warning + sum.failed + sum.skipped;
        xml.writeDeclaration();
        xml.startElement("testsuites")
            .writeAttribute("name", "ZeroErr")
            .writeAttribute("tests", tests)
            .writeAttribute("failures", sum.failed)
            .writeAttribute("errors", 0)
            .writeAttribute("skipped", sum.skipped)
            .writeAttribute("time", formatSeconds(total));
        xml.startElement("testsuite")
            .writeAttribute("name", "ZeroErr")
            .writeAttribute("tests", tests)
            .writeAttribute("failures", sum.failed)
            .writeAttribute("errors", 0)
            .writeAttribute("skipped", sum.skipped)
            .writeAttribute("time", formatSeconds(total));
        for (std::size_t i = 0; i < cases.size(); ++i) {
            const CollectedCase& item = cases[i];
            xml.startElement("testcase")
                .writeAttribute("name", item.name)
                .writeAttribute("classname", getFileName(item.file))
                .writeAttribute("file", item.file)
                .writeAttribute("line", item.line)
                .writeAttribute("time", formatSeconds(item.seconds))
                .writeAttribute("status", testResultName(item.type));
            if (item.type == 2) {
                xml.scopedElement("failure")
                    .writeAttribute("message", "failed")
                    .writeAttribute("type", "AssertionFailure")
                    .writeText(item.output);
            } else if (item.type == 3) {
                xml.scopedElement("skipped");
            }
            if (!item.output.empty() && item.type != 2)
                xml.scopedElement("system-out").writeText(item.output);
            if (ut.log_to_report && !item.logs.empty()) {
                xml.startElement("system-err");
                for (std::size_t j = 0; j < item.logs.size(); ++j) {
                    xml.writeText(item.logs[j].message);
                }
                xml.endElement();
            }
            xml.endElement();
        }
        xml.endElement();
        xml.endElement();
    }

    JunitReporter(UnitTest& ut)
        : IReporter(ut), out(selectReportStream(ut, file, std::cout)) {}
};

class TapReporter : public IReporter {
public:
    std::ofstream file;
    std::ostream& out;
    unsigned      index = 0;

    virtual zeroerr::String getName() const override { return "tap"; }

    virtual void testStart() override { out << "TAP version 13\n"; }

    virtual void testCaseStart(const TestCase&, std::stringbuf&) override {
        if (ut.log_to_report) suspendLog();
    }

    virtual void testCaseEnd(const TestCase& tc, std::stringbuf& sb, const TestContext&,
                             int type) override {
        ++index;
        out << (type == 2 ? "not ok " : "ok ") << index << " - " << tc.name;
        if (type == 3) out << " # SKIP";
        else if (type == 1) out << " # warning";
        out << "\n";
        std::stringstream captured(sb.str());
        zeroerr::String   line;
        while (zeroerr::getline(captured, line)) {
            if (!line.empty()) out << "  # " << line << "\n";
        }
        if (ut.log_to_report) {
            std::vector<CollectedLog> logs = snapshotLogs();
            for (std::size_t i = 0; i < logs.size(); ++i) {
                out << "  # log: " << logs[i].message << "\n";
            }
            resumeLog();
        }
    }

    virtual void subCaseStart(const TestCase&, std::stringbuf&) override {}
    virtual void subCaseEnd(const TestCase&, std::stringbuf&, const TestContext&, int) override {}

    virtual void testEnd(const TestContext&) override { out << "1.." << index << "\n"; }

    TapReporter(UnitTest& ut)
        : IReporter(ut), out(selectReportStream(ut, file, std::cout)) {}
};

IReporter* IReporter::create(const zeroerr::String& name, UnitTest& ut) {
    if (name == "console") return new ConsoleReporter(ut);
    if (name == "xml") return new XmlReporter(ut);
    if (name == "json") return new JsonReporter(ut);
    if (name == "junit") return new JunitReporter(ut);
    if (name == "tap") return new TapReporter(ut);
    return nullptr;
}


class SkipDecorator : public Decorator {
    bool onExecution(const TestCase&) override { return true; }
};

Decorator* skip(bool isSkip) {
    static SkipDecorator skip_dec;
    if (isSkip) return &skip_dec;
    return nullptr;
}

class TimeoutDecorator : public Decorator {
    float timeout;

public:
    TimeoutDecorator() : timeout(0) {}
    TimeoutDecorator(float timeout) : timeout(timeout) {}

    bool onFinish(const TestCase&, TestContext& ctx) override {
        if (timeout > 0.f && ctx.duration.seconds > timeout) {
            std::cerr << FgRed << "Timeout: " << Reset << ctx.duration.count() << "s > " << timeout
                      << "s" << std::endl;
            return true;
        }
        return false;
    }

    float limitSeconds() const override { return timeout; }
};

Decorator* timeout(float timeout) {
    static std::map<float, TimeoutDecorator> timeout_dec;
    if (timeout_dec.find(timeout) == timeout_dec.end()) {
        timeout_dec[timeout] = TimeoutDecorator(timeout);
    }
    return &timeout_dec[timeout];
}

class FailureDecorator : public Decorator {
public:
    enum FailureType { may_fail, should_fail };
    FailureDecorator(FailureType type) : type(type) {}

    bool onFinish(const TestCase&, TestContext& ctx) override {
        if (type == FailureType::may_fail) {
            // Treat failures as warnings so the suite can continue cleanly.
            ctx.warning_as += ctx.failed_as;
            ctx.failed_as = 0;
            ctx.warning += ctx.failed;
            ctx.failed = 0;
            return true;
        }
        if (type == FailureType::should_fail) {
            if (ctx.failed_as > 0 || ctx.failed > 0) {
                ctx.passed_as += ctx.failed_as;
                ctx.failed_as = 0;
                ctx.passed += ctx.failed;
                ctx.failed = 0;
            } else {
                ctx.failed_as = ctx.passed_as > 0 ? ctx.passed_as : 1;
                ctx.passed_as = 0;
                ctx.failed = 1;
                ctx.passed = 0;
            }
            return true;
        }
        return false;
    }

private:
    FailureType type;
};


Decorator* may_fail(bool isMayFail) {
    static FailureDecorator may_fail_dec(FailureDecorator::may_fail);
    if (isMayFail) return &may_fail_dec;
    return nullptr;
}

Decorator* should_fail(bool isShouldFail) {
    static FailureDecorator should_fail_dec(FailureDecorator::should_fail);
    if (isShouldFail) return &should_fail_dec;
    return nullptr;
}


}  // namespace zeroerr

namespace zeroerr {
namespace detail {
namespace {
std::string g_death_binary;
std::string g_active_test;
int         g_death_index = -1;
int         g_death_seen  = 0;

bool deathMatched(const std::string& output, const char* regex, std::string& diagnostic) {
    if (regex == nullptr || regex[0] == '\0') return true;
    try {
        if (std::regex_search(output, std::regex(regex))) return true;
        diagnostic = std::string("stderr did not match regex: ") + regex;
        return false;
    } catch (const std::regex_error& e) {
        diagnostic = std::string("invalid death-test regex: ") + e.what();
        return false;
    }
}

bool childDied(int exit_code, bool signaled) {
#ifdef _WIN32
    (void)signaled;
    // 42 means the statement returned without dying.
    return exit_code != 0 && exit_code != 42;
#else
    return signaled || exit_code != 0;
#endif
}
}  // namespace

void setDeathTestState(const char* binary, int death_index) {
    g_death_binary = binary ? binary : "";
    g_death_index  = death_index;
    g_death_seen   = 0;
}

void setActiveTestName(const char* name) {
    g_active_test = name ? name : "";
    // Death-test indexes are counted inside one test case. The Windows child
    // reruns only that case, so the parent must restart the count as well.
    g_death_seen  = 0;
}

bool runDeathTest(const TestCallback<>& statement, const char* message_regex,
                  zeroerr::String& diagnostic) {
#ifdef _WIN32
    if (g_death_index >= 0) {
        const int current = g_death_seen++;
        if (current != g_death_index) return true;
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        try {
            statement();
        } catch (...) {
        }
        std::_Exit(42);
    }
    if (g_death_binary.empty() || g_active_test.empty()) {
        diagnostic = "death test requires a running test binary";
        return false;
    }
    const int index = g_death_seen++;
    IsolatedResult isolated = spawnSelf(
        {g_death_binary, std::string("--testcase=") + regexEscapeExact(g_active_test),
         std::string("--zeroerr-death-index=") + std::to_string(index), "--zeroerr-timeout-worker",
         "--quiet", "--no-color"},
        10.f, true);
    std::string message;
    if (isolated.timed_out) {
        diagnostic = "death test timed out";
        return false;
    }
    const bool died = childDied(isolated.exit_code, false);
    if (!died) {
        diagnostic = isolated.exit_code == 42 ? "statement returned without dying"
                                              : "statement exited successfully";
        return false;
    }
    if (!deathMatched(isolated.output, message_regex, message)) {
        diagnostic = message.c_str();
        return false;
    }
    return true;
#else
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        diagnostic = "could not create death-test pipe";
        return false;
    }
    std::fflush(nullptr);
    const pid_t pid = fork();
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        try {
            statement();
        } catch (...) {
        }
        _exit(0);
    }
    close(pipefd[1]);
    if (pid < 0) {
        close(pipefd[0]);
        diagnostic = "could not fork death test";
        return false;
    }
    std::string output;
    char        buffer[512];
    ssize_t     got = 0;
    while ((got = read(pipefd[0], buffer, sizeof(buffer))) > 0) output.append(buffer, buffer + got);
    close(pipefd[0]);
    int   status = 0;
    pid_t waited;
    do { waited = waitpid(pid, &status, 0); } while (waited < 0 && errno == EINTR);
    const bool signaled = WIFSIGNALED(status);
    const int  code     = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    std::string message;
    if (!childDied(code, signaled)) {
        diagnostic = "statement returned without dying";
        return false;
    }
    if (!deathMatched(output, message_regex, message)) {
        diagnostic = message.c_str();
        return false;
    }
    return true;
#endif
}
}  // namespace detail
}  // namespace zeroerr


#ifndef ZEROERR_NO_MAIN
int main(int argc, const char** argv) {
    return zeroerr::UnitTest().parseArgs(argc, argv).run();
}
#endif

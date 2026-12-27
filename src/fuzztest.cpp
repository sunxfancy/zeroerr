#include "zeroerr/fuzztest.h"
#include "zeroerr/assert.h"
#include "zeroerr/log.h"

#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#ifdef ZEROERR_ENABLE_FUZZING
extern "C" int LLVMFuzzerRunDriver(int* argc, char*** argv,
                                   int (*user_callback)(const uint8_t* data, size_t size));

extern "C" size_t LLVMFuzzerCustomMutator(uint8_t* data, size_t size, size_t max_size,
                                          unsigned int seed);
#endif

namespace zeroerr {
#ifdef ZEROERR_ENABLE_FUZZING
static IFuzzTest* current_fuzz_test = nullptr;
#endif

std::vector<zeroerr::String> ListCorpusFiles(const zeroerr::String& dir) {
    std::vector<zeroerr::String> files;
#if defined(_WIN32)
    zeroerr::String pattern = dir;
    if (!pattern.empty() && pattern.back() != '\\' && pattern.back() != '/') pattern += "\\*";
    else
        pattern += "*";
    WIN32_FIND_DATAA data;
    HANDLE           handle = FindFirstFileA(pattern.c_str(), &data);
    if (handle == INVALID_HANDLE_VALUE) return files;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        zeroerr::String path = dir;
        if (!path.empty() && path.back() != '\\' && path.back() != '/') path += "\\";
        path += data.cFileName;
        files.push_back(path);
    } while (FindNextFileA(handle, &data));
    FindClose(handle);
#else
    DIR* directory = opendir(dir.c_str());
    if (!directory) return files;
    while (dirent* entry = readdir(directory)) {
        if (entry->d_name[0] == '.' &&
            (entry->d_name[1] == 0 || (entry->d_name[1] == '.' && entry->d_name[2] == 0)))
            continue;
        zeroerr::String path = dir;
        if (!path.empty() && path.back() != '/') path += "/";
        path += entry->d_name;
        struct stat info;
        if (stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) continue;
        files.push_back(path);
    }
    closedir(directory);
#endif
    return files;
}

}  // namespace zeroerr

#ifdef ZEROERR_ENABLE_FUZZING
size_t LLVMFuzzerCustomMutator(uint8_t* data, size_t size, size_t max_size, unsigned int seed) {
    if (zeroerr::current_fuzz_test == nullptr) return size;
    const zeroerr::String mutated_data =
        zeroerr::current_fuzz_test->MutateData(data, size, max_size, seed);
    if (mutated_data.size() > max_size) {
        WARN("Mutated data is larger than the limit({limit}). Returning the original data ({ori})",
             max_size, size);
        return size;
    }
    memcpy(data, mutated_data.data(), mutated_data.size());
    return mutated_data.size();
}
#endif

namespace zeroerr {

zeroerr::String& LastFuzzFailureCorpusStorage() {
    static zeroerr::String corpus;
    return corpus;
}

void RunFuzzTest(IFuzzTest& fuzz_test, int seed, int runs, int max_len, int timeout,
                 int len_control, const char* corpus_dir) {
#ifdef ZEROERR_ENABLE_FUZZING
    current_fuzz_test = &fuzz_test;
    int             argc = corpus_dir && corpus_dir[0] ? 7 : 6;
    zeroerr::String argv_storage[7] = {
        "fuzztest",
        "-max_len=" + std::to_string(max_len),
        "-timeout=" + std::to_string(timeout),
        "-runs=" + std::to_string(runs),
        "-seed=" + std::to_string(seed),
        "-len_control=" + std::to_string(len_control),
        corpus_dir ? corpus_dir : "",
    };
    std::vector<char*> argv_c(static_cast<size_t>(argc));
    for (int i = 0; i < argc; i++) {
        argv_c[static_cast<size_t>(i)] = const_cast<char*>(argv_storage[i].c_str());
    }
    char** argv_ptr = argv_c.data();
    LOG("Running fuzz test");

    try {
        LLVMFuzzerRunDriver(&argc, &argv_ptr,
                            [](const uint8_t* data, size_t size) -> int {
                                LOG("Running RunOneTime");
                                if (current_fuzz_test->should_stop()) {
                                    throw FuzzFinishedException();
                                }
                                current_fuzz_test->RunOneTime(data, size);
                                return 0;
                            });
    } catch (const FuzzFinishedException&) {
    }

    current_fuzz_test = nullptr;
#else
    (void)seed;
    (void)max_len;
    (void)timeout;
    (void)len_control;
    (void)corpus_dir;
    // Built-in driver used when libFuzzer is not linked. The domain runner in
    // FuzzTestWithDomain::Run already covers this path; keep a deterministic
    // fallback for direct RunFuzzTest callers.
    Rng rng(static_cast<uint64_t>(seed));
    while (runs-- > 0 && !fuzz_test.should_stop()) {
        uint8_t data[8];
        for (int i = 0; i < 8; ++i) data[i] = static_cast<uint8_t>(rng());
        fuzz_test.RunOneTime(data, sizeof(data));
    }
#endif
}

}  // namespace zeroerr

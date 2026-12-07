#include "system/AtomicFile.h"
#include <cstdlib>
#include <string>
#include <utility>
#ifdef _WIN32
#include <cerrno>
#include <fcntl.h>
#include <io.h>
#include <random>
#include <share.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

#ifdef _WIN32
static constexpr int kTempAttempts = 32;

static std::string temporarySuffix() {
    return std::to_string(std::random_device{}());
}
#endif

fs::path createTemporaryDirectory(const char *prefix) {
    auto parent = fs::temp_directory_path();
#ifdef _WIN32
    for (int attempt = 0; attempt < kTempAttempts; ++attempt) {
        auto path = parent / (std::string(prefix) + "-" + temporarySuffix());
        std::error_code error;
        if (fs::create_directory(path, error))
            return path;
        if (error && error != std::errc::file_exists)
            break;
    }
    return {};
#else
    auto pattern = (parent / (std::string(prefix) + "-XXXXXX")).native();
    return mkdtemp(pattern.data()) ? fs::path(pattern) : fs::path();
#endif
}

AtomicFile::~AtomicFile() {
    if (file)
        std::fclose(file);
    discard();
}

void AtomicFile::discard() {
    if (!temporary.empty()) {
        std::error_code error;
        fs::remove(temporary, error);
        if (!error)
            temporary.clear();
    }
}

std::FILE *AtomicFile::open(const fs::path &path) {
    if (path.empty() || !temporary.empty())
        return nullptr;
    destination = path;
#ifdef _WIN32
    for (int attempt = 0; attempt < kTempAttempts; ++attempt) {
        auto name = path.parent_path() / (".battlechess-" + temporarySuffix());
        int fd;
        const auto error = _wsopen_s(&fd, name.c_str(), _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY,
                                     _SH_DENYRW, _S_IREAD | _S_IWRITE);
        if (error == EEXIST)
            continue;
        if (error)
            return nullptr;
        temporary = std::move(name);
        file = _fdopen(fd, "wb");
        if (!file) {
            _close(fd);
            discard();
        }
        return file;
    }
#else
    auto name = (path.parent_path() / ".battlechess-XXXXXX").native();
    const int fd = mkstemp(name.data());
    if (fd >= 0) {
        temporary = std::move(name);
        file = fdopen(fd, "wb");
        if (!file) {
            close(fd);
            discard();
        }
    }
#endif
    return file;
}

bool AtomicFile::commit() {
    if (!file)
        return false;
    const bool written = !std::ferror(file);
    const bool closed = std::fclose(std::exchange(file, nullptr)) == 0;
    if (written && closed) {
#ifdef _WIN32
        const bool replaced = MoveFileExW(temporary.c_str(), destination.c_str(),
                                          MOVEFILE_REPLACE_EXISTING) != 0;
#else
        std::error_code error;
        fs::rename(temporary, destination, error);
        const bool replaced = !error;
#endif
        if (replaced) {
            temporary.clear();
            return true;
        }
    }
    discard();
    return false;
}

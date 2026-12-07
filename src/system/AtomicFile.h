#ifndef BC_ATOMIC_FILE_H
#define BC_ATOMIC_FILE_H

#include <cstdio>
#include <filesystem>

class AtomicFile {
  public:
    AtomicFile() = default;
    ~AtomicFile();
    AtomicFile(const AtomicFile &) = delete;
    AtomicFile &operator=(const AtomicFile &) = delete;

    std::FILE *open(const std::filesystem::path &path);
    bool commit();

  private:
    std::filesystem::path destination, temporary;
    std::FILE *file = nullptr;

    void discard();
};

std::filesystem::path createTemporaryDirectory(const char *prefix);

#endif

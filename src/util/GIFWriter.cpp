#include "util/GIFWriter.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <stdexcept>
#include <utility>
#include <unistd.h>

namespace {
    constexpr int kMinCodeSize = 8;
    constexpr int kMaxCodeSize = 12;
    constexpr int kClearCode = 1 << kMinCodeSize, kEndCode = kClearCode + 1;
    constexpr int kMaxCodes = 1 << kMaxCodeSize;
    constexpr int kHashSize = 5003; // Prime larger than kMaxCodes, as in classic LZW compressors.
    // GIF delays are 16-bit hundredths of a second.
    constexpr int kMaxDelay = 65535;

    /* Packs variable-width LZW codes least-significant bit first into 255-byte sub-blocks. */
    class CodePacker {
      public:
        explicit CodePacker(std::FILE *out) : out(out) {
        }

        void put(int code, int bits) {
            accumulator |= uint32_t(code) << used;
            used += bits;
            while (used >= 8) {
                byte(uint8_t(accumulator & 0xff));
                accumulator >>= 8;
                used -= 8;
            }
        }

        void finish() {
            if (used)
                byte(uint8_t(accumulator & 0xff));
            flushBlock();
            std::fputc(0, out); // Block terminator.
        }

      private:
        std::FILE *out;
        uint32_t accumulator = 0;
        int used = 0;
        std::array<char, 255> block{};
        int blockSize = 0;

        void byte(uint8_t value) {
            block[size_t(blockSize++)] = char(value);
            if (blockSize == 255)
                flushBlock();
        }

        void flushBlock() {
            if (!blockSize)
                return;
            std::fputc(char(blockSize), out);
            std::fwrite(block.data(), 1, blockSize, out);
            blockSize = 0;
        }
    };

    class LZWEncoder {
      public:
        explicit LZWEncoder(std::FILE *out) : packer(out) {
            std::fputc(char(kMinCodeSize), out);
        }

        void encode(const std::vector<uint8_t> &indices) {
            clearDictionary();
            if (!indices.empty()) {
                int prefix = indices.front();
                for (size_t i = 1; i < indices.size(); ++i)
                    prefix = extendPrefix(prefix, indices[i]);
                packer.put(prefix, codeSize);
            }
            packer.put(kEndCode, codeSize);
            packer.finish();
        }

      private:
        CodePacker packer;
        std::array<int32_t, kHashSize> keys;
        std::array<uint16_t, kHashSize> codes;
        int codeSize = kMinCodeSize + 1;
        int nextCode = kEndCode + 1;

        void clearDictionary() {
            packer.put(kClearCode, codeSize);
            keys.fill(-1);
            codeSize = kMinCodeSize + 1;
            nextCode = kEndCode + 1;
        }

        size_t findSlot(int prefix, int symbol, int32_t key) const {
            size_t slot = ((uint32_t(symbol) << 4) ^ uint32_t(prefix)) % kHashSize;
            size_t step = slot ? kHashSize - slot : 1;
            while (keys[slot] >= 0 && keys[slot] != key)
                slot = (slot + kHashSize - step) % kHashSize;
            return slot;
        }

        int extendPrefix(int prefix, int symbol) {
            int32_t key = (prefix << 8) | symbol;
            size_t slot = findSlot(prefix, symbol, key);
            if (keys[slot] == key)
                return codes[slot];

            packer.put(prefix, codeSize);
            if (nextCode == kMaxCodes) {
                clearDictionary();
            } else {
                keys[slot] = key;
                codes[slot] = uint16_t(nextCode);
                // Decoders widen codes once the next code no longer fits in the current size.
                if (nextCode++ == (1 << codeSize) && codeSize < kMaxCodeSize)
                    ++codeSize;
            }
            return symbol;
        }
    };
} // namespace

GIFWriter::~GIFWriter() {
    if (out)
        std::fclose(out);
    if (!temporary.empty())
        std::remove(temporary.c_str());
}

bool GIFWriter::open(const std::filesystem::path &path, int frameWidth, int frameHeight) {
    if (out || !temporary.empty() || frameWidth < 1 || frameHeight < 1 ||
        frameWidth > 65535 || frameHeight > 65535)
        return false;
    destination = path.string();
    auto name = (path.parent_path() / ".battlechess-gif-XXXXXX").string();
    const int fd = mkstemp(name.data());
    if (fd < 0)
        return false;
    out = fdopen(fd, "wb");
    if (!out) {
        ::close(fd);
        std::remove(name.c_str());
        return false;
    }
    temporary = std::move(name);
    width = frameWidth;
    height = frameHeight;
    written = 0;
    pending.clear();
    previous.clear();
    writeHeader();
    return !std::ferror(out);
}

void GIFWriter::writeWord(int value) {
    std::fputc(char(value & 0xff), out);
    std::fputc(char((value >> 8) & 0xff), out);
}

void GIFWriter::writeHeader() {
    std::fwrite("GIF89a", 1, 6, out);
    writeWord(width);
    writeWord(height);
    std::fputc(char(0xf7), out); // Global color table of 256 entries, 8 bits per channel.
    std::fputc(0, out);          // Background color index.
    std::fputc(0, out);          // Square pixels.
    for (int level = 0; level < 256; ++level)
        for (int channel = 0; channel < 3; ++channel)
            std::fputc(char(level), out);
    // NETSCAPE2.0 application extension: loop forever.
    std::fputc(char(0x21), out);
    std::fputc(char(0xff), out);
    std::fputc(11, out);
    std::fwrite("NETSCAPE2.0", 1, 11, out);
    std::fputc(3, out);
    std::fputc(1, out);
    writeWord(0);
    std::fputc(0, out);
}

void GIFWriter::addFrame(const std::vector<uint8_t> &gray, int delayCentiseconds) {
    if (!out || gray.size() != size_t(width) * height)
        throw std::invalid_argument("Invalid GIF frame");
    if (std::ferror(out))
        throw std::runtime_error("Unable to write GIF frame");
    delayCentiseconds = std::clamp(delayCentiseconds, 0, kMaxDelay);
    if (gray == pending && pendingDelay + delayCentiseconds <= kMaxDelay) {
        pendingDelay += delayCentiseconds;
        return;
    }
    writePendingFrame();
    pending = gray;
    pendingDelay = delayCentiseconds;
}

void GIFWriter::writePendingFrame() {
    if (pending.empty())
        return;
    writeFrameControl();
    writeImage(changedBounds());
    previous.swap(pending);
    pending.clear();
    ++written;
}

GIFWriter::Rectangle GIFWriter::changedBounds() const {
    if (previous.empty())
        return {0, 0, width, height};
    Rectangle bounds{width, height, 0, 0};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            size_t index = size_t(y) * width + x;
            if (pending[index] == previous[index])
                continue;
            bounds.left = std::min(bounds.left, x);
            bounds.top = std::min(bounds.top, y);
            bounds.right = std::max(bounds.right, x + 1);
            bounds.bottom = std::max(bounds.bottom, y + 1);
        }
    }
    // Keep one pixel when only the delay changed.
    if (bounds.right <= bounds.left)
        return {0, 0, 1, 1};
    return bounds;
}

void GIFWriter::writeFrameControl() {
    // Graphic control extension: leave the frame in place for the next one, no transparency.
    std::fputc(char(0x21), out);
    std::fputc(char(0xf9), out);
    std::fputc(4, out);
    std::fputc(char(1 << 2), out);
    writeWord(pendingDelay);
    std::fputc(0, out);
    std::fputc(0, out);
}

void GIFWriter::writeImage(const Rectangle &bounds) {
    std::fputc(char(0x2c), out);
    writeWord(bounds.left);
    writeWord(bounds.top);
    writeWord(bounds.right - bounds.left);
    writeWord(bounds.bottom - bounds.top);
    std::fputc(0, out);
    std::vector<uint8_t> region;
    region.reserve(size_t(bounds.right - bounds.left) * (bounds.bottom - bounds.top));
    for (int y = bounds.top; y < bounds.bottom; ++y) {
        auto row = pending.begin() + size_t(y) * width;
        region.insert(region.end(), row + bounds.left, row + bounds.right);
    }
    LZWEncoder encoder(out);
    encoder.encode(region);
}

bool GIFWriter::close() {
    if (!out)
        return false;
    writePendingFrame();
    std::fputc(0x3b, out);
    const bool wrote = !std::ferror(out);
    const bool closed = std::fclose(out) == 0;
    out = nullptr;
    if (!wrote || !closed || std::rename(temporary.c_str(), destination.c_str()) != 0)
        return false;
    temporary.clear();
    return true;
}

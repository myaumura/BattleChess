#include "features/gif/GIFWriter.h"
#include <algorithm>
#include <array>
#include <stdexcept>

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
        explicit CodePacker(std::ofstream &out) : out(out) {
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
            out.put(0); // Block terminator.
        }

      private:
        std::ofstream &out;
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
            out.put(char(blockSize));
            out.write(block.data(), blockSize);
            blockSize = 0;
        }
    };

    class LZWEncoder {
      public:
        explicit LZWEncoder(std::ofstream &out) : packer(out) {
            out.put(char(kMinCodeSize));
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

bool GIFWriter::open(const std::filesystem::path &path, int frameWidth, int frameHeight) {
    if (out.is_open() || frameWidth < 1 || frameHeight < 1 ||
        frameWidth > 65535 || frameHeight > 65535)
        return false;
    width = frameWidth;
    height = frameHeight;
    written = 0;
    pending.clear();
    previous.clear();
    out.open(path, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    writeHeader();
    return bool(out);
}

void GIFWriter::writeWord(int value) {
    out.put(char(value & 0xff));
    out.put(char((value >> 8) & 0xff));
}

void GIFWriter::writeHeader() {
    out.write("GIF89a", 6);
    writeWord(width);
    writeWord(height);
    out.put(char(0xf7)); // Global color table of 256 entries, 8 bits per channel.
    out.put(0);          // Background color index.
    out.put(0);          // Square pixels.
    for (int level = 0; level < 256; ++level)
        for (int channel = 0; channel < 3; ++channel)
            out.put(char(level));
    // NETSCAPE2.0 application extension: loop forever.
    out.put(char(0x21));
    out.put(char(0xff));
    out.put(11);
    out.write("NETSCAPE2.0", 11);
    out.put(3);
    out.put(1);
    writeWord(0);
    out.put(0);
}

void GIFWriter::addFrame(const std::vector<uint8_t> &gray, int delayCentiseconds) {
    if (!out.is_open() || gray.size() != size_t(width) * height)
        throw std::invalid_argument("Invalid GIF frame");
    if (!out)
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
    out.put(char(0x21));
    out.put(char(0xf9));
    out.put(4);
    out.put(char(1 << 2));
    writeWord(pendingDelay);
    out.put(0);
    out.put(0);
}

void GIFWriter::writeImage(const Rectangle &bounds) {
    out.put(char(0x2c));
    writeWord(bounds.left);
    writeWord(bounds.top);
    writeWord(bounds.right - bounds.left);
    writeWord(bounds.bottom - bounds.top);
    out.put(0);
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
    writePendingFrame();
    out.put(char(0x3b));
    out.close();
    return !out.fail();
}

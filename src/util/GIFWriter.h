#ifndef BC_GIF_WRITER_H
#define BC_GIF_WRITER_H

#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

/* Native animated GIF89a encoder; no original entry point. Frames are 8-bit grayscale.
 * Identical consecutive frames are merged into one longer frame, and each written frame
 * stores only the rectangle that changed since the previous one. */
class GIFWriter {
  public:
    GIFWriter() = default;
    ~GIFWriter();
    GIFWriter(const GIFWriter &) = delete;
    GIFWriter &operator=(const GIFWriter &) = delete;

    bool open(const std::filesystem::path &path, int width, int height);

    /* gray holds width * height luminance bytes; delay is in hundredths of a second. */
    void addFrame(const std::vector<uint8_t> &gray, int delayCentiseconds);

    /* Commit the finished GIF. The destination is left intact if export fails. */
    bool close();

    int framesWritten() const {
        return written;
    }

  private:
    struct Rectangle {
        int left;
        int top;
        int right;
        int bottom;
    };

    std::FILE *out = nullptr;
    std::string destination, temporary;
    int width = 0, height = 0, written = 0;
    std::vector<uint8_t> previous, pending;
    int pendingDelay = 0;

    void writeWord(int value);
    void writeHeader();
    void writePendingFrame();
    Rectangle changedBounds() const;
    void writeFrameControl();
    void writeImage(const Rectangle &bounds);
};

#endif

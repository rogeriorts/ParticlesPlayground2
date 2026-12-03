#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

// Writes an MP4 video (H.264) with Windows Media Foundation, the video encoder built into
// Windows 10 and 11: no extra library, and the files play in the Windows Media Player, the
// Films & TV app, VLC and browsers. (VTK's FFmpeg writer can only be built by vcpkg together
// with every other VTK module, and its Ogg Theora writer gave files that players showed
// badly.)
//
// Frames are RGB, 3 bytes per pixel, rows from the bottom of the picture to the top (the order
// of VTK images). The width must be a multiple of 16 and the height of 2 (H.264 works in blocks
// of 16 pixels and with 4:2:0 color).
class Mp4Writer
{
  public:
    Mp4Writer();
    Mp4Writer(const Mp4Writer &) = delete;
    Mp4Writer &operator=(const Mp4Writer &) = delete;
    Mp4Writer(Mp4Writer &&) = delete;
    Mp4Writer &operator=(Mp4Writer &&) = delete;
    // Finishes the file if it is still open (errors are ignored there: call close() to see them)
    ~Mp4Writer();

    // Creates (or replaces) the file. Throws std::runtime_error if it cannot be written, the
    // size is not a multiple of 16 by a multiple of 2, or the rate is not above 0.
    void open(const std::filesystem::path &path, int width, int height, int frames_per_second);
    [[nodiscard]] bool is_open() const;

    // Adds one frame of width x height x 3 bytes (RGB, bottom row first). Throws
    // std::runtime_error if the file is not open, the size is wrong or it cannot be encoded.
    void add_frame(const std::vector<std::uint8_t> &rgb);
    [[nodiscard]] std::size_t get_frame_count() const
    {
        return frame_count;
    }

    // Finishes the file (the H.264 encoder flushes its last frames). A video without frames
    // cannot be finished: its file is deleted. Throws std::runtime_error if it cannot be
    // written. Does nothing if the file is not open.
    void close();

    // The bits per second the encoder aims at: about 0.4 bit per pixel and frame, at least
    // 2 Mbit/s, so the particles stay sharp
    [[nodiscard]] static std::uint32_t bit_rate(int width, int height, int frames_per_second);

  private:
    struct Session; // the Media Foundation objects (only in the .cpp, so no Windows header here)
    std::unique_ptr<Session> session;
    std::filesystem::path file_path;
    int frame_width{0};
    int frame_height{0};
    int rate{0};
    std::size_t frame_count{0};
};

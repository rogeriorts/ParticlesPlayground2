#include <postprocessor/mp4_writer.h>

// Windows Media Foundation (windows.h first, without its min and max macros)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;

namespace
{
constexpr LONGLONG hundred_nanoseconds_per_second = 10000000;

void check(HRESULT result, const char *what)
{
    if (FAILED(result))
    {
        std::ostringstream message;
        message << "video: " << what << " (error 0x" << std::hex << std::uppercase
                << static_cast<unsigned long>(result) << ")";
        throw std::runtime_error(message.str());
    }
}

// A video media type of the size and rate of the file
ComPtr<IMFMediaType> video_type(const GUID &subtype, int width, int height, int frames_per_second)
{
    ComPtr<IMFMediaType> type;
    check(MFCreateMediaType(&type), "cannot create a media type");
    check(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "cannot set the media type");
    check(type->SetGUID(MF_MT_SUBTYPE, subtype), "cannot set the format");
    check(type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive),
          "cannot set progressive frames");
    check(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32>(width),
                             static_cast<UINT32>(height)),
          "cannot set the frame size");
    check(MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, static_cast<UINT32>(frames_per_second),
                              1),
          "cannot set the frame rate");
    check(MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1),
          "cannot set square pixels");
    return type;
}
} // namespace

// Starts COM and Media Foundation, and stops them when it goes away
class MediaFoundationStartup
{
  public:
    MediaFoundationStartup()
        // RPC_E_CHANGED_MODE: COM was already started in another mode on this thread, fine
        : com_started(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    {
        const HRESULT started = MFStartup(MF_VERSION);
        if (FAILED(started))
        {
            if (com_started)
            {
                CoUninitialize();
            }
            check(started, "cannot start Media Foundation");
        }
    }
    MediaFoundationStartup(const MediaFoundationStartup &) = delete;
    MediaFoundationStartup &operator=(const MediaFoundationStartup &) = delete;
    MediaFoundationStartup(MediaFoundationStartup &&) = delete;
    MediaFoundationStartup &operator=(MediaFoundationStartup &&) = delete;
    ~MediaFoundationStartup()
    {
        (void)MFShutdown();
        if (com_started)
        {
            CoUninitialize();
        }
    }

  private:
    bool com_started{false};
};

// The objects of an open file. The writer is declared after the startup, so it is released
// before Media Foundation stops.
struct Mp4Writer::Session
{
    MediaFoundationStartup startup;
    ComPtr<IMFSinkWriter> writer;
    DWORD stream{0};
};

Mp4Writer::Mp4Writer() = default;

Mp4Writer::~Mp4Writer()
{
    try
    {
        close();
    }
    catch (...) // NOLINT(bugprone-empty-catch): a destructor must not throw
    {
    }
}

bool Mp4Writer::is_open() const
{
    return session != nullptr;
}

std::uint32_t Mp4Writer::bit_rate(int width, int height, int frames_per_second)
{
    constexpr double bits_per_pixel_and_frame = 0.4;
    constexpr double smallest = 2e6;
    const double bits =
        static_cast<double>(width) * height * frames_per_second * bits_per_pixel_and_frame;
    return static_cast<std::uint32_t>(std::max(bits, smallest));
}

void Mp4Writer::open(const std::filesystem::path &path, int width, int height,
                     int frames_per_second)
{
    if (width <= 0 || height <= 0 || (width % 16) != 0 || (height % 2) != 0)
    {
        throw std::runtime_error("video: the frame size must be a multiple of 16 by a multiple "
                                 "of 2");
    }
    if (frames_per_second <= 0)
    {
        throw std::runtime_error("video: the rate must be greater than 0 frames per second");
    }
    close();
    auto new_session = std::make_unique<Session>();

    // The software H.264 encoder: the same result on every computer
    ComPtr<IMFAttributes> attributes;
    check(MFCreateAttributes(&attributes, 1), "cannot create the writer settings");
    check(attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE),
          "cannot set the writer settings");
    const HRESULT created = MFCreateSinkWriterFromURL(path.wstring().c_str(), nullptr,
                                                      attributes.Get(), &new_session->writer);
    if (FAILED(created))
    {
        throw std::runtime_error("video: cannot write the file " + path.string());
    }

    // Out: H.264; in: RGB32 (B, G, R, X), bottom row first (a negative stride)
    ComPtr<IMFMediaType> const output =
        video_type(MFVideoFormat_H264, width, height, frames_per_second);
    check(output->SetUINT32(MF_MT_AVG_BITRATE, bit_rate(width, height, frames_per_second)),
          "cannot set the bit rate");
    check(new_session->writer->AddStream(output.Get(), &new_session->stream),
          "the H.264 encoder of Windows is not available");
    ComPtr<IMFMediaType> const input =
        video_type(MFVideoFormat_RGB32, width, height, frames_per_second);
    check(input->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(-(width * 4))),
          "cannot set the row order");
    check(new_session->writer->SetInputMediaType(new_session->stream, input.Get(), nullptr),
          "the H.264 encoder does not take these frames");
    check(new_session->writer->BeginWriting(), "cannot start writing");

    session = std::move(new_session);
    file_path = path;
    frame_width = width;
    frame_height = height;
    rate = frames_per_second;
    frame_count = 0;
}

void Mp4Writer::add_frame(const std::vector<std::uint8_t> &rgb)
{
    if (session == nullptr)
    {
        throw std::runtime_error("video: no file is open");
    }
    const auto pixels =
        static_cast<std::size_t>(frame_width) * static_cast<std::size_t>(frame_height);
    if (rgb.size() != pixels * 3)
    {
        throw std::runtime_error("video: the frame does not have the size of the video");
    }
    const auto bytes = static_cast<DWORD>(pixels * 4);
    ComPtr<IMFMediaBuffer> buffer;
    check(MFCreateMemoryBuffer(bytes, &buffer), "cannot create a frame buffer");
    BYTE *data = nullptr;
    check(buffer->Lock(&data, nullptr, nullptr), "cannot fill a frame buffer");
    for (std::size_t pixel = 0; pixel < pixels; ++pixel) // RGB to B, G, R, X
    {
        data[(pixel * 4) + 0] = rgb[(pixel * 3) + 2]; // NOLINT: raw buffer of Media Foundation
        data[(pixel * 4) + 1] = rgb[(pixel * 3) + 1]; // NOLINT
        data[(pixel * 4) + 2] = rgb[(pixel * 3) + 0]; // NOLINT
        data[(pixel * 4) + 3] = 0xFF;                 // NOLINT
    }
    check(buffer->Unlock(), "cannot fill a frame buffer");
    check(buffer->SetCurrentLength(bytes), "cannot fill a frame buffer");

    ComPtr<IMFSample> sample;
    check(MFCreateSample(&sample), "cannot create a frame");
    check(sample->AddBuffer(buffer.Get()), "cannot create a frame");
    const LONGLONG duration = hundred_nanoseconds_per_second / rate;
    check(sample->SetSampleTime(static_cast<LONGLONG>(frame_count) * duration),
          "cannot set the time of a frame");
    check(sample->SetSampleDuration(duration), "cannot set the duration of a frame");
    check(session->writer->WriteSample(session->stream, sample.Get()), "cannot encode a frame");
    ++frame_count;
}

void Mp4Writer::close()
{
    if (session == nullptr)
    {
        return;
    }
    const std::unique_ptr<Session> closing = std::move(session); // closed even on error
    if (frame_count == 0)
    {
        // Media Foundation cannot finish a video without frames: no file is left instead
        closing->writer.Reset();
        std::error_code ignored;
        std::filesystem::remove(file_path, ignored);
        return;
    }
    check(closing->writer->Finalize(), "cannot finish the file");
}

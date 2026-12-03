// Windows Media Foundation, to read the videos back as a player would (windows.h first, without
// its min and max macros)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <cstdint>
#include <filesystem>
#include <postprocessor/mp4_writer.h>
#include <postprocessor/particles_playground_post_processor.h>
#include <stdexcept>
#include <string>
#include <vector>

// this include must be the last one
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;
using Microsoft::WRL::ComPtr;

namespace
{
fs::path scratch_file(const std::string &name)
{
    const fs::path folder = fs::temp_directory_path() / "ppg2_video";
    fs::create_directories(folder);
    const fs::path path = folder / name;
    fs::remove(path);
    return path;
}

// What a player finds in an MP4 file
struct DecodedVideo
{
    int frames{0};
    int width{0};
    int height{0};
    double top_brightness{0};    // of the upper half of the first frame, from 0 to 255
    double bottom_brightness{0}; // of its lower half
};

// Reads the whole file with the Media Foundation source reader, frames converted to RGB32
DecodedVideo decode(const fs::path &path)
{
    const bool com_started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    REQUIRE(SUCCEEDED(MFStartup(MF_VERSION)));
    DecodedVideo video;
    {
        ComPtr<IMFAttributes> attributes;
        REQUIRE(SUCCEEDED(MFCreateAttributes(&attributes, 1)));
        REQUIRE(SUCCEEDED(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE)));
        ComPtr<IMFSourceReader> reader;
        REQUIRE(SUCCEEDED(
            MFCreateSourceReaderFromURL(path.wstring().c_str(), attributes.Get(), &reader)));
        const auto stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
        ComPtr<IMFMediaType> wanted;
        REQUIRE(SUCCEEDED(MFCreateMediaType(&wanted)));
        REQUIRE(SUCCEEDED(wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)));
        REQUIRE(SUCCEEDED(wanted->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32)));
        REQUIRE(SUCCEEDED(reader->SetCurrentMediaType(stream, nullptr, wanted.Get())));
        ComPtr<IMFMediaType> current;
        REQUIRE(SUCCEEDED(reader->GetCurrentMediaType(stream, &current)));
        UINT32 width = 0;
        UINT32 height = 0;
        REQUIRE(SUCCEEDED(MFGetAttributeSize(current.Get(), MF_MT_FRAME_SIZE, &width, &height)));
        video.width = static_cast<int>(width);
        video.height = static_cast<int>(height);
        // Row order of the decoded frames: a negative stride is bottom row first
        LONG stride = 0;
        UINT32 stored_stride = 0;
        if (SUCCEEDED(current->GetUINT32(MF_MT_DEFAULT_STRIDE, &stored_stride)))
        {
            stride = static_cast<LONG>(stored_stride);
        }
        else
        {
            REQUIRE(SUCCEEDED(
                MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1, width, &stride)));
        }

        while (true)
        {
            DWORD flags = 0;
            ComPtr<IMFSample> sample;
            REQUIRE(SUCCEEDED(reader->ReadSample(stream, 0, nullptr, &flags, nullptr, &sample)));
            if ((flags & static_cast<DWORD>(MF_SOURCE_READERF_ENDOFSTREAM)) != 0)
            {
                break;
            }
            if (sample == nullptr)
            {
                continue;
            }
            if (video.frames == 0)
            {
                ComPtr<IMFMediaBuffer> buffer;
                REQUIRE(SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)));
                BYTE *data = nullptr;
                REQUIRE(SUCCEEDED(buffer->Lock(&data, nullptr, nullptr)));
                double first_half = 0; // the rows first in memory
                double second_half = 0;
                for (UINT32 row = 0; row < height; ++row)
                {
                    double sum = 0;
                    for (UINT32 column = 0; column < width; ++column)
                    {
                        const BYTE *pixel = data + (((row * width) + column) * 4); // NOLINT
                        sum += (pixel[0] + pixel[1] + pixel[2]) / 3.0;             // NOLINT
                    }
                    (row < height / 2 ? first_half : second_half) += sum;
                }
                (void)buffer->Unlock();
                const double half_pixels = width * (height / 2.0);
                const bool top_first = stride > 0;
                video.top_brightness = (top_first ? first_half : second_half) / half_pixels;
                video.bottom_brightness = (top_first ? second_half : first_half) / half_pixels;
            }
            ++video.frames;
        }
    }
    (void)MFShutdown();
    if (com_started)
    {
        CoUninitialize();
    }
    return video;
}

// A frame of width x height, RGB bottom row first: black below, white above
std::vector<std::uint8_t> black_below_white_above(int width, int height)
{
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(width) * height * 3, 0);
    for (std::size_t index = rgb.size() / 2; index < rgb.size(); ++index)
    {
        rgb.at(index) = 255;
    }
    return rgb;
}

Real3 vector(Real x, Real y, Real z)
{
    Real3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

// An off-screen post processor of this size showing one particle
void show_one_particle(ParticlesPlaygroundPostProcessor &post_processor, int width, int height)
{
    post_processor.get_render_window()->SetOffScreenRendering(1);
    post_processor.get_render_window()->SetSize(width, height);
    QuantitiesManager quantities;
    quantities.set_scope_size(QuantityScope::particle_data, 1);
    quantities.enable_quantity_and_copy_from_source(
        Quantity::particle_positions, std::vector<Real3>{vector(0, 0, 0)}, RunMode::cpu);
    post_processor.set_particles(quantities);
}
} // namespace

TEST_CASE("an MP4 file holds the frames, the right way up, as a player reads them")
{
    const fs::path path = scratch_file("frames.mp4");
    {
        Mp4Writer writer;
        writer.open(path, 128, 96, 10); // the H.264 encoder of Windows refuses tiny frames
        for (int frame = 0; frame < 5; ++frame)
        {
            writer.add_frame(black_below_white_above(128, 96));
        }
        CHECK(writer.get_frame_count() == 5);
        writer.close();
    }
    const DecodedVideo video = decode(path);
    CHECK(video.frames == 5);
    CHECK(video.width == 128);
    CHECK(video.height == 96);
    CHECK(video.top_brightness > 200);   // white above
    CHECK(video.bottom_brightness < 60); // black below
}

TEST_CASE("the MP4 writer refuses wrong uses")
{
    Mp4Writer writer;
    CHECK_THROWS_WITH(writer.add_frame({1, 2, 3}), ContainsSubstring("no file is open"));
    CHECK_THROWS_WITH(writer.open(scratch_file("bad.mp4"), 100, 96, 10),
                      ContainsSubstring("multiple of 16"));
    CHECK_THROWS_AS(writer.open(scratch_file("bad.mp4"), 128, 95, 10), std::runtime_error);
    CHECK_THROWS_AS(writer.open(scratch_file("bad.mp4"), 128, 96, 0), std::runtime_error);
    const fs::path size_path = scratch_file("size.mp4");
    writer.open(size_path, 128, 96, 10);
    CHECK_THROWS_WITH(writer.add_frame({1, 2, 3}), ContainsSubstring("size of the video"));
    writer.close();
    CHECK(!fs::exists(size_path)); // no frame: no file
    writer.close();                // nothing open: nothing happens
    CHECK(Mp4Writer::bit_rate(1920, 1080, 10) > Mp4Writer::bit_rate(64, 32, 10));
}

TEST_CASE("the post processor records the 3D view into an MP4 video")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_one_particle(post_processor, 320, 240);
    const fs::path path = scratch_file("view.mp4");
    post_processor.start_recording(path, 5);
    CHECK(post_processor.is_recording());
    post_processor.record_frame();
    post_processor.record_frame();
    post_processor.record_frame();
    CHECK(post_processor.finish_recording() == 3);
    CHECK(!post_processor.is_recording());

    // A player finds the 3 frames of the view, and they are not black: the view is light gray
    const DecodedVideo video = decode(path);
    CHECK(video.frames == 3);
    CHECK(video.width == 320);
    CHECK(video.height == 240);
    CHECK(video.top_brightness > 150);
}

TEST_CASE("a view of any size is recorded, cut to a multiple of 16 by an even height")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_one_particle(post_processor, 333, 245); // 245: not a multiple of 16 once cut
    const fs::path path = scratch_file("odd.mp4");
    post_processor.start_recording(path, 10);
    post_processor.record_frame();
    CHECK(post_processor.finish_recording() == 1);
    const DecodedVideo video = decode(path);
    CHECK(video.frames == 1);
    CHECK(video.width == 320);
    CHECK(video.height == 244);
}

TEST_CASE("recording refuses wrong uses")
{
    ParticlesPlaygroundPostProcessor post_processor;
    show_one_particle(post_processor, 64, 48);
    CHECK_THROWS_WITH(post_processor.record_frame(), ContainsSubstring("not recording"));
    CHECK_THROWS_AS(post_processor.start_recording(scratch_file("rate.mp4"), 0),
                    std::runtime_error);
    CHECK(post_processor.finish_recording() == 0); // not recording: nothing happens
}

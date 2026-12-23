#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <numeric>
#include <span>
#include <vector>
#include <gtest/gtest.h>
#include <napalm/gen/programs/numbers.h>
#include <napalm/napalm.h>
#include "reflection.h"

namespace
{
using napalm::ImgRegion;

struct DestroyContext
{
    void operator()(napalm::Context * context) const { napalm::destroyContext(context); }
};
using ContextPtr = std::unique_ptr<napalm::Context, DestroyContext>;

ContextPtr context(std::filesystem::path cache = {})
{
    return ContextPtr(napalm::createContext("Vulkan", {.cache_folder = std::move(cache)}));
}

std::vector<uint8_t> values(size_t count)
{
    std::vector<uint8_t> values(count);
    for (size_t i = 0; i < count; ++i)
        values[i] = uint8_t(i * 7 + i / 251);
    return values;
}
}

TEST(Vulkan, BuffersKeepDataThatIsLargerThanTheStagingMemory)
{
    const ContextPtr gpu = context();
    const std::vector<uint8_t> data = values((size_t(33) << 20) + 5);
    const std::unique_ptr<napalm::Buffer> buffer(gpu->createBuffer(data.size()));
    buffer->write(data.data());
    std::vector<uint8_t> back(data.size());
    buffer->read(back.data());
    EXPECT_TRUE(back == data);
    back.resize(3);
    buffer->read(back.data(), data.size() - 3, 3);
    EXPECT_TRUE(std::ranges::equal(back, std::span(data).last(3)));
    EXPECT_THROW(buffer->read(back.data(), data.size() - 2, 3), napalm::Error);
}

TEST(Vulkan, ImagesKeepTheirRowsAndLayers)
{
    const ContextPtr gpu = context();
    const napalm::ImgFormat format(napalm::IMG_CHANNEL_FORMAT_R, napalm::DATA_TYPE_UNORM_INT8, napalm::IMAGE_TYPE_IMAGE3D);
    const std::unique_ptr<napalm::Img> image(gpu->createImg(format, ImgRegion(13, 7, 5)));
    const std::vector<uint8_t> data = values(13 * 7 * 5);
    image->write(data.data());
    std::vector<uint8_t> back(data.size());
    image->read(back.data());
    EXPECT_TRUE(back == data);
    uint8_t part[2 * 3];
    image->read(part, ImgRegion(11, 4, 3), ImgRegion(2, 3, 1));
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 2; ++x)
            EXPECT_EQ(part[y * 2 + x], data[(3 * 7 + 4 + y) * 13 + 11 + x]);
    EXPECT_THROW(image->read(part, ImgRegion(12, 4, 3), ImgRegion(2, 3, 1)), napalm::Error);
}

TEST(Vulkan, KernelsSeeTheResultsOfEarlierKernels)
{
    const auto folder = std::filesystem::temp_directory_path() / "napalm_pipelines";
    std::filesystem::remove_all(folder);
    for (int run = 0; run < 2; ++run)
    {
        const ContextPtr gpu = context(folder);
        napalm::gen::numbers program(*napalm::ProgramStore::create(gpu.get()));
        const std::unique_ptr<napalm::Buffer> first(gpu->createBuffer(1000)), second(gpu->createBuffer(1000));
        const std::vector<uint8_t> data = values(1000);
        first->write(data.data());
        for (int i = 0; i < 300; ++i)
        {
            program("add")(0, ImgRegion(1000).getBlocks(64), ImgRegion(64), *first, *second, 1000, uint8_t(1));
            program("add")(0, ImgRegion(1000).getBlocks(16), ImgRegion(16), *second, *first, 1000, uint8_t(2));
        }
        std::vector<uint8_t> back(1000);
        first->read(back.data());
        for (size_t i = 0; i < data.size(); ++i)
            ASSERT_EQ(back[i], uint8_t(data[i] + 900));
        gpu->finish(0);
    }
    EXPECT_FALSE(std::filesystem::is_empty(folder));
    std::filesystem::remove_all(folder);
}

TEST(Vulkan, KernelsReadAndWriteImages)
{
    const ContextPtr gpu = context();
    napalm::gen::numbers program(*napalm::ProgramStore::create(gpu.get()));
    const napalm::ImgFormat format(napalm::IMG_CHANNEL_FORMAT_RGBA, napalm::DATA_TYPE_UNORM_INT16);
    const std::unique_ptr<napalm::Img> source(gpu->createImg(format, ImgRegion(20, 9))), target(gpu->createImg(format, ImgRegion(20, 9)));
    std::vector<uint16_t> data(20 * 9 * 4), back(data.size());
    std::iota(data.begin(), data.end(), uint16_t(60000));
    source->write(data.data());
    program("swapSides")(0, ImgRegion(20, 9).getBlocks(8, 8), ImgRegion(8, 8), *source, *target);
    target->read(back.data());
    for (int y = 0; y < 9; ++y)
        for (int x = 0; x < 80; ++x)
            ASSERT_EQ(back[y * 80 + x], data[y * 80 + (19 - x / 4) * 4 + x % 4]);
}

TEST(Vulkan, WrongCallsAreErrors)
{
    const ContextPtr gpu = context();
    napalm::gen::numbers program(*napalm::ProgramStore::create(gpu.get()));
    const std::unique_ptr<napalm::Buffer> buffer(gpu->createBuffer(1024));
    const std::unique_ptr<napalm::Img> image(gpu->createImg({}, ImgRegion(4, 4)));
    napalm::Kernel & kernel = program("addToEach");
    EXPECT_THROW(kernel(0, ImgRegion(1), ImgRegion(16), *image, 1), napalm::Error);
    EXPECT_THROW(kernel(0, ImgRegion(1), ImgRegion(16), *buffer, 1.0), napalm::Error);
    EXPECT_THROW(kernel(0, ImgRegion(1), ImgRegion(16), *buffer), napalm::Error);
    EXPECT_THROW(kernel(0, ImgRegion(1), ImgRegion(1 << 20), *buffer, 1), napalm::Error);
    EXPECT_THROW(program("missing"), napalm::Error);
    const int too_wide = gpu->getDevice().max_image_width + 1;
    EXPECT_THROW(gpu->createImg({}, ImgRegion(too_wide, 1)), napalm::Error);
    EXPECT_THROW(gpu->createImg({}, ImgRegion(0, 1)), napalm::Error);
}

TEST(Reflection, RefusesDamagedPrograms)
{
    const std::vector<uint32_t> empty, other(20, 7), damaged{0x07230203, 0x00010300, 0, 10, 0, 0x00050011};
    EXPECT_THROW(napalm::vulkan::reflect(empty), napalm::Error);
    EXPECT_THROW(napalm::vulkan::reflect(other), napalm::Error);
    EXPECT_THROW(napalm::vulkan::reflect(damaged), napalm::Error);
}

#include <vector>
#include <gtest/gtest.h>
#include <napalm/device.h>
#include <napalm/error.h>

namespace
{
using napalm::DeviceInfo;
using napalm::DeviceType;

const napalm::DeviceRequirements NEEDS{16200, 256};

DeviceInfo device(int32_t platform, DeviceType type, uint64_t memory = 1000)
{
    DeviceInfo info;
    info.id = {platform, 0};
    info.type = type;
    info.name = "device " + std::to_string(platform);
    info.is_available = info.has_images = info.has_compiler = true;
    info.global_memory = memory;
    info.local_memory = 32768;
    info.max_work_group_size = 256;
    return info;
}

int32_t choice(const std::vector<DeviceInfo> & devices)
{
    return napalm::chooseDevice(devices, NEEDS).id.platform;
}
}

TEST(ChooseDevice, TakesTheGraphicsCardFirst)
{
    DeviceInfo integrated = device(1, DeviceType::Gpu, 9000);
    integrated.shares_memory_with_cpu = true;
    const DeviceInfo cpu = device(0, DeviceType::Cpu, 99000);
    const DeviceInfo card = device(2, DeviceType::Gpu);
    EXPECT_EQ(choice({cpu, integrated, card}), 2);
    EXPECT_EQ(choice({cpu, integrated}), 1);
    EXPECT_EQ(choice({cpu}), 0);
    EXPECT_EQ(choice({cpu, device(3, DeviceType::Other)}), 3);
}

TEST(ChooseDevice, TakesTheOneWithMoreMemoryBetweenEqualOnes)
{
    EXPECT_EQ(choice({device(0, DeviceType::Gpu, 2), device(1, DeviceType::Gpu, 4), device(2, DeviceType::Gpu, 4)}), 1);
}

TEST(ChooseDevice, SkipsDevicesThatCannotRunTheKernels)
{
    const DeviceInfo good = device(9, DeviceType::Cpu);
    std::vector<DeviceInfo> bad(5, device(0, DeviceType::Gpu));
    bad[0].is_available = false;
    bad[1].has_images = false;
    bad[2].has_compiler = false;
    bad[3].local_memory = 16199;
    bad[4].max_work_group_size = 255;
    for (const DeviceInfo & info : bad)
    {
        EXPECT_NE(napalm::whyUnusable(info, NEEDS), "");
        EXPECT_EQ(choice({info, good}), 9);
    }
}

TEST(ChooseDevice, NamesTheReasonWhenNothingFits)
{
    DeviceInfo small = device(0, DeviceType::Gpu);
    small.local_memory = 1;
    try
    {
        choice({small});
        FAIL();
    }
    catch (const napalm::Error & error)
    {
        EXPECT_NE(std::string(error.what()).find("device 0: it has too little local memory"), std::string::npos);
    }
    EXPECT_THROW(choice({}), napalm::Error);
}

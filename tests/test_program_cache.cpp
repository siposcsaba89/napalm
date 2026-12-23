#include <format>
#include <fstream>
#include <random>
#include <gtest/gtest.h>
#include <napalm/program_cache.h>

namespace fs = std::filesystem;

namespace
{
class ProgramCacheTest : public testing::Test
{
protected:
    ProgramCacheTest() : folder(fs::temp_directory_path() / std::format("napalm_{:08x}", std::random_device()())) {}
    ~ProgramCacheTest() override { fs::remove_all(folder); }

    fs::path onlyFile() const
    {
        EXPECT_EQ(std::distance(fs::directory_iterator(folder), {}), 1);
        return fs::directory_iterator(folder)->path();
    }

    const fs::path folder;
    const std::string binary = std::string("a\0b\r\n\x1a", 6) + std::string(5000, 'x');
};
}

TEST_F(ProgramCacheTest, ReturnsWhatWasSaved)
{
    const napalm::ProgramCache cache(folder / "new" / "folder");
    EXPECT_FALSE(cache.load("tone", "key"));
    cache.save("tone", "key", binary);
    EXPECT_EQ(cache.load("tone", "key"), binary);
    cache.save("tone", "key", "other");
    EXPECT_EQ(cache.load("tone", "key"), "other");
}

TEST_F(ProgramCacheTest, AnotherKeyIsAnotherProgram)
{
    const napalm::ProgramCache cache(folder);
    cache.save("tone", "driver 1", binary);
    EXPECT_FALSE(cache.load("tone", "driver 2"));
    EXPECT_FALSE(cache.load("colour", "driver 1"));
}

TEST_F(ProgramCacheTest, IgnoresDamagedFiles)
{
    const napalm::ProgramCache cache(folder);
    cache.save("tone", "key", binary);
    const fs::path file = onlyFile();
    fs::resize_file(file, fs::file_size(file) - 1);
    EXPECT_FALSE(cache.load("tone", "key"));
    fs::resize_file(file, 0);
    EXPECT_FALSE(cache.load("tone", "key"));
    cache.save("tone", "key", binary);
    EXPECT_EQ(cache.load("tone", "key"), binary);
}

TEST_F(ProgramCacheTest, WorksWithoutAFolder)
{
    const napalm::ProgramCache off{{}};
    off.save("tone", "key", binary);
    EXPECT_FALSE(off.load("tone", "key"));

    fs::create_directories(folder);
    std::ofstream(folder / "file") << "x";
    const napalm::ProgramCache blocked(folder / "file");
    blocked.save("tone", "key", binary);
    EXPECT_FALSE(blocked.load("tone", "key"));
}

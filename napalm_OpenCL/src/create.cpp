#include <napalm/opencl/create.h>
#include <napalm/opencl/opencl_context.h>
#include "cl_utils.h"
#include <cstring>

NAPALM_OPENCL_EXPORT napalm::Context * createContextOpenCL(const napalm::ContextOptions & options)
{
    return new napalm::cl::OpenCLContext(options);
}

NAPALM_OPENCL_EXPORT void listDevicesOpenCL(std::vector<napalm::DeviceInfo> & devices)
{
    const std::vector<cl_platform_id> platforms = napalm::cl::listPlatforms();
    for (size_t i = 0; i < platforms.size(); ++i)
    {
        const std::vector<cl_device_id> ids = napalm::cl::listDevices(platforms[i]);
        for (size_t j = 0; j < ids.size(); ++j)
        {
            devices.push_back(napalm::cl::describeDevice(ids[j]));
            devices.back().id = {int32_t(i), int32_t(j)};
        }
    }
}

NAPALM_OPENCL_EXPORT napalm::PlatformAndDeviceInfo * getPlatformAndDeviceInfoOpenCL()
{
    napalm::PlatformAndDeviceInfo * ret2 = new napalm::PlatformAndDeviceInfo();
    napalm::PlatformAndDeviceInfo & ret = *ret2;
    const std::vector<cl_platform_id> platform_ids = napalm::cl::listPlatforms();
    const size_t num_platform = platform_ids.size();
    if (num_platform > 0)
    {
        ret.num_platforms = int32_t(num_platform);
        ret.platforms = new char*[num_platform];
        ret.num_devices = new int32_t[num_platform];
        ret.device_names = new char**[num_platform];

        for (size_t i = 0; i < platform_ids.size(); ++i)
        {
            std::string platform_name =
                napalm::cl::getPlatformInfo(platform_ids, int(i), CL_PLATFORM_VENDOR).c_str() + std::string(" Version:") +
                napalm::cl::getPlatformInfo(platform_ids, int(i), CL_PLATFORM_VERSION);
            ret.platforms[i] = new char[platform_name.size() + 1];
#ifdef WIN32
            strcpy_s(ret.platforms[i], platform_name.size() + 1, platform_name.c_str());
#else
            std::strcpy(ret.platforms[i], platform_name.c_str());
#endif
            const std::vector<cl_device_id> devices = napalm::cl::listDevices(platform_ids[i]);
            const size_t num_devices = devices.size();
            ret.num_devices[i] = int32_t(num_devices);
            ret.device_names[i] = nullptr;
            if (num_devices > 0)
            {
                ret.device_names[i] = new char*[num_devices];
                for (size_t j = 0; j < devices.size(); ++j)
                {
                    std::string dev_name = napalm::cl::getDevInfo(devices, int(j), CL_DEVICE_NAME);
                    ret.device_names[i][j] = new char[dev_name.size() + 1];
#ifdef WIN32
                    strcpy_s(ret.device_names[i][j], dev_name.size() + 1, dev_name.c_str());
#else
                    std::strcpy(ret.device_names[i][j], dev_name.c_str());
#endif

                }
            }
        }
        
    }
    return ret2;
}

NAPALM_OPENCL_EXPORT void destroyPlatformAndDeviceInfoOpenCL(napalm::PlatformAndDeviceInfo * dev_info)
{
    return delete dev_info;
}

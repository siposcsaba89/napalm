#pragma once
#include <napalm/opencl/napalm_OpenCL_export.h>
#include <napalm/napalm.h>
extern "C" {
    NAPALM_OPENCL_EXPORT napalm::Context * createContextOpenCL(const napalm::ContextOptions & options);
    NAPALM_OPENCL_EXPORT void listDevicesOpenCL(std::vector<napalm::DeviceInfo> & devices);

    NAPALM_OPENCL_EXPORT napalm::PlatformAndDeviceInfo * getPlatformAndDeviceInfoOpenCL();
    NAPALM_OPENCL_EXPORT void destroyPlatformAndDeviceInfoOpenCL(napalm::PlatformAndDeviceInfo* dev_info);
}

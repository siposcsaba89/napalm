#include "cl_utils.h"
#include <string>
// Newer Khronos headers define CL_UNORM_INT24 in cl_gl.h (cl_khr_gl_depth_images)
#include <CL/cl_gl.h>
#ifndef CL_UNORM_INT24
#define CL_UNORM_INT24 0x10DF
#endif
#include <fstream>
#include <streambuf>

std::string napalm::cl::getPlatformInfo(const std::vector<cl_platform_id>& platform_ids, int platform_id, int info_name)
{
    return getPlatformInfo(platform_ids[platform_id], info_name);
}

std::string napalm::cl::getPlatformInfo(cl_platform_id platform_id, int info_name)
{
    size_t info_size = 0;
    clGetPlatformInfo(platform_id, info_name, 0, nullptr, &info_size);
    std::string str;
    str.resize(info_size);
    clGetPlatformInfo(platform_id, info_name, info_size, &str[0], nullptr);
    while (!str.empty() && (str.back() == '\0' || str.back() == ' '))
        str.pop_back();
    return str;
}

std::string napalm::cl::getDevInfo(const std::vector<cl_device_id>& dev_ids, int dev_id, int info_name)
{
    return getDevInfo(dev_ids[dev_id], info_name);
}

std::string napalm::cl::getDevInfo(cl_device_id dev_id, int info_name)
{
    size_t info_size = 0;
    clGetDeviceInfo(dev_id, info_name, 0, nullptr, &info_size);
    std::string str;
    str.resize(info_size);
    clGetDeviceInfo(dev_id, info_name, info_size, &str[0], nullptr);
    while (!str.empty() && (str.back() == '\0' || str.back() == ' '))
        str.pop_back();
    return str;
}

void napalm::cl::handleError(cl_int err, const std::string & msg)
{
    if (err != CL_SUCCESS)
        throw Error(msg + ": OpenCL error " + std::to_string(err), err);
}

std::vector<cl_platform_id> napalm::cl::listPlatforms()
{
    cl_uint count = 0;
    if (clGetPlatformIDs(0, nullptr, &count) != CL_SUCCESS || count == 0)
        return {};
    std::vector<cl_platform_id> platforms(count);
    handleError(clGetPlatformIDs(count, platforms.data(), nullptr), "OpenCL platform list");
    return platforms;
}

std::vector<cl_device_id> napalm::cl::listDevices(cl_platform_id platform)
{
    cl_uint count = 0;
    if (clGetDeviceIDs(platform, CL_DEVICE_TYPE_ALL, 0, nullptr, &count) != CL_SUCCESS || count == 0)
        return {};
    std::vector<cl_device_id> devices(count);
    handleError(clGetDeviceIDs(platform, CL_DEVICE_TYPE_ALL, count, devices.data(), nullptr), "OpenCL device list");
    return devices;
}

cl_device_id napalm::cl::findDevice(DeviceId id)
{
    const std::vector<cl_platform_id> platforms = listPlatforms();
    if (id.platform < 0 || id.platform >= int32_t(platforms.size()))
        throw Error("there is no OpenCL platform " + std::to_string(id.platform));
    const std::vector<cl_device_id> devices = listDevices(platforms[id.platform]);
    if (id.device < 0 || id.device >= int32_t(devices.size()))
        throw Error("there is no OpenCL device " + std::to_string(id.device));
    return devices[id.device];
}

namespace
{
template <typename T>
T deviceValue(cl_device_id device, cl_device_info name)
{
    T value{};
    clGetDeviceInfo(device, name, sizeof(value), &value, nullptr);
    return value;
}
}

napalm::DeviceInfo napalm::cl::describeDevice(cl_device_id device)
{
    const auto platform = deviceValue<cl_platform_id>(device, CL_DEVICE_PLATFORM);
    const auto type = deviceValue<cl_device_type>(device, CL_DEVICE_TYPE);
    DeviceInfo info;
    info.type = type & CL_DEVICE_TYPE_GPU ? DeviceType::Gpu : type & CL_DEVICE_TYPE_CPU ? DeviceType::Cpu : DeviceType::Other;
    info.name = getDevInfo(device, CL_DEVICE_NAME);
    info.platform_vendor = getPlatformInfo(platform, CL_PLATFORM_VENDOR);
    info.platform_version = getPlatformInfo(platform, CL_PLATFORM_VERSION);
    info.device_version = getDevInfo(device, CL_DEVICE_VERSION);
    info.language_version = getDevInfo(device, CL_DEVICE_OPENCL_C_VERSION);
    info.driver_version = getDevInfo(device, CL_DRIVER_VERSION);
    info.is_available = deviceValue<cl_bool>(device, CL_DEVICE_AVAILABLE) == CL_TRUE;
    info.has_images = deviceValue<cl_bool>(device, CL_DEVICE_IMAGE_SUPPORT) == CL_TRUE;
    info.has_compiler = deviceValue<cl_bool>(device, CL_DEVICE_COMPILER_AVAILABLE) == CL_TRUE;
    info.shares_memory_with_cpu = deviceValue<cl_bool>(device, CL_DEVICE_HOST_UNIFIED_MEMORY) == CL_TRUE;
    info.global_memory = deviceValue<cl_ulong>(device, CL_DEVICE_GLOBAL_MEM_SIZE);
    info.local_memory = deviceValue<cl_ulong>(device, CL_DEVICE_LOCAL_MEM_SIZE);
    info.max_work_group_size = deviceValue<size_t>(device, CL_DEVICE_MAX_WORK_GROUP_SIZE);
    info.max_image_width = int32_t(deviceValue<size_t>(device, CL_DEVICE_IMAGE2D_MAX_WIDTH));
    info.max_image_height = int32_t(deviceValue<size_t>(device, CL_DEVICE_IMAGE2D_MAX_HEIGHT));
    return info;
}

int32_t napalm::cl::getCLMemFlag(MemFlag mem_flag)
{
    int32_t ret = 0;
    if(napalm::MEM_FLAG_READ_WRITE & mem_flag)
        ret = ret | CL_MEM_READ_WRITE;
    if(napalm::MEM_FLAG_WITE_ONLY & mem_flag)
        ret = ret | CL_MEM_WRITE_ONLY;
    if (napalm::MEM_FLAG_READ_ONLY & mem_flag)
        ret = ret | CL_MEM_READ_ONLY;
    // The backend never passes a host pointer to clCreateBuffer/clCreateImage (host data is
    // uploaded with a write after creation), so CL_MEM_USE_HOST_PTR / CL_MEM_COPY_HOST_PTR
    // would yield CL_INVALID_HOST_PTR. USE_HOST_PTR is translated to ALLOC_HOST_PTR,
    // COPY_HOST_PTR is dropped (the data is copied by the post-creation write).
    if ((napalm::MEM_FLAG_USE_HOST_PTR | napalm::MEM_FLAG_ALLOC_HOST_PTR) & mem_flag)
        ret = ret | CL_MEM_ALLOC_HOST_PTR;

    return ret;
}

int32_t napalm::cl::getCLMapFlag(MapMode map_mode)
{
    int32_t ret = -1;
    switch (map_mode)
    {
    case napalm::MAP_MODE_READ:
        ret = CL_MAP_READ;
        break;
    case napalm::MAP_MODE_WRITE:
        ret = CL_MAP_WRITE;
        break;
    case napalm::MAP_MODE_WRITE_INVALIDATE_REGION:
        ret = CL_MAP_WRITE_INVALIDATE_REGION;
        break;
    default:
        throw Error("invalid map mode");
    }
    return ret;
}

cl_channel_type napalm::cl::getCLDataType(DataType data_type)
{
    cl_channel_type ret;

    switch (data_type)
    {
    case napalm::DATA_TYPE_FLOAT:
        ret = CL_FLOAT;
        break;
    case napalm::DATA_TYPE_HALF_FLOAT:
        ret = CL_HALF_FLOAT;
        break;
    case napalm::DATA_TYPE_SNORM_INT8:
        ret = CL_SNORM_INT8;
        break;
    case napalm::DATA_TYPE_SNORM_INT16:
        ret = CL_SNORM_INT16;
        break;
    case napalm::DATA_TYPE_UNORM_INT8:
        ret = CL_UNORM_INT8;
        break;
    case napalm::DATA_TYPE_UNORM_INT16:
        ret = CL_UNORM_INT16;
        break;
    case napalm::DATA_TYPE_UNORM_INT24:
        ret = CL_UNORM_INT24;
        break;
    case napalm::DATA_TYPE_SIGNED_INT8:
        ret = CL_SIGNED_INT8;
        break;
    case napalm::DATA_TYPE_SIGNED_INT16:
        ret = CL_SIGNED_INT16;
        break;
    case napalm::DATA_TYPE_SIGNED_INT32:
        ret = CL_SIGNED_INT32;
        break;
    case napalm::DATA_TYPE_UNSIGNED_INT8:
        ret = CL_UNSIGNED_INT8;
        break;
    case napalm::DATA_TYPE_UNSIGNED_INT16:
        ret = CL_UNSIGNED_INT16;
        break;
    case napalm::DATA_TYPE_UNSIGNED_INT32:
        ret = CL_UNSIGNED_INT32;
        break;
    default:
        throw Error("unknown data type");
    }

    return ret;
}

cl_channel_order napalm::cl::getCLChannelOrder(ImgChannelFormat channel_format)
{
    cl_channel_order ret;

    switch (channel_format)
    {
    case napalm::IMG_CHANNEL_FORMAT_INTENSITY:
        ret = CL_LUMINANCE;
        break;
    case napalm::IMG_CHANNEL_FORMAT_R:
        ret = CL_R;
        break;
    case napalm::IMG_CHANNEL_FORMAT_A:
        ret = CL_A;
        break;
    case napalm::IMG_CHANNEL_FORMAT_RG:
        ret = CL_RG;
        break;
    case napalm::IMG_CHANNEL_FORMAT_RA:
        ret = CL_RA;
        break;
    case napalm::IMG_CHANNEL_FORMAT_RGBA:
        ret = CL_RGBA;
        break;
    default:
        throw Error("unknown image channel format");
    }

    return ret;
}


void napalm::cl::getCLImageForamt(ImgFormat format, ImgRegion size, cl_image_format & cl_img_f, cl_image_desc & cl_img_d)
{
    if (size.x <= 0 || size.y <= 0 || size.z <= 0)
        throw Error("invalid image size");
    cl_img_f.image_channel_data_type = getCLDataType(format.data_type);
    cl_img_f.image_channel_order = getCLChannelOrder(format.img_channel_format);
    memset(&cl_img_d, 0, sizeof(cl_image_desc));
    cl_img_d.image_width = size.x;
    cl_img_d.image_height = size.y;
    cl_img_d.image_depth = size.z;
    auto img_type = format.img_type;
    switch (img_type)
    {
    case napalm::IMAGE_TYPE_IMAGE1D:
        cl_img_d.image_type = CL_MEM_OBJECT_IMAGE1D;
        break;
    case napalm::IMAGE_TYPE_IMAGE2D:
        cl_img_d.image_type = CL_MEM_OBJECT_IMAGE2D;
        break;
    case napalm::IMAGE_TYPE_IMAGE3D:
        cl_img_d.image_type = CL_MEM_OBJECT_IMAGE3D;
        break;
    default:
        break;
    }
    cl_img_d.image_array_size = 0;
    cl_img_d.image_slice_pitch = 0;
    cl_img_d.num_mip_levels = 0;
    cl_img_d.num_samples = 0;
}

std::string napalm::cl::loadFile(const char * fname, bool binary)
{
    std::ifstream t(fname, binary ? std::ios::binary : std::ios::in);
    if (!t.is_open())
        throw Error(std::string("cannot open the file ") + fname);
    return std::string((std::istreambuf_iterator<char>(t)),
        std::istreambuf_iterator<char>());
}

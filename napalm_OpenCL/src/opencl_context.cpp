#include "../include/napalm/opencl/opencl_context.h"
#include "../include/napalm/opencl/cl_buffer.h"
#include "../include/napalm/opencl/cl_img.h"
#include "../include/napalm/opencl/cl_program.h"
#include "cl_utils.h"
#include <algorithm>
#include <iterator>
#include <vector>
#if GL_SHARING_ENABLED
#include <CL/cl_gl.h>
#endif
#include <sstream>
#if defined (__APPLE__) || defined(MACOSX)
static const std::string CL_GL_SHARING_EXT = "cl_APPLE_gl_sharing";
#else
static const std::string CL_GL_SHARING_EXT = "cl_khr_gl_sharing";
#endif


namespace napalm {
namespace cl
{
    OpenCLContext::OpenCLContext(const ContextOptions & options) : OpenCLContext()
    {
        if (!options.window_data || !createForWindow(*options.window_data))
        {
            const DeviceId id = options.device.value_or(DeviceId{});
            m_cl_device_id = findDevice(id);
            cl_platform_id platform = nullptr;
            cl_int err = clGetDeviceInfo(m_cl_device_id, CL_DEVICE_PLATFORM, sizeof(platform), &platform, nullptr);
            handleError(err, "Context creating");
            const cl_context_properties prop[] = { CL_CONTEXT_PLATFORM, (cl_context_properties)platform, 0 };
            m_cl_context = clCreateContext(prop, 1, &m_cl_device_id, nullptr, nullptr, &err);
            handleError(err, "Context creating");
            m_device = describeDevice(m_cl_device_id);
            m_device.id = id;
        }
        for (int32_t i = 0; i < options.queue_count; ++i)
        {
            cl_int err = CL_SUCCESS;
            m_command_queues.push_back(clCreateCommandQueue(m_cl_context, m_cl_device_id, 0, &err));
            handleError(err, "ClCommandQueue creating");
        }
    }

    bool OpenCLContext::createForWindow(const GLSharedInfo & window_data)
    {
        clGetGLContextInfoKHR_fn clGetGLContextInfoKHRF = (clGetGLContextInfoKHR_fn)
            clGetExtensionFunctionAddress("clGetGLContextInfoKHR");
        if (clGetGLContextInfoKHRF == nullptr)
            return false;
        for (cl_platform_id platform : listPlatforms())
        {
            const cl_context_properties prop[] = {
                CL_GL_CONTEXT_KHR, (cl_context_properties)window_data.gl_context,
#ifdef WIN32
                CL_WGL_HDC_KHR, (cl_context_properties)window_data.native_window,
#else
                CL_GLX_DISPLAY_KHR, (cl_context_properties)window_data.native_window,
#endif
                CL_CONTEXT_PLATFORM, (cl_context_properties)platform,
                0
            };
            cl_device_id device = nullptr;
            size_t bytes = 0;
            cl_int err = (*clGetGLContextInfoKHRF)(prop, CL_CURRENT_DEVICE_FOR_GL_CONTEXT_KHR, sizeof(device), &device, &bytes);
            if (err == CL_INVALID_GL_SHAREGROUP_REFERENCE_KHR)
                continue;
            handleError(err, "Context creating");
            if (bytes == 0)
                continue;
            std::istringstream extensions(getDevInfo(device, CL_DEVICE_EXTENSIONS));
            if (std::find(std::istream_iterator<std::string>(extensions), {}, CL_GL_SHARING_EXT) == std::istream_iterator<std::string>())
                continue;
            m_cl_device_id = device;
            m_cl_context = clCreateContext(prop, 1, &m_cl_device_id, nullptr, nullptr, &err);
            handleError(err, "Context creating");
            m_device = describeDevice(device);
            return true;
        }
        return false;
    }

    void OpenCLContext::submit(int32_t command_queue, SyncMode mode, const char * operation,
        const std::function<cl_int(cl_command_queue, cl_event *)> & enqueue) const
    {
        if (command_queue < 0 || command_queue >= int32_t(m_command_queues.size()))
            throw Error("there is no command queue " + std::to_string(command_queue));
        const cl_command_queue queue = m_command_queues[command_queue];
        cl_event event = nullptr;
        cl_int err = CL_SUCCESS;
        {
            const std::lock_guard lock(m_submission);
            err = enqueue(queue, mode == SYNC_MODE_BLOCKING ? &event : nullptr);
            if (err == CL_SUCCESS && event)
                err = clFlush(queue);
        }
        if (event)
        {
            const cl_int wait_err = clWaitForEvents(1, &event);
            clReleaseEvent(event);
            err = err == CL_SUCCESS ? wait_err : err;
        }
        handleError(err, operation);
    }

    napalm::Buffer * OpenCLContext::createBuffer(size_t size, MemFlag mem_flag, void * host_ptr, int32_t * error) const
    {
        return new CLBuffer(this, size, mem_flag, host_ptr, error);
    }

    Img * OpenCLContext::createImg(ImgFormat format, ImgRegion size, MemFlag mem_flag, void * host_ptr, int32_t * error) const
    {
        // not left to the driver: NVIDIA accepts such an image and is reset when it is used
        if (size.x > m_device.max_image_width || size.y > m_device.max_image_height)
            throw Error("an image of " + std::to_string(size.x) + " x " + std::to_string(size.y) +
                " is too large for " + m_device.name);
        return new CLImg(this, format, size, mem_flag, host_ptr, error);
    }

    Program * OpenCLContext::createProgram(const ProgramData & data) const
    {
        return new CLProgram(this, data);
    }

    const char * OpenCLContext::getContextKind() const
    {
        return "OpenCL";
    }

    void OpenCLContext::finish(int32_t command_queue) const
    {
        submit(command_queue, SYNC_MODE_ASYNC, "ClCommandQueue flush",
            [](cl_command_queue queue, cl_event *) { return clFlush(queue); });
        handleError(clFinish(m_command_queues[command_queue]), "ClCommandQueue finish");
    }

    OpenCLContext::~OpenCLContext()
    {
        for (auto & cq : m_command_queues)
            clReleaseCommandQueue(cq);

        if (m_cl_context)
            clReleaseContext(m_cl_context);
    }
    cl_context OpenCLContext::getCLContext() const
    {
        return m_cl_context;
    }
    const DeviceInfo & OpenCLContext::getDevice() const
    {
        return m_device;
    }
    cl_device_id OpenCLContext::getCLDevice() const
    {
        return m_cl_device_id;
    }
}
}
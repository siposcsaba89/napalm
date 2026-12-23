#pragma once
#include <napalm/napalm.h>
#include <napalm/opencl/napalm_OpenCL_export.h>
#include <CL/cl.h>
#include <functional>
#include <mutex>
#include <vector>

namespace napalm
{
    namespace cl
    {
        class OpenCLContext : public napalm::Context
        {
        public:
            explicit OpenCLContext(const ContextOptions & options);
            virtual napalm::Buffer * createBuffer(size_t size, 
                MemFlag flag = MEM_FLAG_READ_WRITE,
                void * host_ptr = nullptr, int32_t * error = 0) const;
            virtual Img * createImg(ImgFormat format, ImgRegion size, MemFlag mem_flag = MEM_FLAG_READ_WRITE,
                void * host_ptr = nullptr, int32_t * error = nullptr) const;
            virtual Program * createProgram(const ProgramData & data) const;
            virtual const char * getContextKind() const;
            virtual void finish(int32_t command_queue) const;
            virtual ~OpenCLContext();
            virtual const DeviceInfo & getDevice() const;
            cl_context getCLContext() const;
            cl_device_id getCLDevice() const;

            /// All work goes through here, so this is the place for a lock when another library uses the same device.
            /// The function puts one operation into the queue. It passes on the event, which is null when nobody waits.
            void submit(int32_t command_queue, SyncMode mode, const char * operation,
                const std::function<cl_int(cl_command_queue, cl_event *)> & enqueue) const;
        private:
            OpenCLContext() = default;
            bool createForWindow(const GLSharedInfo & window_data);

            cl_context m_cl_context = nullptr;
            std::vector<cl_command_queue> m_command_queues;
            cl_device_id m_cl_device_id = nullptr;
            DeviceInfo m_device;
            mutable std::mutex m_submission;
        };

    }
}

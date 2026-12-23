#include <napalm/opencl/cl_buffer.h>
#include "cl_utils.h"


namespace napalm
{
    namespace cl
    {
        CLBuffer::CLBuffer(const OpenCLContext * ctx, 
            size_t size, 
            MemFlag flag, 
            void * host_ptr, 
            int32_t * err) : CLBuffer(ctx)
        {
            buff_size = size;
            cl_int err_;
            m_buffer = clCreateBuffer(m_ctx->getCLContext(), 
                getCLMemFlag(flag), 
                buff_size, 
                nullptr, 
                &err_);
            handleError(err_, "Buffer creating!");
            if (err != nullptr)
                *err = int32_t(err_);
            mem_flag = flag;
            // USE_HOST_PTR is created as ALLOC_HOST_PTR (see getCLMemFlag), keep map() valid
            if (flag & MEM_FLAG_USE_HOST_PTR)
                mem_flag = MemFlag(int(flag) | MEM_FLAG_ALLOC_HOST_PTR);
            if (host_ptr)
                write(host_ptr, SYNC_MODE_BLOCKING, 0);
        }

        void CLBuffer::write(const void * data, 
            SyncMode block_queue, 
            int32_t command_queue)
        {
            write(data, 0, buff_size, block_queue, command_queue);
        }

        void CLBuffer::write(const void * data,
            size_t offset, 
            size_t size, 
            SyncMode block_queue, 
            int32_t command_queue)
        {
            m_ctx->submit(command_queue, block_queue, "OpenCL Enequeue Write buffer", [&](cl_command_queue queue, cl_event * event) {
                return clEnqueueWriteBuffer(queue, m_buffer, CL_FALSE, offset, size, data, 0, nullptr, event);
            });
        }

        void CLBuffer::read(void * data, 
            SyncMode block_queue, 
            int32_t command_queue) const
        {
            read(data, 0, buff_size, block_queue, command_queue);
        }

        void CLBuffer::read(void * data,
            size_t offset, 
            size_t size, 
            SyncMode block_queue, 
            int32_t command_queue) const
        {
            m_ctx->submit(command_queue, block_queue, "OpenCL Enequeue Read buffer", [&](cl_command_queue queue, cl_event * event) {
                return clEnqueueReadBuffer(queue, m_buffer, CL_FALSE, offset, size, data, 0, nullptr, event);
            });
        }

        void * CLBuffer::map(MapMode mode, 
            SyncMode block_queue, 
            int32_t command_queue)
        {
            return map(mode, 0, buff_size, block_queue, command_queue);
        }

        void * CLBuffer::map(MapMode mode, 
            size_t offset, 
            size_t size,
            SyncMode block_queue, 
            int32_t command_queue)
        {
            if ((mem_flag & MEM_FLAG_ALLOC_HOST_PTR) == 0)
            {
                handleError(-111, "Buffer was created without MEM_FLAG_ALLOC_HOST_PTR");
            }
            m_ctx->submit(command_queue, block_queue, "OpenCL Enequeue Map buffer", [&](cl_command_queue queue, cl_event * event) {
                cl_int err = CL_SUCCESS;
                m_map_address = clEnqueueMapBuffer(queue, m_buffer, CL_FALSE, getCLMapFlag(mode), offset, size, 0, nullptr, event, &err);
                return err;
            });
            return m_map_address;
        }

        void CLBuffer::unmap(int32_t command_queue)
        {
            if ((mem_flag & MEM_FLAG_ALLOC_HOST_PTR) == 0)
            {
                handleError(-111, "Buffer was created without MEM_FLAG_ALLOC_HOST_PTR");
            }
            m_ctx->submit(command_queue, SYNC_MODE_ASYNC, "OpenCL Unmap buffer", [&](cl_command_queue queue, cl_event * event) {
                return clEnqueueUnmapMemObject(queue, m_buffer, m_map_address, 0, nullptr, event);
            });
        }

        ArgumentPropereties CLBuffer::getARgumentPropereties() const
        {
            return ArgumentPropereties(&m_buffer, sizeof(m_buffer));
        }

        CLBuffer::~CLBuffer()
        {
            if (m_buffer != nullptr)
                clReleaseMemObject(m_buffer);
        }

    }
}

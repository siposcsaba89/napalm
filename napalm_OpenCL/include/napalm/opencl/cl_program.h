#pragma once
#include <napalm/napalm.h>
#include <napalm/opencl/opencl_context.h>
#include <map>
#include <memory>

namespace napalm
{
namespace cl
{
    struct CLKernel : public Kernel
    {
        CLKernel(const OpenCLContext * ctx, cl_program program, const char * kernel_name);
        virtual void setArg(int32_t idx, void * val, size_t sizeof_arg);
        virtual void setArgs(int32_t num_args, void ** argument, size_t * argument_sizes);
        virtual void execute(int32_t command_queue, ImgRegion num_blocks, ImgRegion block_sizes);
        virtual ~CLKernel();
    private:
        cl_kernel m_kernel = nullptr;
        const OpenCLContext * m_ctx = nullptr;
    };

    struct CLProgram : public Program
    {
        CLProgram(const OpenCLContext * ctx, const ProgramData & data);
        virtual Kernel & getKernel(const char *  kernel_name);
        virtual bool getStatus() const;
        virtual ProgramBinary getBinary();
        virtual ~CLProgram();
    private:
        explicit CLProgram(const OpenCLContext * ctx) : m_ctx(ctx) {}
        bool createProgramWithSourceData(const ProgramData & data);
        bool createProgramWithSourceFile(const ProgramData & data);
        bool createProgramWithBinaryData(const ProgramData & data);
        bool createProgramWithBinaryFile(const ProgramData & data);
    private:
        const OpenCLContext * m_ctx = nullptr;
        cl_program m_program = nullptr;
        bool m_program_status = false;
        std::map<std::string, std::unique_ptr<CLKernel>> m_kernels;
        std::string m_program_binary;
    };
}
}


#pragma once
#include <napalm/napalm_export.h>
#include <inttypes.h>
#include <iostream>
#include <cstring>
#include <string.h>
#include <filesystem>
#include <optional>
#include <vector>
#include "device.h"
#include "error.h"
#include "program_cache.h"
#include "program_store.h"

namespace napalm::vulkan
{
    struct SharedDevice;
}

namespace napalm
{
    enum MemFlag
    {
        MEM_FLAG_READ_WRITE = 1 << 0,
        MEM_FLAG_READ_ONLY = 1 << 2,
    };

    enum DataType
    {
        DATA_TYPE_FLOAT = 0,
        DATA_TYPE_HALF_FLOAT = 1,
        DATA_TYPE_SNORM_INT8 = 2,
        DATA_TYPE_SNORM_INT16 = 3,
        DATA_TYPE_UNORM_INT8 = 4,
        DATA_TYPE_UNORM_INT16 = 5,
        DATA_TYPE_UNORM_INT24 = 6,
        DATA_TYPE_SIGNED_INT8 = 7,
        DATA_TYPE_SIGNED_INT16 = 8,
        DATA_TYPE_SIGNED_INT32 = 9,
        DATA_TYPE_UNSIGNED_INT8 = 10,
        DATA_TYPE_UNSIGNED_INT16 = 11,
        DATA_TYPE_UNSIGNED_INT32 = 12,
    };

    int32_t bitSize(DataType dt);


    enum ImgChannelFormat
    {
        IMG_CHANNEL_FORMAT_R,
        IMG_CHANNEL_FORMAT_RG,
        IMG_CHANNEL_FORMAT_RGBA
    };

    enum ImageType : int32_t
    {
        IMAGE_TYPE_IMAGE1D = 0,
        IMAGE_TYPE_IMAGE2D = 1,
        IMAGE_TYPE_IMAGE3D = 2
    };

    enum SyncMode
    {
        SYNC_MODE_ASYNC = 0,
        SYNC_MODE_BLOCKING = 1
    };

    struct ImgFormat
    {
        DataType data_type;
        ImgChannelFormat img_channel_format;
        ImageType img_type;
        ImgFormat(ImgChannelFormat img_format = IMG_CHANNEL_FORMAT_R, 
            DataType img_data_type = DATA_TYPE_UNORM_INT8,
            ImageType image_type = IMAGE_TYPE_IMAGE2D) : 
            data_type(img_data_type), img_channel_format(img_format),
            img_type(image_type)
        {}
        bool operator ==(const ImgFormat & o)
        {
            return data_type == o.data_type &&
                img_channel_format == o.img_channel_format &&
                img_type == o.img_type;
        }
        
        bool operator != (const ImgFormat & o)
        {
            return !(*this == o);
        }

    };

    struct ArgumentPropereties
    {
        ArgumentPropereties(void * ptr = nullptr, size_t argsize = 0) : arg_ptr(ptr), sizeof_arg(argsize) {}
        void * arg_ptr;
        size_t sizeof_arg;
    };

    struct Buffer
    {
        virtual void write(const void * data, 
            SyncMode block_queue = SYNC_MODE_BLOCKING, 
            int32_t command_queue = 0) = 0;
        virtual void write(const void * data, 
            size_t offset, 
            size_t size, 
            SyncMode block_queue = SYNC_MODE_BLOCKING, 
            int32_t command_queue = 0) = 0;
        virtual void read(void * data, 
            SyncMode block_queue = SYNC_MODE_BLOCKING,
            int32_t command_queue = 0) const = 0;
        virtual void read(void * data, 
            size_t offset, 
            size_t size, 
            SyncMode block_queue = SYNC_MODE_BLOCKING, 
            int32_t command_queue = 0) const = 0;
        virtual ArgumentPropereties getARgumentPropereties() const = 0;
        virtual ~Buffer() {}
    public:
        size_t buff_size;
        MemFlag mem_flag;
    };

    struct ImgRegion
    {
        ImgRegion(int32_t xx = 0, int32_t yy = 1, int32_t zz = 1) : x(xx), y(yy), z(zz) {}
        int32_t x = 0;
        int32_t y = 0;
        int32_t z = 0;

        ImgRegion getBlocks(int32_t padding_x, 
            int32_t padding_y = 1,
            int32_t padding_z = 1)
        {
            ImgRegion ret;
            ret.x = ((x + padding_x - 1) / padding_x);
            ret.y = ((y + padding_y - 1) / padding_y);
            ret.z = ((z + padding_z - 1) / padding_z);
            return ret;
        }
        ImgRegion getBlocks(const ImgRegion & other)
        {
            ImgRegion ret;
            ret.x = ((x + other.x - 1) / other.x);
            ret.y = ((y + other.y - 1) / other.y);
            ret.z = ((z + other.z - 1) / other.z);
            return ret;
        }
        int32_t area() const { return x * y* z; }

        bool operator ==(const ImgRegion & o) const
        {
            return o.x == x && o.y == y && o.z == z;
        }

        bool operator !=(const ImgRegion & o) const
        {
            return !(*this == o);
        }

        // NOTE: these are containment tests, NOT a strict weak ordering.
        // a < b  : a is smaller than b in at least one dimension
        //          (a cannot hold b -> reallocate when `current < required`)
        // a >= b : a is at least as large as b in every dimension (a can hold b)
        // a > b  : b < a (b is smaller than a in at least one dimension)
        // a <= b : b >= a (b can hold a)
        bool operator < (const ImgRegion & o) const
        {
            return x < o.x || y < o.y || z < o.z;
        }
        bool operator > (const ImgRegion & o) const
        {
            return o < *this;
        }
        bool operator >= (const ImgRegion & o) const
        {
            return !(*this < o);
        }
        bool operator <= (const ImgRegion & o) const
        {
            return !(o < *this);
        }

    };

    struct Img
    {
        virtual void write(const void * data, 
            SyncMode block_queue = SYNC_MODE_BLOCKING, 
            int32_t command_queue = 0) = 0;
        virtual void write(const void * data,
            const ImgRegion & origin, 
            const ImgRegion & region, 
            SyncMode block_queue = SYNC_MODE_BLOCKING, 
            int32_t command_queue = 0) = 0;
        virtual void read(void * data, 
            SyncMode block_queue = SYNC_MODE_BLOCKING, 
            int32_t command_queue = 0) const = 0;
        virtual void read(void * data,
            const ImgRegion & origin,
            const ImgRegion & region, 
            SyncMode block_queue = SYNC_MODE_BLOCKING, 
            int32_t command_queue = 0) const = 0;
        virtual ArgumentPropereties getARgumentPropereties() const = 0;
        virtual ArgumentPropereties getARgumentProperetiesWritable() = 0;
        virtual ~Img() {}
    public:
        ImgRegion img_size;
        MemFlag mem_flag;
        ImgFormat format;
    };


    struct Kernel
    {
        virtual void setArg(int32_t idx, void * val, size_t sizeof_arg) = 0;
        virtual void setArgs(int32_t num_args, void ** argument, size_t * argument_sizes) = 0;
        virtual void execute(int32_t command_queue, ImgRegion num_blocks, ImgRegion block_sizes) = 0;

        void operator()(int32_t command_queue, ImgRegion num_blocks, ImgRegion block_sizes)
        {
            execute(command_queue, num_blocks, block_sizes);
        }

        template <typename ... Types>
        void operator()(int32_t command_queue, ImgRegion num_blocks, ImgRegion block_sizes, Types&&... args)
        {
            size_t num_args = sizeof...(args);
            void* arguments[sizeof...(args)];
            size_t args_sizeof[sizeof...(args)];
            fillArgVector(0, arguments, args_sizeof, args...);
            setArgs(int32_t(num_args), arguments, args_sizeof);
            execute(command_queue, num_blocks, block_sizes);
        }
        template <typename ... Types>
        void setArgs(Types&&... args)
        {
            size_t num_args = sizeof...(args);
            void* arguments[sizeof...(args)];
            size_t args_sizeof[sizeof...(args)];
            fillArgVector(0, arguments, args_sizeof, args...);
            setArgs(int32_t(num_args), arguments, args_sizeof);
        }

        virtual ~Kernel() {}
    private:
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof)
        {}

        template <typename T, typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, T && arg, Types&&... Fargs)
        {
            arg_address[arg_idx] = &arg;
            arg_sizeof[arg_idx] = sizeof(arg);
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename T, typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, const T & arg, Types&&... Fargs)
        {
            arg_address[arg_idx] = (void*)&arg;
            arg_sizeof[arg_idx] = sizeof(arg);
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, Buffer & arg, Types&&... Fargs)
        {
            auto prop = arg.getARgumentPropereties();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg;
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, Buffer * arg, Types&&... Fargs)
        {
            auto prop = arg->getARgumentPropereties();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg;
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, const Buffer & arg, Types&&... Fargs)
        {
            auto prop = arg.getARgumentPropereties();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg;
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, const Buffer * arg, Types&&... Fargs)
        {
            auto prop = arg->getARgumentPropereties();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg;
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, const Img & arg, Types&&... Fargs)
        {
            auto prop = arg.getARgumentPropereties();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg; 
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, const Img * arg, Types&&... Fargs)
        {
            auto prop = arg->getARgumentPropereties();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg;
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, Img & arg, Types&&... Fargs)
        {
            auto prop = arg.getARgumentProperetiesWritable();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg;
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }

        template <typename ... Types>
        void fillArgVector(int32_t arg_idx, void** arg_address, size_t * arg_sizeof, Img * arg, Types&&... Fargs)
        {
            auto prop = arg->getARgumentProperetiesWritable();
            arg_address[arg_idx] = prop.arg_ptr;
            arg_sizeof[arg_idx] = prop.sizeof_arg;
            fillArgVector(++arg_idx, arg_address, arg_sizeof, Fargs...);
        }
    };

    struct Program
    {
        virtual Kernel & getKernel(const char *  kernel_name) = 0;
        virtual ~Program() {}
    };

    struct ProgramData
    {
        enum DataType
        {
            DATA_TYPE_BINARY_DATA = 0,
            DATA_TYPE_BINARY_FILE_NAME = 2
        };
        const char * data = nullptr;
        size_t data_size = 0;
        DataType data_type;
        const char * timestamp = "";
        const char * compilation_options = nullptr;
        ProgramData() {}
        ProgramData(DataType type, const char * d, size_t data_size_ = 0, const char * timestamp = "", const char * comp_options = nullptr) :
            data_type(type), data_size(data_size_), data(d), timestamp(timestamp), compilation_options(comp_options) {
            if (data_size == 0)
                data_size = strlen(d);
        }
        ~ProgramData() {}
    };

    class Context
    {
    public:
        virtual Buffer * createBuffer(size_t size, MemFlag mem_flag = MEM_FLAG_READ_WRITE, 
            void * host_ptr = nullptr, int32_t * error = nullptr) const = 0;
        virtual Img * createImg(ImgFormat format, ImgRegion size, MemFlag mem_flag = MEM_FLAG_READ_WRITE,
            void * host_ptr = nullptr, int32_t * error = nullptr) const = 0;
        virtual Program * createProgram(const ProgramData & data) const = 0;
        virtual const char * getContextKind() const = 0;
        virtual void finish(int32_t command_queue) const = 0;
        virtual const DeviceInfo & getDevice() const = 0;
        void setProgramStore(ProgramStore * store) { m_pr_store = store; }
        ProgramStore * getProgramStore() const { return m_pr_store; }
        void setProgramCache(ProgramCache cache) { m_program_cache = std::move(cache); }
        const ProgramCache & getProgramCache() const { return m_program_cache; }

    protected:
        virtual ~Context() {}
    private:
        friend NAPALM_EXPORT void destroyContext(Context * ctx);
        ProgramStore * m_pr_store = nullptr;
        ProgramCache m_program_cache{{}};
    };

    struct ContextOptions
    {
        std::optional<DeviceId> device; /// empty: chosen by chooseDevice()
        DeviceRequirements requirements;
        std::filesystem::path cache_folder = userCacheFolder() / "napalm"; /// for compiled kernels, empty: no cache
        const vulkan::SharedDevice * vulkan_device = nullptr; /// used instead of an own one, see napalm/vulkan/device.h
    };

    NAPALM_EXPORT bool isBackendAvailable(const char * api_type);
    NAPALM_EXPORT std::vector<DeviceInfo> listDevices(const char * api_type);
    NAPALM_EXPORT Context * createContext(const char * kind, const ContextOptions & options = {});
    NAPALM_EXPORT void destroyContext(Context * ctx);
}

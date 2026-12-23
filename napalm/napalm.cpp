#include "napalm.h"
#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#ifdef WIN32
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

#ifdef BUILD_TIME_LINK_TO_NAPALM_OPENCL
#include <napalm/opencl/create.h>
#endif
#ifdef BUILD_TIME_LINK_TO_NAPALM_VULKAN
#include <napalm/vulkan/create.h>
#endif


namespace napalm
{

    int bitSize(DataType dt)
    {
        switch (dt)
        {
        case napalm::DATA_TYPE_FLOAT:
            return 32;
            break;
        case napalm::DATA_TYPE_HALF_FLOAT:
            return 16;
            break;
        case napalm::DATA_TYPE_SNORM_INT8:
            return 8;
            break;
        case napalm::DATA_TYPE_SNORM_INT16:
            return 16;
            break;
        case napalm::DATA_TYPE_UNORM_INT8:
            return 8;
            break;
        case napalm::DATA_TYPE_UNORM_INT16:
            return 16;
            break;
        case napalm::DATA_TYPE_UNORM_INT24:
            return 24;
            break;
        case napalm::DATA_TYPE_SIGNED_INT8:
            return 8;
            break;
        case napalm::DATA_TYPE_SIGNED_INT16:
            return 16;
            break;
        case napalm::DATA_TYPE_SIGNED_INT32:
            return 32;
            break;
        case napalm::DATA_TYPE_UNSIGNED_INT8:
            return 8;
            break;
        case napalm::DATA_TYPE_UNSIGNED_INT16:
            return 16;
            break;
        case napalm::DATA_TYPE_UNSIGNED_INT32:
            return 32;
            break;
        default:
            return -1;
            break;
        }
    }

    class BackendLoader
    {
        typedef PlatformAndDeviceInfo*(*get_info_func)();
        typedef void(*list_devices_func)(std::vector<DeviceInfo> & devices);
        typedef Context*(*create_context_func)(const ContextOptions & options);
        BackendLoader(const BackendLoader &) = delete;
        BackendLoader & operator = (const BackendLoader &) = delete;
    public:
        BackendLoader(const std::string & backend)
        {
#if BUILD_TIME_LINK_TO_NAPALM_OPENCL
            if (backend == "OpenCL" && BUILD_TIME_LINK_TO_NAPALM_OPENCL == 1)
            {
                get_info = getPlatformAndDeviceInfoOpenCL;
                list_devices = listDevicesOpenCL;
                create_context = createContextOpenCL;
                return;
            }
#endif
#ifdef BUILD_TIME_LINK_TO_NAPALM_VULKAN
            if (backend == "Vulkan")
            {
                list_devices = listDevicesVulkan;
                create_context = createContextVulkan;
                return;
            }
#endif
            // NAPALM_LIB_POSTFIX (e.g. "_d", "_rd") is defined by the build system per configuration
            // (Debug -> _d, RelWithDebInfo -> _rd, Release -> empty).
#ifdef WIN32
            const std::string library_name = "napalm_" + backend + NAPALM_LIB_POSTFIX + ".dll";
            library = LoadLibraryA(library_name.c_str());
#else
            const std::string library_name = "libnapalm_" + backend + NAPALM_LIB_POSTFIX + ".so";
            library = dlopen(library_name.c_str(), RTLD_NOW);
#endif
            if (!library)
                throw Error("cannot load the library " + library_name);
            get_info = find<get_info_func>("getPlatformAndDeviceInfo" + backend);
            list_devices = find<list_devices_func>("listDevices" + backend);
            create_context = find<create_context_func>("createContext" + backend);
            if (!list_devices || !create_context)
            {
                close();
                throw Error("the library " + library_name + " does not fit this version of napalm");
            }
        }

        ~BackendLoader()
        {
            close();
        }

        PlatformAndDeviceInfo* getPlatformAndDeviceInfo() const
        {
            return get_info();
        }

        std::vector<DeviceInfo> listDevices() const
        {
            std::vector<DeviceInfo> devices;
            list_devices(devices);
            return devices;
        }

        Context* createContext(const ContextOptions & options) const
        {
            return create_context(options);
        }
    private:
        template <typename F>
        F find(const std::string & function) const
        {
#ifdef WIN32
            return reinterpret_cast<F>(GetProcAddress(library, function.c_str()));
#else
            return reinterpret_cast<F>(dlsym(library, function.c_str()));
#endif
        }

        void close()
        {
            if (!library)
                return;
#ifdef WIN32
            FreeLibrary(library);
#else
            dlclose(library);
#endif
        }

        get_info_func get_info = nullptr;
        list_devices_func list_devices = nullptr;
        create_context_func create_context = nullptr;
#ifdef WIN32
        HMODULE library = nullptr;
#else
        void * library = nullptr;
#endif
    };


    class BackendManager
    {
    public:
        static BackendManager & getManager()
        {
            static BackendManager s_instance;
            return s_instance;
        }

        const BackendLoader & getLoader(const std::string & backend)
        {
            const std::lock_guard lock(m_mutex);
            std::unique_ptr<BackendLoader> & loader = m_backend_loaders[backend];
            if (!loader)
                loader = std::make_unique<BackendLoader>(backend);
            return *loader;
        }
    private:
        BackendManager() = default;

        std::mutex m_mutex;
        std::map<std::string, std::unique_ptr<BackendLoader>> m_backend_loaders;
    };

    NAPALM_EXPORT bool isBackendAvailable(const char * api_type)
    {
        try
        {
            BackendManager::getManager().getLoader(api_type);
            return true;
        }
        catch (const Error &)
        {
            return false;
        }
    }

    NAPALM_EXPORT PlatformAndDeviceInfo * getPlatformAndDeviceInfo(const char * api_type)
    {
        return BackendManager::getManager().getLoader(api_type).getPlatformAndDeviceInfo();
    }

    NAPALM_EXPORT std::vector<DeviceInfo> listDevices(const char * api_type)
    {
        return BackendManager::getManager().getLoader(api_type).listDevices();
    }

    NAPALM_EXPORT Context* createContext(const char * api_type, const ContextOptions & options)
    {
        const BackendLoader & backend = BackendManager::getManager().getLoader(api_type);
        const ProgramCache cache(options.cache_folder);
        if (options.vulkan_device)
        {
            Context * context = backend.createContext(options);
            context->setProgramCache(cache);
            return context;
        }
        ContextOptions chosen = options;
        const std::vector<DeviceInfo> devices = backend.listDevices();
        if (!chosen.device)
            chosen.device = chooseDevice(devices, chosen.requirements).id;
        const auto device = std::ranges::find(devices, *chosen.device, &DeviceInfo::id);
        if (device == devices.end())
            throw Error("there is no device " + std::to_string(chosen.device->device) + " on platform " +
                        std::to_string(chosen.device->platform));
        if (const std::string problem = whyUnusable(*device, chosen.requirements); !problem.empty())
            throw Error(device->name + " cannot be used: " + problem);
        Context * context = backend.createContext(chosen);
        context->setProgramCache(cache);
        return context;
    }

    NAPALM_EXPORT void destroyContext(Context * ctx)
    {
        if (ctx->getProgramStore())
            delete ctx->getProgramStore();
        ctx->setProgramStore(nullptr);
        delete ctx;
        ctx = nullptr;
    }
}

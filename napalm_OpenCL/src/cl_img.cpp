#include <napalm/opencl/cl_buffer.h>
#include "cl_utils.h"
#include "../include/napalm/opencl/cl_img.h"
#if GL_SHARING_ENABLED
#if HAVE_GLEW
#include <GL/glew.h>
#else
#include <GLES3/gl3.h>
#endif
#include <CL/cl_gl.h>
#endif


void getInternalFormat(const napalm::ImgFormat & cl_format,
    GLint &internal_format, GLenum & format, GLenum & type)
{


    switch (cl_format.data_type)
    {
    case napalm::DATA_TYPE_FLOAT:
        type = GL_FLOAT;
        break;
    case napalm::DATA_TYPE_UNORM_INT8:
        type = GL_UNSIGNED_BYTE;
        break;
    case napalm::DATA_TYPE_UNORM_INT16:
        type = GL_UNSIGNED_SHORT;
        break;
    case napalm::DATA_TYPE_UNSIGNED_INT8:
        type = GL_UNSIGNED_BYTE;
        break;
    case napalm::DATA_TYPE_UNSIGNED_INT16:
        type = GL_UNSIGNED_SHORT;
        break;
    default:
        throw napalm::Error("cannot create gl shared image type");
    }

    switch (cl_format.img_channel_format)
    {
    case napalm::IMG_CHANNEL_FORMAT_INTENSITY:
    case napalm::IMG_CHANNEL_FORMAT_R:
        if (type == GL_FLOAT)
            internal_format = GL_R32F;
        else if (type == GL_UNSIGNED_BYTE)
            internal_format = GL_R8;
        else if (type == GL_UNSIGNED_SHORT)
            internal_format = GL_R16UI;
        format = GL_RED;
        break;
    case napalm::IMG_CHANNEL_FORMAT_RGBA:
        if (type == GL_FLOAT)
        {
            internal_format = GL_RGBA32F;
            format = GL_RGBA;
        }
        else if (type == GL_UNSIGNED_BYTE)
        {
            internal_format = GL_RGBA;
            format = GL_RGBA;
        }
        else if (type == GL_UNSIGNED_SHORT)
        {
            internal_format = GL_RGBA16UI;
            format = GL_RGBA_INTEGER;
        }
        break;
    default:
        throw napalm::Error("cannot create gl shared image format");
    }
}

namespace napalm
{
    namespace cl
    {
        CLImg::CLImg(const OpenCLContext * ctx, 
            ImgFormat format, 
            ImgRegion size, 
            MemFlag mem_flag, 
            void * host_ptr, 
            int32_t * error): CLImg(ctx)
        {
            this->format = format;
            this->mem_flag = mem_flag;
            img_size = size;
            cl_int err = 0;
            if (mem_flag & MEM_FLAG_CREATE_GL_SHARED)
            {
                GLuint texture;
                glGenTextures(1, &texture);
                //binnding the texture
                glBindTexture(GL_TEXTURE_2D, texture);
                //regular sampler params
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                //need to set GL_NEAREST
                //(not GL_NEAREST_MIPMAP_* which would cause CL_INVALID_GL_OBJECT later)
                glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                //specify texture dimensions, format etc
                GLint gl_internal_format = GL_RGBA32F;
                GLenum gl_format = GL_RGBA;
                GLenum type = GL_FLOAT;
                getInternalFormat(format, gl_internal_format, gl_format, type);

                glTexImage2D(GL_TEXTURE_2D, 0, gl_internal_format, img_size.x, img_size.y, 0, gl_format, type, 0);
                
                m_buffer = clCreateFromGLTexture(ctx->getCLContext(), getCLMemFlag(mem_flag), GL_TEXTURE_2D, 0, texture, &err);
                handleError(err, "OpenCL Create gl image!");
                glBindTexture(GL_TEXTURE_2D, 0);
                m_gl_texture_id = int32_t(texture);

            }
            else
            {
                cl_image_format cl_img_f;
                cl_image_desc cl_img_d;
                getCLImageForamt(format, size, cl_img_f, cl_img_d);
                m_buffer = clCreateImage(ctx->getCLContext(), getCLMemFlag(mem_flag),
                    &cl_img_f, &cl_img_d, nullptr, &err);
                if (error != nullptr)
                    *error = int(err);
                handleError(err, "OpenCL Create image!");
            }
            if (host_ptr)
            {
                mapGLImage(0);
                write(host_ptr, SYNC_MODE_BLOCKING, 0);
                unmapGLImage();
            }

        }

        void CLImg::write(const void * data, SyncMode block_queue, int32_t command_queue)
        {
            write(data, ImgRegion(0, 0, 0), img_size, block_queue, command_queue);
        }

        void CLImg::write(const void * data,
            const ImgRegion & origin,
            const ImgRegion & region,
            SyncMode block_queue, 
            int32_t command_queue)
        {
            size_t img_origin[] =
            {
                size_t(origin.x),
                size_t(origin.y),
                size_t(origin.z),
            };
            size_t img_region[] =
            {
                size_t(region.x),
                size_t(region.y),
                size_t(region.z),
            };

            m_ctx->submit(command_queue, block_queue, "OpenCL write image", [&](cl_command_queue queue, cl_event * event) {
                return clEnqueueWriteImage(queue, m_buffer, CL_FALSE, img_origin, img_region, 0, 0, data, 0, nullptr, event);
            });
        }

        void CLImg::read(void * data, 
            SyncMode block_queue, 
            int32_t command_queue) const
        {
            read(data, ImgRegion(0, 0, 0), img_size, block_queue, command_queue);
        }

        void CLImg::read(void * data,
            const ImgRegion & origin, 
            const ImgRegion & region,
            SyncMode block_queue, 
            int32_t command_queue) const
        {
            size_t img_origin[] =
            {
                size_t(origin.x),
                size_t(origin.y),
                size_t(origin.z),
            };
            size_t img_region[] =
            {
                size_t(region.x),
                size_t(region.y),
                size_t(region.z),
            };

            m_ctx->submit(command_queue, block_queue, "OpenCL read image", [&](cl_command_queue queue, cl_event * event) {
                return clEnqueueReadImage(queue, m_buffer, CL_FALSE, img_origin, img_region, 0, 0, data, 0, nullptr, event);
            });
        }

        void * CLImg::map(MapMode mode, 
            SyncMode block_queue, 
            int32_t command_queue)
        {
            return map(mode,
                ImgRegion(0, 0, 0),
                img_size,
                block_queue,
                command_queue);
        }

        void * CLImg::map(MapMode mode, 
            const ImgRegion & origin,
            const ImgRegion & region,
            SyncMode block_queue,
            int32_t command_queue)
        {
            if ((mem_flag & MEM_FLAG_ALLOC_HOST_PTR) == 0)
            {
                handleError(-111, "Buffer was created without MEM_FLAG_ALLOC_HOST_PTR");
            }
            size_t img_origin[] =
            {
                size_t(origin.x),
                size_t(origin.y),
                size_t(origin.z),
            };
            size_t img_region[] =
            {
                size_t(region.x),
                size_t(region.y),
                size_t(region.z),
            };
            //TODO return this values to the user
            size_t image_row_pitch = 0;
            size_t image_slice_pitch = 0;
            m_ctx->submit(command_queue, block_queue, "OpenCL map image", [&](cl_command_queue queue, cl_event * event) {
                cl_int err = CL_SUCCESS;
                m_map_address = clEnqueueMapImage(queue, m_buffer, CL_FALSE, getCLMapFlag(mode), img_origin, img_region,
                    &image_row_pitch, &image_slice_pitch, 0, nullptr, event, &err);
                return err;
            });
            return m_map_address;
        }

        void CLImg::unmap(int32_t command_queue)
        {
            if ((mem_flag & MEM_FLAG_ALLOC_HOST_PTR) == 0)
            {
                handleError(-111, "Buffer was created without MEM_FLAG_ALLOC_HOST_PTR");
            }
            m_ctx->submit(command_queue, SYNC_MODE_ASYNC, "OpenCL unmap image", [&](cl_command_queue queue, cl_event * event) {
                return clEnqueueUnmapMemObject(queue, m_buffer, m_map_address, 0, nullptr, event);
            });
        }

        ArgumentPropereties CLImg::getARgumentPropereties() const
        {
            return ArgumentPropereties((void*)&m_buffer, sizeof(m_buffer));
        }
        
        ArgumentPropereties CLImg::getARgumentProperetiesWritable()
        {
            return getARgumentPropereties();
        }

        int32_t CLImg::getGLTextureID() const
        {
            return m_gl_texture_id;
        }

        void CLImg::mapGLImage(int32_t command_queue)
        {
            if (mem_flag & MEM_FLAG_CREATE_GL_SHARED)
            {
                m_gl_queue_acquired = command_queue;
                glFinish();
                m_ctx->submit(command_queue, SYNC_MODE_ASYNC, "Mapping gl image", [&](cl_command_queue queue, cl_event * event) {
                    return clEnqueueAcquireGLObjects(queue, 1, &m_buffer, 0, nullptr, event);
                });
            }
        }

        void CLImg::unmapGLImage()
        {
            if (mem_flag & MEM_FLAG_CREATE_GL_SHARED)
            {
                //m_ctx->finish(m_gl_queue_acquired);
                m_ctx->submit(m_gl_queue_acquired, SYNC_MODE_ASYNC, "Unmapping gl image", [&](cl_command_queue queue, cl_event * event) {
                    return clEnqueueReleaseGLObjects(queue, 1, &m_buffer, 0, nullptr, event);
                });
            }
        }

        CLImg::~CLImg()
        {
            if (m_buffer != nullptr)
                clReleaseMemObject(m_buffer);
        }
    }
}

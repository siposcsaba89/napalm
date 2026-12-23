# napalm
Images, buffers and kernels on a graphics device. The kernels are written in OpenCL C and compiled to SPIR-V by
[clspv](https://github.com/google/clspv). They run on Vulkan 1.2.

- `create_programs()` in `cmake/CreatePrograms.cmake` puts `.spv` files into a library.
- clspv needs the options `--spv-version=1.3 --use-native-builtins=pow --cl-kernel-arg-info`. Numbers in the arguments of a kernel
  have 32 bits. Mark a buffer that is only read as `const`, then no barrier is needed after it.
- `napalm/vulkan/device.h` lets a context work on the device of a window.

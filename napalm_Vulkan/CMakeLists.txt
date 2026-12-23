cmake_minimum_required(VERSION 3.20)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
project(napalm_Vulkan CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)

find_package(volk CONFIG REQUIRED)
find_package(SPIRV-Headers CONFIG REQUIRED)

set(PUBLIC_HDRS
    include/napalm/vulkan/create.h
    include/napalm/vulkan/device.h
)
add_library(${PROJECT_NAME}
    ${PUBLIC_HDRS}
    src/argument.h
    src/buffer.cpp
    src/buffer.h
    src/check.h
    src/context.cpp
    src/context.h
    src/create.cpp
    src/device.cpp
    src/image.cpp
    src/image.h
    src/program.cpp
    src/program.h
    src/reflection.cpp
    src/reflection.h
)
add_library(::${PROJECT_NAME} ALIAS ${PROJECT_NAME})
if (BUILD_SHARED_LIBS)
    set_target_properties(${PROJECT_NAME} PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN 1)
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES DEBUG_POSTFIX _d RELWITHDEBINFO_POSTFIX _rd FOLDER libs)
target_link_libraries(${PROJECT_NAME} PUBLIC volk::volk PRIVATE SPIRV-Headers::SPIRV-Headers)

include(GenerateExportHeader)
generate_export_header(${PROJECT_NAME} EXPORT_FILE_NAME ${CMAKE_BINARY_DIR}/gen/napalm/vulkan/${PROJECT_NAME}_export.h)
target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/..>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/gen>
        $<INSTALL_INTERFACE:include/napalm/${PROJECT_NAME}>
)

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/gen/${PROJECT_NAME}-config-version.cmake"
    VERSION 0.0.1
    COMPATIBILITY AnyNewerVersion
)
configure_file(cmake/${PROJECT_NAME}-config.cmake.in ${PROJECT_NAME}-config.cmake @ONLY)
install(TARGETS ${PROJECT_NAME} EXPORT ${PROJECT_NAME}-targets
    ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}-config.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/gen/${PROJECT_NAME}-config-version.cmake
    DESTINATION lib/cmake/${PROJECT_NAME})
install(EXPORT ${PROJECT_NAME}-targets NAMESPACE :: DESTINATION lib/cmake/${PROJECT_NAME})
install(FILES
    ${CMAKE_BINARY_DIR}/gen/napalm/vulkan/${PROJECT_NAME}_export.h
    ${PUBLIC_HDRS}
    DESTINATION include/napalm/${PROJECT_NAME}/napalm/vulkan)

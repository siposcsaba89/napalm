cmake_minimum_required(VERSION 3.20)


set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_BUILD_WITH_INSTALL_RPATH FALSE)

project(napalm)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)

option(WITH_Vulkan "Build napalm Vulkan backend" ON)
option(BUILD_TIME_LINK_TO_NAPALM_VULKAN "Link to napalm_Vulkan in build time" OFF)


if (NOT BUILD_SHARED_LIBS)
    set(BUILD_TIME_LINK_TO_NAPALM_VULKAN ON CACHE BOOL "" FORCE)
endif()

set_property(GLOBAL PROPERTY USE_FOLDERS On) 

set(PUBLIC_HEADERS
    napalm/napalm.h
    napalm/device.h
    napalm/error.h
    napalm/program_cache.h
    napalm/program_store.h
)

set(SRCS
    napalm/napalm.cpp
    napalm/device.cpp
    napalm/program_cache.cpp
    napalm/program_store.cpp
)

include(cmake/CreatePrograms.cmake)

add_library(${PROJECT_NAME} ${SRCS} ${PUBLIC_HEADERS})
add_library(::${PROJECT_NAME} ALIAS napalm)
if (BUILD_SHARED_LIBS)
    set_target_properties(${PROJECT_NAME} PROPERTIES CXX_VISIBILITY_PRESET hidden)
    set_target_properties(${PROJECT_NAME} PROPERTIES VISIBILITY_INLINES_HIDDEN 1)
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES DEBUG_POSTFIX _d)
set_target_properties(${PROJECT_NAME} PROPERTIES RELWITHDEBINFO_POSTFIX _rd)
# Lets the runtime backend loader (napalm.cpp) pick the same postfix the backend libs were built with.
target_compile_definitions(${PROJECT_NAME} PRIVATE NAPALM_LIB_POSTFIX="$<$<CONFIG:Debug>:_d>$<$<CONFIG:RelWithDebInfo>:_rd>")
set_target_properties(${PROJECT_NAME} PROPERTIES FOLDER libs)

if (MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE "/MP")
endif()

include(GenerateExportHeader)
generate_export_header(${PROJECT_NAME} EXPORT_FILE_NAME ${CMAKE_BINARY_DIR}/gen/${PROJECT_NAME}/${PROJECT_NAME}_export.h)
if (WITH_Vulkan)
    add_subdirectory(napalm_Vulkan)
endif()



target_include_directories(${PROJECT_NAME}
    PUBLIC 
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/gen>
        $<INSTALL_INTERFACE:include/${PROJECT_NAME}> 
)

set(TARGET_LINK_LIBRARIES_TYPE PUBLIC)
if(BUILD_SHARED_LIB)
    set(TARGET_LINK_LIBRARIES_TYPE PRIVATE)
endif()

if (BUILD_TIME_LINK_TO_NAPALM_VULKAN AND TARGET ::napalm_Vulkan)
    target_link_libraries(napalm ${TARGET_LINK_LIBRARIES_TYPE} ::napalm_Vulkan)
    target_compile_definitions(napalm PRIVATE BUILD_TIME_LINK_TO_NAPALM_VULKAN)
endif()

if (UNIX)
    target_link_libraries(napalm ${TARGET_LINK_LIBRARIES_TYPE} dl)
endif (UNIX)

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/gen/${PROJECT_NAME}-config-version.cmake"
  VERSION 0.0.1
  COMPATIBILITY AnyNewerVersion
)

configure_file(cmake/${PROJECT_NAME}-config.cmake.in ${PROJECT_NAME}-config.cmake @ONLY)
install(TARGETS ${PROJECT_NAME} EXPORT ${PROJECT_NAME}-targets DESTINATION 
    ARCHIVE DESTINATION lib LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
install(FILES 
        ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}-config.cmake 
        ${CMAKE_CURRENT_BINARY_DIR}/gen/${PROJECT_NAME}-config-version.cmake
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate_file.cmake.in
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CreatePrograms.cmake
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/program_template.cpp.in
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/program_template.h.in
        
    DESTINATION 
        lib/cmake/${PROJECT_NAME})
    
install(EXPORT ${PROJECT_NAME}-targets NAMESPACE :: DESTINATION lib/cmake/${PROJECT_NAME})

install(FILES
    ${CMAKE_BINARY_DIR}/gen/${PROJECT_NAME}/${PROJECT_NAME}_export.h
	${PUBLIC_HEADERS}
    DESTINATION include/napalm/napalm)

option(BUILD_UNIT_TESTS "Build the unit tests that need no GPU, requires gtest" OFF)
if (BUILD_UNIT_TESTS)
    enable_testing()
    find_package(GTest CONFIG REQUIRED)
    include(GoogleTest)
    add_executable(napalm_tests tests/test_device.cpp tests/test_program_cache.cpp)
    target_link_libraries(napalm_tests PRIVATE ::napalm GTest::gtest GTest::gtest_main)
    set_target_properties(napalm_tests PROPERTIES DEBUG_POSTFIX _d RELWITHDEBINFO_POSTFIX _rd FOLDER tests)
    gtest_discover_tests(napalm_tests)

    if (TARGET ::napalm_Vulkan)
        # ctest -LE gpu leaves these out
        add_executable(napalm_gpu_tests tests/test_vulkan.cpp)
        create_programs("tests/kernels/numbers.spv" output napalm_gpu_tests FALSE)
        target_include_directories(napalm_gpu_tests PRIVATE napalm_Vulkan/src)
        target_link_libraries(napalm_gpu_tests PRIVATE ::napalm ::napalm_Vulkan GTest::gtest GTest::gtest_main)
        set_target_properties(napalm_gpu_tests PROPERTIES DEBUG_POSTFIX _d RELWITHDEBINFO_POSTFIX _rd FOLDER tests)
        gtest_discover_tests(napalm_gpu_tests PROPERTIES LABELS gpu RESOURCE_LOCK gpu)
    endif()
endif()

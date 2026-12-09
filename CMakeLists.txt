cmake_minimum_required(VERSION 3.15)
project(hcnet_thermal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(HCNET_THERMAL_MOCK
    "Build sample-backed mock cameras instead of linking the Hikvision SDK" OFF)

set(HCNET_SDK_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include"
    CACHE PATH "Directory containing HCNetSDK.h")
set(HCNET_SDK_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib"
    CACHE PATH "Directory containing the HCNetSDK library")

if(WIN32)
    set(HCNET_SDK_LIB_NAME "HCNetSDK" CACHE STRING "HCNetSDK import library name")
else()
    set(HCNET_SDK_LIB_NAME "hcnetsdk" CACHE STRING "HCNetSDK library name")
endif()

set(HCNET_THERMAL_JPEG_PIC_SIZE "0xff"
    CACHE STRING "NET_DVR_JPEGPARA.wPicSize: 0xff=auto, 6=VGA 640x480, 2=4CIF")

option(HCNET_THERMAL_ENABLE_UVC
    "Enable UVC capture support in the library (requires OpenCV)" ON)

set(HCNET_THERMAL_HAVE_UVC 0)
if(HCNET_THERMAL_MOCK)
    set(HCNET_THERMAL_HAVE_UVC 1)
    set(HCNET_THERMAL_SOURCES src/mock_capture.cpp)
    set(HCNET_THERMAL_BUILD_MODE "mock")
    message(STATUS "Camera mode: explicit sample-backed mock")
else()
    if(NOT EXISTS "${HCNET_SDK_INCLUDE_DIR}/HCNetSDK.h")
        message(FATAL_ERROR
            "HCNetSDK.h not found under ${HCNET_SDK_INCLUDE_DIR}. "
            "Install the Hikvision SDK, or explicitly configure -DHCNET_THERMAL_MOCK=ON for mock mode.")
    endif()
    find_library(HCNET_SDK_LIBRARY
        NAMES "${HCNET_SDK_LIB_NAME}"
        PATHS "${HCNET_SDK_LIB_DIR}"
        NO_DEFAULT_PATH)
    if(NOT HCNET_SDK_LIBRARY)
        message(FATAL_ERROR
            "${HCNET_SDK_LIB_NAME} library not found under ${HCNET_SDK_LIB_DIR}. "
            "Install the Hikvision SDK, or explicitly configure -DHCNET_THERMAL_MOCK=ON for mock mode.")
    endif()

    set(HCNET_THERMAL_SOURCES src/hcnet_thermal.cpp src/uvc_capture.cpp)
    set(HCNET_THERMAL_BUILD_MODE "real")
    if(HCNET_THERMAL_ENABLE_UVC)
        find_package(OpenCV REQUIRED COMPONENTS core imgcodecs videoio)
        set(HCNET_THERMAL_HAVE_UVC 1)
        message(STATUS "UVC capture enabled (OpenCV ${OpenCV_VERSION})")
    else()
        message(STATUS "UVC capture disabled by HCNET_THERMAL_ENABLE_UVC=OFF")
    endif()
endif()

function(hcnet_thermal_configure_target target)
    target_include_directories(${target}
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_compile_definitions(${target}
        PRIVATE
            HCNET_THERMAL_JPEG_PIC_SIZE=${HCNET_THERMAL_JPEG_PIC_SIZE}
            HCNET_THERMAL_HAVE_UVC=${HCNET_THERMAL_HAVE_UVC})
    if(NOT HCNET_THERMAL_MOCK)
        target_include_directories(${target} PRIVATE "${HCNET_SDK_INCLUDE_DIR}")
        target_link_libraries(${target} PUBLIC "${HCNET_SDK_LIBRARY}")
        if(WIN32)
            target_link_libraries(${target} PUBLIC ws2_32 winmm iphlpapi shlwapi)
        endif()
    endif()
endfunction()

# The static library is the integration point for Rust and other native callers.
add_library(hcnet_thermal_static STATIC
    ${HCNET_THERMAL_SOURCES})
set_target_properties(hcnet_thermal_static PROPERTIES
    OUTPUT_NAME hcnet_thermal
    POSITION_INDEPENDENT_CODE ON)
hcnet_thermal_configure_target(hcnet_thermal_static)
if(HCNET_THERMAL_HAVE_UVC AND NOT HCNET_THERMAL_MOCK)
    target_include_directories(hcnet_thermal_static PRIVATE ${OpenCV_INCLUDE_DIRS})
    target_link_libraries(hcnet_thermal_static PUBLIC ${OpenCV_LIBS})
endif()
add_library(hcnet_thermal::static ALIAS hcnet_thermal_static)

add_custom_command(TARGET hcnet_thermal_static POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
        "-DMODE=${HCNET_THERMAL_BUILD_MODE}"
        "-DOUTPUT=${CMAKE_BINARY_DIR}/hcnet_thermal_build_mode.txt"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteBuildMode.cmake"
    COMMENT "Recording hcnet_thermal ${HCNET_THERMAL_BUILD_MODE} build mode"
    VERBATIM)

option(HCNET_THERMAL_BUILD_CLI "Build the hcnet_thermal_cli executable" ON)
if(HCNET_THERMAL_BUILD_CLI)
    add_executable(hcnet_thermal_cli cli/main.cpp)
    target_link_libraries(hcnet_thermal_cli PRIVATE hcnet_thermal_static)
endif()

include(GNUInstallDirs)
install(TARGETS hcnet_thermal_static
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
if(HCNET_THERMAL_BUILD_CLI)
    install(TARGETS hcnet_thermal_cli
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()
install(FILES include/hcnet_thermal.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

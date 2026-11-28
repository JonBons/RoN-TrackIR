if(NOT DEFINED UE4SS_SRC)
    set(UE4SS_SRC "${CMAKE_SOURCE_DIR}/third_party/RE-UE4SS-3.0.1")
endif()

if(NOT DEFINED UE4SS_IMPORT_LIB)
    set(UE4SS_IMPORT_LIB "${CMAKE_SOURCE_DIR}/third_party/ue4ss-lib/UE4SS.lib")
endif()

if(NOT EXISTS "${UE4SS_SRC}/UE4SS/include/Mod/CppUserModBase.hpp")
    message(FATAL_ERROR "UE4SS source not found at ${UE4SS_SRC}")
endif()

if(NOT EXISTS "${UE4SS_IMPORT_LIB}")
    message(FATAL_ERROR "UE4SS import library not found at ${UE4SS_IMPORT_LIB}")
endif()

add_library(RoNTrackIR SHARED
    dllmain.cpp
    ue4ss_min.hpp
)

target_include_directories(RoNTrackIR PRIVATE
    ${UE4SS_SRC}/UE4SS/include
    ${UE4SS_SRC}/deps/first/File/include
)

target_link_libraries(RoNTrackIR PRIVATE
    trackir_core
    "${UE4SS_IMPORT_LIB}"
)

target_compile_features(RoNTrackIR PRIVATE cxx_std_20)

set_target_properties(RoNTrackIR PROPERTIES
    OUTPUT_NAME main
    MSVC_RUNTIME_LIBRARY "MultiThreadedDLL"
)

if(MSVC)
    target_compile_options(RoNTrackIR PRIVATE /W4 /permissive- /utf-8)
endif()

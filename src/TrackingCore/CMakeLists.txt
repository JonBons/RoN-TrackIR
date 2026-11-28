add_library(trackir_core STATIC
    src/ConfigFile.cpp
    src/NPClientProvider.cpp
    src/PoseProcessor.cpp
    src/TrackingEngine.cpp
    src/TrackingTypes.cpp
)

target_include_directories(trackir_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(trackir_core PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

if(WIN32)
    # RegGetValueW lives in advapi32.
    target_link_libraries(trackir_core PUBLIC advapi32)
endif()

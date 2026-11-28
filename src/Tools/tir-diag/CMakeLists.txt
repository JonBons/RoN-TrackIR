add_executable(tir_diag main.cpp)

target_link_libraries(tir_diag PRIVATE trackir_core)

if(WIN32)
    target_link_libraries(tir_diag PRIVATE winmm)
endif()

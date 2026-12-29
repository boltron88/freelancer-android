cmake_minimum_required(VERSION 3.22.1)
project(freelancervk CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../../../engine/fldata fldata)

add_library(freelancervk SHARED main.cpp audio_android.cpp)
target_compile_options(freelancervk PRIVATE -Wall -Wextra)

find_library(ANDROID_LIB android)
find_library(LOG_LIB log)
find_library(VULKAN_LIB vulkan)
find_library(AAUDIO_LIB aaudio)
target_link_libraries(freelancervk fldata ${ANDROID_LIB} ${LOG_LIB} ${VULKAN_LIB} ${AAUDIO_LIB})

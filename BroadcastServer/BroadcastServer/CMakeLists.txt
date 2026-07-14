cmake_minimum_required(VERSION 3.10)
project(BroadcastServer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Указываем директорию с исходниками для удобного инклуда
include_directories(${CMAKE_SOURCE_DIR}/src)

# Собираем все .cpp файлы
file(GLOB_RECURSE SOURCES "src/*.cpp")

add_executable(BroadcastServer ${SOURCES})

# Линкуем Winsock2 для Windows
if(WIN32)
    target_link_libraries(BroadcastServer ws2_32)
endif()
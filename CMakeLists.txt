# CMake 最低版本要求
cmake_minimum_required(VERSION 3.10)

# 可选：指定编译器为 clang++
# 可以通过命令行 -DCMAKE_CXX_COMPILER=clang++ 覆盖
set(CMAKE_CXX_COMPILER "clang++")
set(CMAKE_C_COMPILER "clang")

# 项目名称和语言
project(HLS VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_BUILD_TYPE Debug)

# 设置 C++ 标准为 C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)


# 输出编译信息
message(STATUS "C++ compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ standard: ${CMAKE_CXX_STANDARD}")

# 包含头文件目录
include_directories(${CMAKE_SOURCE_DIR}/Depends/Include)
include_directories(${CMAKE_SOURCE_DIR}/Src) 
include_directories(${CMAKE_SOURCE_DIR}/Include)

# 链接库目录
link_directories(${CMAKE_SOURCE_DIR}/Depends/Libs/curl
                 ${CMAKE_SOURCE_DIR}/Depends/Libs/openssl
                 ${CMAKE_SOURCE_DIR}/Depends/Libs/log)

# 添加可执行文件
file(GLOB_RECURSE SRC_FILES "Src/*.cc")
add_executable(hls 
    Hls.cc
    ${SRC_FILES}
)

# 链接库
target_link_libraries(hls curl ssl crypto log)

# 可选：添加其他链接库，如 pthread、dl（如果需要）
# target_link_libraries(hls pthread dl)

# 添加测试可执行文件
add_executable(test_http
    tests/test_http.cc
    ${SRC_FILES}
)
target_link_libraries(test_http curl ssl crypto log pthread dl)

add_executable(test_hlsclientimpl
    tests/test_hlsclientimpl.cc
    ${SRC_FILES}
)
target_link_libraries(test_hlsclientimpl curl ssl crypto log pthread dl)

add_executable(test_m3u8_parser
    tests/test_m3u8_parser.cc
    ${SRC_FILES}
)
target_link_libraries(test_m3u8_parser curl ssl crypto log pthread dl)

# 安装目标（可选）
# install(TARGETS hls DESTINATION bin)
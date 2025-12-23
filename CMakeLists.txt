cmake_minimum_required(VERSION 3.14)

project(MercatorSandBox)

FILE(GLOB SOURCE *.cpp *.c)
FILE(GLOB HEADER *.hpp *.h)


# Qt
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
find_package(
            Qt5 
            PATHS ${CMAKE_SOURCE_DIR}/../DevSim/3rd_party/qt-5.12.11-x64-vs2017/lib/cmake
            REQUIRED
            COMPONENTS Core Widgets OpenGL WinExtras
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


add_executable(${PROJECT_NAME} ${SOURCE} ${HEADER})


target_include_directories(
                        ${PROJECT_NAME} 
                        PUBLIC
                        ${CMAKE_BINARY_DIR}
)


target_link_libraries(
                        ${PROJECT_NAME} 
                        PUBLIC
                        Qt5::Core
                        Qt5::Widgets
                        Qt5::OpenGL
                        Qt5::WinExtras      
)
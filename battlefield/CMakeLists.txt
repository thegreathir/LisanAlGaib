cmake_minimum_required(VERSION 3.24)

project(battlefield VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(rcssserver CONFIG REQUIRED)
find_package(librcsc CONFIG REQUIRED)
find_package(helios-base CONFIG REQUIRED)

add_executable(verify_ports_link
  tests/verify_ports_link.cpp
)

target_compile_definitions(verify_ports_link
  PRIVATE
    HELIOS_BASE_DATADIR_PATH="${HELIOS_BASE_DATADIR}"
)

target_link_libraries(verify_ports_link
  PRIVATE
    rcssserver::rcssbase
    rcssserver::rcssnet
    rcssserver::rcssconfparser
    rcssserver::rcssgz
    rcssserver::rcssclangparser
    librcsc::rcsc
    helios-base::player
    helios-base::coach
    helios-base::trainer
)

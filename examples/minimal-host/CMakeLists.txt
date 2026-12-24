cmake_minimum_required(VERSION 3.21)
project(minimal-host LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(USE_INSTALLED_AICHAT "Use find_package(AIChatQt) instead of add_subdirectory" OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network WebChannel WebEngineWidgets)

if(USE_INSTALLED_AICHAT)
  find_package(AIChatQt REQUIRED)
else()
  # In a real host this is the submodule: add_subdirectory(aichat)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../.. aichat)
endif()

add_executable(minimal-host main.cpp)
target_link_libraries(minimal-host PRIVATE AIChatQt::ui Qt6::Widgets)
set_target_properties(minimal-host PROPERTIES MACOSX_BUNDLE OFF WIN32_EXECUTABLE OFF)

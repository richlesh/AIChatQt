cmake_minimum_required(VERSION 3.21)
project(AIChatQt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(AICHATQT_BUILD_PROOF "Build the Stage 0 WebEngine proof (needs QtWebEngine)" ON)
option(AICHATQT_BUILD_TESTS "Build the core tests" ON)
option(AICHATQT_BUILD_UI "Build aichat-ui and aichat-app (needs QtWebEngine)" ON)

enable_testing()
add_subdirectory(core)

add_executable(aichat-cli cli/main.cpp)
target_link_libraries(aichat-cli PRIVATE aichat-core)

if(AICHATQT_BUILD_UI AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ui/CMakeLists.txt)
  add_subdirectory(ui)
endif()

if(AICHATQT_BUILD_PROOF)
  find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network WebChannel WebEngineWidgets)
  # Stage 0: proves QtWebEngine + QWebChannel + the chat's JS assets on each target.
  qt_add_executable(webengine-proof
    src/proof_main.cpp
    resources/web.qrc
  )
  target_compile_definitions(webengine-proof PRIVATE APP_VERSION="${PROJECT_VERSION}")
  target_link_libraries(webengine-proof PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::WebChannel Qt6::WebEngineWidgets)
  set_target_properties(webengine-proof PROPERTIES MACOSX_BUNDLE FALSE WIN32_EXECUTABLE FALSE)
  add_test(NAME webengine-proof COMMAND webengine-proof --selftest)
  set_tests_properties(webengine-proof PROPERTIES TIMEOUT 90)
endif()

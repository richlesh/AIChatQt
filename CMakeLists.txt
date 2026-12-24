cmake_minimum_required(VERSION 3.21)
project(AIChatQt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# When embedded in a host (add_subdirectory / git submodule) only the libraries are built by default.
if(PROJECT_IS_TOP_LEVEL)
  set(_aichat_dev ON)
else()
  set(_aichat_dev OFF)
endif()

option(AICHATQT_BUILD_PROOF "Build the Stage 0 WebEngine proof (needs QtWebEngine)" ${_aichat_dev})
option(AICHATQT_BUILD_TESTS "Build the tests" ${_aichat_dev})
option(AICHATQT_BUILD_UI "Build aichat-ui (needs QtWebEngine)" ON)
option(AICHATQT_BUILD_APP "Build the aichat-app test host" ${_aichat_dev})
option(AICHATQT_BUILD_CLI "Build aichat-cli" ${_aichat_dev})
option(AICHATQT_INSTALL "Generate install rules and the AIChatQt CMake package" ${_aichat_dev})

if(PROJECT_IS_TOP_LEVEL)
  enable_testing()
endif()
add_subdirectory(core)

if(AICHATQT_BUILD_CLI)
  add_executable(aichat-cli cli/main.cpp)
  target_link_libraries(aichat-cli PRIVATE aichat-core)
endif()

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

if(AICHATQT_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)
  set(_cfgdir ${CMAKE_INSTALL_LIBDIR}/cmake/AIChatQt)
  install(EXPORT AIChatQtTargets NAMESPACE AIChatQt:: DESTINATION ${_cfgdir})
  configure_package_config_file(cmake/AIChatQtConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/AIChatQtConfig.cmake INSTALL_DESTINATION ${_cfgdir})
  write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/AIChatQtConfigVersion.cmake
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/AIChatQtConfig.cmake
                ${CMAKE_CURRENT_BINARY_DIR}/AIChatQtConfigVersion.cmake DESTINATION ${_cfgdir})
endif()

# aichat-ui: Qt Widgets + WebEngine chat panel on top of aichat-core, and aichat-app (test host).
find_package(Qt6 REQUIRED COMPONENTS Widgets WebEngineWidgets WebChannel)

file(GLOB AICHAT_UI_SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB AICHAT_UI_HEADERS CONFIGURE_DEPENDS include/aichat/ui/*.h)
file(GLOB AICHAT_UI_QRC CONFIGURE_DEPENDS resources/*.qrc)
list(FILTER AICHAT_UI_QRC EXCLUDE REGEX "/app\\.qrc$")   # app.qrc belongs to aichat-app only
include(GNUInstallDirs)

add_library(aichat-ui STATIC ${AICHAT_UI_SOURCES} ${AICHAT_UI_HEADERS} ${AICHAT_UI_QRC})
add_library(AIChatQt::ui ALIAS aichat-ui)
target_include_directories(aichat-ui PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(aichat-ui PUBLIC aichat-core Qt6::Widgets Qt6::WebEngineWidgets Qt6::WebChannel)
if(MSVC)
  target_compile_options(aichat-ui PRIVATE /W4 /permissive-)
else()
  target_compile_options(aichat-ui PRIVATE -Wall -Wextra)
endif()

if(AICHATQT_BUILD_APP)
  file(GLOB AICHAT_APP_SOURCES CONFIGURE_DEPENDS app/*.cpp)
  set(AICHAT_APP_QRC "")
  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/app.qrc)
    set(AICHAT_APP_QRC resources/app.qrc)
  endif()
  set(AICHAT_PKG_DIR ${PROJECT_SOURCE_DIR}/packaging)
  set(AICHAT_APP_ICONS "")
  if(WIN32)
    list(APPEND AICHAT_APP_ICONS ${AICHAT_PKG_DIR}/windows/AIChatQt.rc)
  elseif(APPLE)
    set(AICHAT_ICNS ${AICHAT_PKG_DIR}/icons/AIChatQt.icns)
    set_source_files_properties(${AICHAT_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    list(APPEND AICHAT_APP_ICONS ${AICHAT_ICNS})
  endif()
  add_executable(aichat-app ${AICHAT_APP_SOURCES} ${AICHAT_APP_QRC} ${AICHAT_APP_ICONS})
  target_link_libraries(aichat-app PRIVATE aichat-ui)
  set_target_properties(aichat-app PROPERTIES
    OUTPUT_NAME AIChatQt
    MACOSX_BUNDLE ON
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE_INFO_PLIST ${AICHAT_PKG_DIR}/macos/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME AIChatQt
    MACOSX_BUNDLE_GUI_IDENTIFIER com.glowingcat.aichatqt
    MACOSX_BUNDLE_ICON_FILE AIChatQt.icns
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
endif()

if(AICHATQT_INSTALL)
  set_target_properties(aichat-ui PROPERTIES EXPORT_NAME ui)
  install(TARGETS aichat-ui EXPORT AIChatQtTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
  install(DIRECTORY include/aichat DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN "*.h")
endif()

if(AICHATQT_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  file(GLOB AICHAT_UI_TEST_SOURCES CONFIGURE_DEPENDS tests/test_*.cpp)
  foreach(src ${AICHAT_UI_TEST_SOURCES})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    # The host-app test uses the demo app's own resources (system_prompt.md).
    if(name STREQUAL "test_app_host" AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/app.qrc)
      target_sources(${name} PRIVATE resources/app.qrc)
    endif()
    target_link_libraries(${name} PRIVATE aichat-ui Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 120 ENVIRONMENT "AICHAT_LANG=en")   # tests assert English texts
  endforeach()
endif()

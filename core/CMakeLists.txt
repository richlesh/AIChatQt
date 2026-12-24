# aichat-core: headless library (QtCore + QtNetwork only, no GUI). Qt 6.4 or newer.
find_package(Qt6 REQUIRED COMPONENTS Core Network)

include(FetchContent)
include(GNUInstallDirs)

# Third-party dependencies. Their option variables are set only while they are configured and
# restored afterwards, so a host that uses the same libraries sees no change.
option(AICHATQT_USE_SYSTEM_YAML_CPP "Use an installed yaml-cpp (find_package) instead of fetching it" OFF)

macro(_aichat_push_opt name value)
  if(DEFINED CACHE{${name}})
    set(_aichat_saved_${name} "${${name}}")
    set(_aichat_had_${name} TRUE)
  else()
    set(_aichat_had_${name} FALSE)
  endif()
  set(${name} ${value} CACHE BOOL "" FORCE)
  list(APPEND _aichat_pushed ${name})
endmacro()
macro(_aichat_pop_opts)
  foreach(_n ${_aichat_pushed})
    if(_aichat_had_${_n})
      set(${_n} "${_aichat_saved_${_n}}" CACHE BOOL "" FORCE)
    else()
      unset(${_n} CACHE)
    endif()
  endforeach()
  set(_aichat_pushed "")
endmacro()

set(AICHAT_BUNDLED_DEPS "")   # targets of fetched deps, installed with the libraries
if(AICHATQT_USE_SYSTEM_YAML_CPP)
  find_package(yaml-cpp REQUIRED)
  if(NOT TARGET yaml-cpp::yaml-cpp AND TARGET yaml-cpp)
    add_library(yaml-cpp::yaml-cpp ALIAS yaml-cpp)   # yaml-cpp < 0.8 exports "yaml-cpp" only
  endif()
elseif(NOT TARGET yaml-cpp::yaml-cpp)
  set(_aichat_saved_policy_min "${CMAKE_POLICY_VERSION_MINIMUM}")
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)   # yaml-cpp 0.8.0 declares an old minimum; CMake 4 rejects it
  _aichat_push_opt(YAML_CPP_BUILD_TESTS OFF)
  _aichat_push_opt(YAML_CPP_BUILD_TOOLS OFF)
  _aichat_push_opt(YAML_CPP_BUILD_CONTRIB OFF)
  _aichat_push_opt(YAML_CPP_INSTALL OFF)
  FetchContent_Declare(yaml-cpp GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git GIT_TAG 0.8.0)
  FetchContent_MakeAvailable(yaml-cpp)
  _aichat_pop_opts()
  set(CMAKE_POLICY_VERSION_MINIMUM "${_aichat_saved_policy_min}")
  list(APPEND AICHAT_BUNDLED_DEPS yaml-cpp)
endif()

# cmark-gfm: GFM-capable CommonMark renderer used by ChatHtmlRenderer (Java: commonmark-java 0.24.0 with
# tables, strikethrough, task lists and autolink). Static, PRIVATE, tests off.
if(NOT TARGET libcmark-gfm_static)
  set(_aichat_saved_policy_min "${CMAKE_POLICY_VERSION_MINIMUM}")
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  _aichat_push_opt(CMARK_TESTS OFF)
  _aichat_push_opt(CMARK_SHARED OFF)
  _aichat_push_opt(CMARK_STATIC ON)
  _aichat_push_opt(CMARK_LIB_FUZZER OFF)
  _aichat_push_opt(CMARK_FUZZ_QUADRATIC OFF)
  FetchContent_Declare(cmark-gfm GIT_REPOSITORY https://github.com/github/cmark-gfm.git GIT_TAG 0.29.0.gfm.13)
  set(_aichat_saved_build_type "${CMAKE_BUILD_TYPE}")
  FetchContent_MakeAvailable(cmark-gfm)
  if(NOT _aichat_saved_build_type)
    unset(CMAKE_BUILD_TYPE CACHE)   # cmark-gfm forces "Release" into the cache when none is set; do not leak that
  endif()
  _aichat_pop_opts()
  set(CMAKE_POLICY_VERSION_MINIMUM "${_aichat_saved_policy_min}")
  # cmark-gfm installs itself (library, headers, cmark-gfm program) unconditionally: keep that out of
  # the host's `cmake --install`. Our own install() below ships the two static libraries.
  set_property(DIRECTORY ${cmark-gfm_SOURCE_DIR} PROPERTY EXCLUDE_FROM_ALL ON)
  foreach(_t libcmark-gfm_static libcmark-gfm-extensions_static)
    if(MSVC)
      target_compile_options(${_t} PRIVATE /w)      # third-party code: no warnings
    else()
      target_compile_options(${_t} PRIVATE -w)
    endif()
  endforeach()
  list(APPEND AICHAT_BUNDLED_DEPS libcmark-gfm_static libcmark-gfm-extensions_static)
endif()

# Sources and resources are globbed so parallel work on different files never touches this file.
file(GLOB AICHAT_CORE_SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB AICHAT_CORE_HEADERS CONFIGURE_DEPENDS include/aichat/*.h)
file(GLOB AICHAT_CORE_QRC CONFIGURE_DEPENDS resources/*.qrc)

add_library(aichat-core STATIC ${AICHAT_CORE_SOURCES} ${AICHAT_CORE_HEADERS} ${AICHAT_CORE_QRC})
add_library(AIChatQt::core ALIAS aichat-core)
target_include_directories(aichat-core PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(aichat-core PUBLIC Qt6::Core Qt6::Network PRIVATE yaml-cpp::yaml-cpp libcmark-gfm-extensions_static libcmark-gfm_static)
# Translations: translations/aichat_<lang>.ts (generated once from the Java bundles by
# tools/properties_to_ts.py) are compiled with lrelease and embedded as :/aichat/i18n/aichat_<lang>.qm.
# Needs Qt LinguistTools (Ubuntu: qt6-l10n-tools; macOS: brew qt; Windows/Qt installer: included).
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
file(GLOB AICHAT_TS_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../translations/aichat_*.ts)
qt_add_lrelease(aichat-core TS_FILES ${AICHAT_TS_FILES} QM_FILES_OUTPUT_VARIABLE AICHAT_QM_FILES)
# Embed the .qm files with a plain rcc step compiled into aichat-core itself. (qt_add_resources on a
# static library creates an object library whose export breaks find_package(AIChatQt) consumers.)
set(_aichat_i18n_qrc "${CMAKE_CURRENT_BINARY_DIR}/aichat_i18n.qrc")
set(_aichat_i18n_xml "<RCC>\n  <qresource prefix=\"/aichat/i18n\">\n")
foreach(_qm ${AICHAT_QM_FILES})
  get_filename_component(_qm_name "${_qm}" NAME)
  string(APPEND _aichat_i18n_xml "    <file alias=\"${_qm_name}\">${_qm}</file>\n")
endforeach()
string(APPEND _aichat_i18n_xml "  </qresource>\n</RCC>\n")
file(GENERATE OUTPUT "${_aichat_i18n_qrc}" CONTENT "${_aichat_i18n_xml}")
set(_aichat_i18n_cpp "${CMAKE_CURRENT_BINARY_DIR}/qrc_aichat_i18n.cpp")
add_custom_command(OUTPUT "${_aichat_i18n_cpp}"
  COMMAND Qt6::rcc --name aichat_i18n --output "${_aichat_i18n_cpp}" "${_aichat_i18n_qrc}"
  DEPENDS ${AICHAT_QM_FILES} "${_aichat_i18n_qrc}"
  COMMENT "Embedding AIChat translations"
  VERBATIM)
set_source_files_properties("${_aichat_i18n_cpp}" PROPERTIES SKIP_AUTOGEN ON GENERATED ON)
target_sources(aichat-core PRIVATE "${_aichat_i18n_cpp}")
set(AICHAT_TS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../translations")

# cmark-gfm ships no usable include-dir usage requirements; add them as SYSTEM so its headers stay warning-free.
target_include_directories(aichat-core SYSTEM PRIVATE
  $<BUILD_INTERFACE:${cmark-gfm_SOURCE_DIR}/src> $<BUILD_INTERFACE:${cmark-gfm_BINARY_DIR}/src>
  $<BUILD_INTERFACE:${cmark-gfm_SOURCE_DIR}/extensions> $<BUILD_INTERFACE:${cmark-gfm_BINARY_DIR}/extensions>)
target_compile_definitions(aichat-core PRIVATE CMARK_GFM_STATIC_DEFINE CMARK_GFM_EXTENSIONS_STATIC_DEFINE)
if(MSVC)
  target_compile_options(aichat-core PRIVATE /W4 /permissive-)
else()
  target_compile_options(aichat-core PRIVATE -Wall -Wextra)
endif()

# Install: the static library, its public headers, and the bundled static deps it links PRIVATE
# (a static library's private link dependencies still have to be present for its consumers).
if(AICHATQT_INSTALL)
  foreach(_d ${AICHAT_BUNDLED_DEPS})
    set_target_properties(${_d} PROPERTIES EXPORT_NAME aichat_${_d})
  endforeach()
  set_target_properties(aichat-core PROPERTIES EXPORT_NAME core)
  install(TARGETS aichat-core ${AICHAT_BUNDLED_DEPS} EXPORT AIChatQtTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
  install(DIRECTORY include/aichat DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN "*.h")
endif()

if(AICHATQT_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  # Every tests/test_*.cpp becomes its own executable and ctest test (test_<name>).
  file(GLOB AICHAT_TEST_SOURCES CONFIGURE_DEPENDS tests/test_*.cpp)
  foreach(src ${AICHAT_TEST_SOURCES})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_link_libraries(${name} PRIVATE aichat-core Qt6::Test)
    target_compile_definitions(${name} PRIVATE AICHAT_TS_DIR="${AICHAT_TS_DIR}")
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "AICHAT_LANG=en")   # tests assert the English texts
  endforeach()
endif()

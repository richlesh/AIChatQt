# aichat-core: headless library (QtCore + QtNetwork only, no GUI). Qt 6.4 or newer.
find_package(Qt6 REQUIRED COMPONENTS Core Network)

include(FetchContent)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)   # yaml-cpp 0.8.0 declares an old minimum; CMake 4 rejects it
set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(yaml-cpp GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git GIT_TAG 0.8.0)
FetchContent_MakeAvailable(yaml-cpp)

# cmark-gfm: GFM-capable CommonMark renderer used by ChatHtmlRenderer (Java: commonmark-java 0.24.0 with
# tables, strikethrough, task lists and autolink). Static, PRIVATE, tests off.
set(CMARK_TESTS OFF CACHE BOOL "" FORCE)
set(CMARK_SHARED OFF CACHE BOOL "" FORCE)
set(CMARK_STATIC ON CACHE BOOL "" FORCE)
set(CMARK_LIB_FUZZER OFF CACHE BOOL "" FORCE)
set(CMARK_FUZZ_QUADRATIC OFF CACHE BOOL "" FORCE)
FetchContent_Declare(cmark-gfm GIT_REPOSITORY https://github.com/github/cmark-gfm.git GIT_TAG 0.29.0.gfm.13)
set(_aichat_saved_build_type "${CMAKE_BUILD_TYPE}")
FetchContent_MakeAvailable(cmark-gfm)
if(NOT _aichat_saved_build_type)
  unset(CMAKE_BUILD_TYPE CACHE)   # cmark-gfm forces "Release" into the cache when none is set; do not leak that
endif()
foreach(_t libcmark-gfm_static libcmark-gfm-extensions_static)
  if(MSVC)
    target_compile_options(${_t} PRIVATE /w)      # third-party code: no warnings
  else()
    target_compile_options(${_t} PRIVATE -w)
  endif()
endforeach()

# Sources and resources are globbed so parallel work on different files never touches this file.
file(GLOB AICHAT_CORE_SOURCES CONFIGURE_DEPENDS src/*.cpp)
file(GLOB AICHAT_CORE_HEADERS CONFIGURE_DEPENDS include/aichat/*.h)
file(GLOB AICHAT_CORE_QRC CONFIGURE_DEPENDS resources/*.qrc)

add_library(aichat-core STATIC ${AICHAT_CORE_SOURCES} ${AICHAT_CORE_HEADERS} ${AICHAT_CORE_QRC})
target_include_directories(aichat-core PUBLIC include)
target_link_libraries(aichat-core PUBLIC Qt6::Core Qt6::Network PRIVATE yaml-cpp::yaml-cpp libcmark-gfm-extensions_static libcmark-gfm_static)
# cmark-gfm ships no usable include-dir usage requirements; add them as SYSTEM so its headers stay warning-free.
target_include_directories(aichat-core SYSTEM PRIVATE
  ${cmark-gfm_SOURCE_DIR}/src ${cmark-gfm_BINARY_DIR}/src
  ${cmark-gfm_SOURCE_DIR}/extensions ${cmark-gfm_BINARY_DIR}/extensions)
target_compile_definitions(aichat-core PRIVATE CMARK_GFM_STATIC_DEFINE CMARK_GFM_EXTENSIONS_STATIC_DEFINE)
if(MSVC)
  target_compile_options(aichat-core PRIVATE /W4 /permissive-)
else()
  target_compile_options(aichat-core PRIVATE -Wall -Wextra)
endif()

if(AICHATQT_BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  # Every tests/test_*.cpp becomes its own executable and ctest test (test_<name>).
  file(GLOB AICHAT_TEST_SOURCES CONFIGURE_DEPENDS tests/test_*.cpp)
  foreach(src ${AICHAT_TEST_SOURCES})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_link_libraries(${name} PRIVATE aichat-core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
  endforeach()
endif()

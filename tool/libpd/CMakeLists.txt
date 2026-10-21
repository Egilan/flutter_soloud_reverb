# Builds the libpd static library artifacts consumed by hook/build.dart
# (libpd/prebuild/<target>/). Run through scripts/build_libpd.py, one target
# per invocation. This wraps libpd's own CMake build (third_party/libpd
# submodule) so its feature probes and source selection stay authoritative.
cmake_minimum_required(VERSION 3.25)
project(flutter_soloud_libpd_artifact C)

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(LIBPD_ROOT "${REPO_ROOT}/third_party/libpd")

set(LIBPD_STATIC ON CACHE BOOL "" FORCE)
set(LIBPD_SHARED OFF CACHE BOOL "" FORCE)
set(PD_UTILS ON CACHE BOOL "" FORCE)
set(PD_EXTRA ON CACHE BOOL "" FORCE)
set(PD_MULTI OFF CACHE BOOL "" FORCE)
set(PD_LOCALE ON CACHE BOOL "" FORCE)
set(PD_BUILD_C_EXAMPLES OFF CACHE BOOL "" FORCE)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The plugin is compiled by native_toolchain_c with cl.exe defaults, i.e. the
# static CRT (/MT). libpd must match or the link fails on __imp_* CRT symbols.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
if(MSVC)
  # libpd also edits CMAKE_C_FLAGS directly; cover that path too.
  foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    string(REPLACE "/MD" "/MT" CMAKE_C_FLAGS_${config} "${CMAKE_C_FLAGS_${config}}")
  endforeach()
  string(REPLACE "/MD" "/MT" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
endif()

add_subdirectory("${LIBPD_ROOT}" libpd)

if(ANDROID)
  # glob() is API 28+; Pure Data's x_file.c only needs a "no matches" stub.
  target_include_directories(libpd_static BEFORE PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/android")
endif()

install(TARGETS libpd_static ARCHIVE DESTINATION lib)
install(FILES
  "${LIBPD_ROOT}/libpd_wrapper/z_libpd.h"
  "${LIBPD_ROOT}/pure-data/src/m_pd.h"
  DESTINATION include)

if(MSVC)
  if(NOT EXISTS "${PTHREADS_DLL}")
    message(FATAL_ERROR "Pass -DPTHREADS_DLL=<path to pthreadVC3.dll> (PThreads4W)")
  endif()
  install(FILES "${PTHREADS_LIB}" DESTINATION lib RENAME pthreadVC3.lib)
  install(FILES "${PTHREADS_DLL}" DESTINATION bin RENAME pthreadVC3.dll)
endif()

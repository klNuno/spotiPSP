cmake_minimum_required(VERSION 3.16)
project(spotiPSP C CXX)
set(CMAKE_CXX_STANDARD 17)
add_compile_options(-Os -G0 -ffunction-sections -fdata-sections -fmerge-all-constants -fvisibility=hidden)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-rtti> $<$<COMPILE_LANGUAGE:CXX>:-fvisibility-inlines-hidden>)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-include> $<$<COMPILE_LANGUAGE:CXX>:cstdint>)
add_compile_definitions(BELL_USE_MBEDTLS USE_DEFAULT_STDLIB=1 PB_ENABLE_MALLOC PB_FIELD_32BIT)
# Ours instead of the ones of the SDK: see src/Sockets.cpp and src/Waits.cpp.
add_link_options(-Wl,--wrap=select,--wrap=gethostbyname,--wrap=pte_osSemaphoreCancellablePend,--wrap=__errno)
include_directories(include vendor vendor/cspot/include vendor/cspot/generated
  vendor/cspot/bell/include vendor/cspot/bell/include/platform
  vendor/cspot/bell/tremor vendor/cspot/bell/cJSON vendor/cspot/bell/nanopb)
set(SPOTIPSP_DEPS "${CMAKE_SOURCE_DIR}/build/deps/install")
# Not those of the SDK: twice the size, and keys anyone can guess (src/Random.cpp).
if(NOT EXISTS "${SPOTIPSP_DEPS}/lib/libcurl.a" OR NOT EXISTS "${SPOTIPSP_DEPS}/lib/libmbedtls.a")
  message(FATAL_ERROR "Build with tools/build.sh, which makes mbedTLS and curl first")
endif()
include_directories(BEFORE "${SPOTIPSP_DEPS}/include")
set(SPOTIPSP_NET_LIBS
  "${SPOTIPSP_DEPS}/lib/libcurl.a"
  "${SPOTIPSP_DEPS}/lib/libmbedtls.a"
  "${SPOTIPSP_DEPS}/lib/libmbedx509.a"
  "${SPOTIPSP_DEPS}/lib/libmbedcrypto.a")
file(GLOB CSPOT vendor/cspot/src/*.cpp vendor/cspot/generated/protobuf/*.c)
list(FILTER CSPOT EXCLUDE REGEX "ZeroconfAuthenticator.cpp$")
file(GLOB BELL vendor/cspot/bell/src/*.cpp vendor/cspot/bell/src/*.c
  vendor/cspot/bell/tremor/*.c vendor/cspot/bell/nanopb/*.c)
list(FILTER BELL EXCLUDE REGEX "(CryptoOpenSSL|HTTPClient|HTTPStream|HTTPServer|MpegDashDemuxer|DecoderGlobals|ivorbisfile_example)\\.(cpp|c)$")
add_library(cspot STATIC ${CSPOT} ${BELL} vendor/cspot/bell/cJSON/cJSON.c
  vendor/cspot/bell/src/platform/linux/WrappedSemaphore.cpp
  vendor/cspot/bell/src/platform/linux/MDNSService.cpp)
target_compile_options(cspot PRIVATE -includearpa/inet.h)
target_include_directories(cspot BEFORE PRIVATE vendor/cspot/include)
file(GLOB APP CONFIGURE_DEPENDS src/*.cpp)
add_executable(spotipsp ${APP})
target_compile_definitions(spotipsp PRIVATE SPOTIPSP_PSP)
# The Vorbis decoder runs all the time: a few percent fewer cycles than -O2.
file(GLOB TREMOR CONFIGURE_DEPENDS vendor/cspot/bell/tremor/*.c)
set_source_files_properties(${TREMOR} PROPERTIES COMPILE_OPTIONS -O3)
set_source_files_properties(src/Art.cpp src/Draw.cpp vendor/cspot/src/Shannon.cpp PROPERTIES COMPILE_OPTIONS -O2)
file(GLOB NO_UNWIND_C vendor/cspot/generated/protobuf/*.c vendor/cspot/bell/nanopb/*.c vendor/cspot/bell/cJSON/cJSON.c)
set_source_files_properties(${NO_UNWIND_C} PROPERTIES COMPILE_OPTIONS "-fno-asynchronous-unwind-tables;-fno-unwind-tables")
option(SPOTIPSP_DEVKIT "Enable local diagnostic command files" OFF)
if(SPOTIPSP_DEVKIT)
  target_compile_definitions(spotipsp PRIVATE SPOTIPSP_DEVKIT)
  target_compile_definitions(cspot PRIVATE SPOTIPSP_DEVKIT)
else()
  target_compile_definitions(spotipsp PRIVATE SPOTIPSP_NO_DEBUG_LOG)
  target_compile_definitions(cspot PRIVATE SPOTIPSP_NO_DEBUG_LOG)
endif()
target_link_options(spotipsp PRIVATE -Wl,--gc-sections)
target_link_libraries(spotipsp cspot ${SPOTIPSP_NET_LIBS} m
  pspgu pspge pspdisplay pspctrl pspaudio psppower psphprm pspnet_apctl
  pspnet pspwlan pspdebug psprtc)
create_pbp_file(TARGET spotipsp TITLE spotiPSP MEMSIZE 1 BUILD_PRX
  ICON_PATH ${CMAKE_SOURCE_DIR}/xmb/ICON0.PNG BACKGROUND_PATH ${CMAKE_SOURCE_DIR}/xmb/PIC1.PNG)
add_custom_command(TARGET spotipsp POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets)
# Both are put in place when the program links: a changed picture links it again.
file(GLOB_RECURSE packed CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/* ${CMAKE_SOURCE_DIR}/xmb/*)
set_target_properties(spotipsp PROPERTIES LINK_DEPENDS "${packed}")
add_executable(probe tests/probe.cpp src/Utils.cpp src/Dns.cpp src/Sockets.cpp src/Waits.cpp src/PspClock.cpp src/Random.cpp)
target_link_options(probe PRIVATE -Wl,--gc-sections)
target_link_libraries(probe ${SPOTIPSP_NET_LIBS} m pspdebug pspge pspdisplay
  pspctrl psppower pspnet_apctl pspnet pspwlan psprtc)
create_pbp_file(TARGET probe TITLE "spotiPSP network probe" MEMSIZE 1 OUTPUT_DIR ${CMAKE_BINARY_DIR}/probe-package BUILD_PRX)

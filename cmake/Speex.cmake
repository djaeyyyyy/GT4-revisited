# Speex's decoder (Xiph.org, BSD-3-Clause): the Japanese disc's car narrations are Speex frames
# (docs/formats/sound.md "The car narrations (Japan's disc)"). Fetched at a pinned release and
# built here from the decoder's own sources as a small static library, `speexdec`: floating
# point, no encoder, none of the preprocessor, echo canceller or Ogg tools (Speex's own build
# is autotools only).

include(FetchContent)

FetchContent_Declare(speex
  GIT_REPOSITORY https://github.com/xiph/speex.git
  GIT_TAG Speex-1.2.1
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR no-cmake-build) # (only the sources are wanted: nothing is added as a subdirectory)
FetchContent_MakeAvailable(speex)

set(_speex_lib ${speex_SOURCE_DIR}/libspeex)
add_library(speexdec STATIC
  ${_speex_lib}/bits.c ${_speex_lib}/cb_search.c ${_speex_lib}/filters.c ${_speex_lib}/lsp.c
  ${_speex_lib}/ltp.c ${_speex_lib}/modes.c ${_speex_lib}/modes_wb.c ${_speex_lib}/nb_celp.c
  ${_speex_lib}/quant_lsp.c ${_speex_lib}/sb_celp.c ${_speex_lib}/speex.c ${_speex_lib}/speex_callbacks.c
  ${_speex_lib}/vbr.c ${_speex_lib}/vq.c # (vbr.c: the modes' thresholds)
  # the codebooks
  ${_speex_lib}/exc_5_64_table.c ${_speex_lib}/exc_5_256_table.c ${_speex_lib}/exc_8_128_table.c
  ${_speex_lib}/exc_10_16_table.c ${_speex_lib}/exc_10_32_table.c ${_speex_lib}/exc_20_32_table.c
  ${_speex_lib}/gain_table.c ${_speex_lib}/gain_table_lbr.c ${_speex_lib}/hexc_10_32_table.c
  ${_speex_lib}/hexc_table.c ${_speex_lib}/high_lsp_tables.c ${_speex_lib}/lsp_tables_nb.c)

# speex_config_types.h, which configure would write: the fixed-size integer types.
set(_speex_generated ${CMAKE_BINARY_DIR}/generated/speex)
file(WRITE ${_speex_generated}/speex_config_types.h.new
  "#ifndef __SPEEX_TYPES_H__\n#define __SPEEX_TYPES_H__\n#include <stdint.h>\n"
  "typedef int16_t spx_int16_t;\ntypedef uint16_t spx_uint16_t;\n"
  "typedef int32_t spx_int32_t;\ntypedef uint32_t spx_uint32_t;\n#endif\n")
file(COPY_FILE ${_speex_generated}/speex_config_types.h.new ${_speex_generated}/speex_config_types.h ONLY_IF_DIFFERENT)

target_include_directories(speexdec SYSTEM PUBLIC ${speex_SOURCE_DIR}/include ${_speex_generated})
target_include_directories(speexdec PRIVATE ${_speex_lib})
# The frames' scratch memory on the stack: variable-length arrays, or alloca with MSVC (which has no C99 arrays of
# variable length).
target_compile_definitions(speexdec PRIVATE FLOATING_POINT DISABLE_ENCODER EXPORT=
  $<IF:$<C_COMPILER_ID:MSVC>,USE_ALLOCA,VAR_ARRAYS>)
if(MSVC)
  target_compile_options(speexdec PRIVATE /W0)
else()
  target_compile_options(speexdec PRIVATE -w)
endif()
if(UNIX AND NOT APPLE)
  target_link_libraries(speexdec PUBLIC m)
endif()
if(GT3R_LIBTOOL_QUIET)
  set_target_properties(speexdec PROPERTIES STATIC_LIBRARY_OPTIONS ${GT3R_LIBTOOL_QUIET})
endif()

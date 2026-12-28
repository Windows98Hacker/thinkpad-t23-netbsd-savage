# SPDX-License-Identifier: MIT
#
# Drop-in Meson build file for Mesa Amber 21.3:
#   Place at: src/mesa/drivers/dri/savage/meson.build

files_savage = files(
  'savage_bufmgr.c',
  'savage_bufmgr.h',
  'savage_context.c',
  'savage_context.h',
  'savage_renderbuffer.c',
  'savage_screen.c',
  'savage_screen.h',
  'savage_state.c',
  'savage_state.h',
  'savage_tex.c',
  'savage_tris.c',
)

libsavage_dri = static_library(
  'savage_dri',
  files_savage,
  include_directories : [
    inc_include,
    inc_src,
    inc_mapi,
    inc_mesa,
    inc_dri_common,
    include_directories('include'),
  ],
  c_args : [
    c_vis_args,
    '-DSAVAGE_AMBER_DRI2=1',
  ],
  dependencies : [
    dep_libdrm,
    idep_mesautil,
    idep_nir_headers,
    idep_xmlconfig,
  ],
  gnu_symbol_visibility : 'hidden',
)

dri_drivers += libsavage_dri
dri_sym_config.set('savage', 'savage')
dri_link += 'savage_dri.so'

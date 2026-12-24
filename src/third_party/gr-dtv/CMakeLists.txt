# gr-dtv transmitter blocks (from GNU Radio, GPL-3.0-or-later) compiled
# against a tiny compatibility layer instead of the GNU Radio runtime.
add_library(grdtv_tx STATIC
    compat/fft.cpp
    compat/rs.cpp
    lib/dvbt/dvbt_configure.cc
    lib/dvbt/dvbt_energy_dispersal_impl.cc
    lib/dvbt/dvbt_reed_solomon_enc_impl.cc
    lib/dvbt/dvbt_convolutional_interleaver_impl.cc
    lib/dvbt/dvbt_inner_coder_impl.cc
    lib/dvbt/dvbt_bit_inner_interleaver_impl.cc
    lib/dvbt/dvbt_symbol_inner_interleaver_impl.cc
    lib/dvbt/dvbt_map_impl.cc
    lib/dvbt/dvbt_reference_signals_impl.cc
    lib/dvb/dvb_bbheader_bb_impl.cc
    lib/dvb/dvb_bbscrambler_bb_impl.cc
    lib/dvb/dvb_bch_bb_impl.cc
    lib/dvb/dvb_ldpc_bb_impl.cc
    lib/dvbt2/dvbt2_interleaver_bb_impl.cc
    lib/dvbt2/dvbt2_modulator_bc_impl.cc
    lib/dvbt2/dvbt2_cellinterleaver_cc_impl.cc
    lib/dvbt2/dvbt2_framemapper_cc_impl.cc
    lib/dvbt2/dvbt2_freqinterleaver_cc_impl.cc
    lib/dvbt2/dvbt2_pilotgenerator_cc_impl.cc
    lib/dvbt2/dvbt2_p1insertion_cc_impl.cc
    lib/dvbs2/dvbs2_interleaver_bb_impl.cc
    lib/dvbs2/dvbs2_modulator_bc_impl.cc
    lib/dvbs2/dvbs2_physical_cc_impl.cc
)
target_include_directories(grdtv_tx PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/compat
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/lib)
target_compile_features(grdtv_tx PUBLIC cxx_std_17)
if(TVFORGE_HAVE_FFTW)
    target_compile_definitions(grdtv_tx PRIVATE TVFORGE_HAVE_FFTW=1)
    target_link_libraries(grdtv_tx PRIVATE tvforge_fftw)
endif()
set_target_properties(grdtv_tx PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(grdtv_tx PRIVATE ${TVFORGE_OPT_FLAGS} ${TVFORGE_NO_WARNINGS})

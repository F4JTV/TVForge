# Analogue TV signal generator from hacktv by Philip Heron (GPL-3.0-or-later),
# Ubuntu source package hacktv 0+git20230104. Only the signal generation
# modules are used (no FFmpeg input, no SDR output). TVForge changes are marked
# "TVForge" in the sources (sound-only rendering, teletext header label, FM
# split, fixes, Windows portability in tvforge_compat.h).
add_library(hacktv_core STATIC
    video.c nicam728.c dance.c mac.c teletext.c wss.c vbidata.c fir.c common.c
    vits.c videocrypt.c videocrypts.c syster.c acp.c eurocrypt.c tvforge_tv.c
)
set_target_properties(hacktv_core PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(hacktv_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(hacktv_core PRIVATE ${TVFORGE_OPT_FLAGS} ${TVFORGE_NO_WARNINGS})
target_link_libraries(hacktv_core PUBLIC Threads::Threads)
if(NOT WIN32)
    target_link_libraries(hacktv_core PUBLIC m)
endif()

# Pinned libopenmpt source and the minimal baseline used by the M4b offline
# music slice.  The makefile release archive has no CMakeLists.txt, so the
# translation units are listed explicitly instead of globbing a host-dependent
# source tree.  No archive, object file or library is vendored in this repo.

include_guard(GLOBAL)
include(FetchContent)

set(EPIC_LIBOPENMPT_VERSION "0.8.11")
set(EPIC_LIBOPENMPT_TAG "libopenmpt-0.8.11")
set(EPIC_LIBOPENMPT_COMMIT "d11e2f5b83686aba96e8d100fa25463ba819e5f7")
set(EPIC_LIBOPENMPT_URL
    "https://lib.openmpt.org/files/libopenmpt/src/libopenmpt-0.8.11+release.makefile.tar.gz")
set(EPIC_LIBOPENMPT_SHA256
    "ae4066f3b1d2d1dd7989d6cefd94a01a3b4c4ef486a534e4bdb3a70eaad755ca")

FetchContent_Declare(epic_libopenmpt_source
    URL "${EPIC_LIBOPENMPT_URL}"
    URL_HASH "SHA256=${EPIC_LIBOPENMPT_SHA256}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
# The archive intentionally has no CMakeLists.txt; MakeAvailable therefore
# only downloads/extracts it and does not add an upstream project.
FetchContent_MakeAvailable(epic_libopenmpt_source)
set(EPIC_LIBOPENMPT_SOURCE_DIR "${epic_libopenmpt_source_SOURCE_DIR}")

# Fail closed if an archive with the expected hash is ever replaced by a
# differently versioned source tree.  The commit identifies the upstream tag;
# the archive SHA-256 above authenticates the exact packaged contents.
file(STRINGS "${EPIC_LIBOPENMPT_SOURCE_DIR}/libopenmpt/libopenmpt_version.h"
     EPIC_LIBOPENMPT_VERSION_LINES
     REGEX "^#define OPENMPT_API_VERSION_(MAJOR|MINOR|PATCH) ")
foreach(pair IN ITEMS "MAJOR 0" "MINOR 8" "PATCH 11")
    string(REPLACE " " ";" pair_parts "${pair}")
    list(GET pair_parts 0 part)
    list(GET pair_parts 1 expected)
    set(found FALSE)
    foreach(line IN LISTS EPIC_LIBOPENMPT_VERSION_LINES)
        if(line MATCHES "^#define OPENMPT_API_VERSION_${part} ${expected}$")
            set(found TRUE)
        endif()
    endforeach()
    if(NOT found)
        message(FATAL_ERROR "libopenmpt ${part} is not the pinned ${expected}")
    endif()
endforeach()
file(READ "${EPIC_LIBOPENMPT_SOURCE_DIR}/build/svn_version/svn_version.h"
     EPIC_LIBOPENMPT_SVN_VERSION_HEADER)
string(FIND "${EPIC_LIBOPENMPT_SVN_VERSION_HEADER}" "${EPIC_LIBOPENMPT_TAG}"
       EPIC_LIBOPENMPT_TAG_POSITION)
if(EPIC_LIBOPENMPT_TAG_POSITION EQUAL -1)
    message(FATAL_ERROR "The source archive is not tagged ${EPIC_LIBOPENMPT_TAG}")
endif()
message(STATUS "libopenmpt ${EPIC_LIBOPENMPT_VERSION}: ${EPIC_LIBOPENMPT_TAG} "
               "${EPIC_LIBOPENMPT_COMMIT}, 149 baseline translation units")

# This is the 149-TU baseline from the pinned makefile proof: 10 common,
# 115 soundlib, 5 plugin, 11 DMO plugin, 4 sounddsp and 4 C/C++ API files.
# In particular, Reverb.cpp and all plugin files remain present.  NO_REVERB and
# NO_PLUGINS are deliberately not defined (NO_PLUGINS is broken in 0.8.11).
set(EPIC_LIBOPENMPT_SOURCES
    "common/ComponentManager.cpp" "common/Logging.cpp" "common/Profiler.cpp"
    "common/mptFileType.cpp" "common/mptPathString.cpp" "common/mptRandom.cpp"
    "common/mptStringBuffer.cpp" "common/mptTime.cpp" "common/serialization_utils.cpp"
    "common/version.cpp" "soundlib/AudioCriticalSection.cpp" "soundlib/ContainerMMCMP.cpp"
    "soundlib/ContainerPP20.cpp" "soundlib/ContainerUMX.cpp" "soundlib/ContainerXPK.cpp"
    "soundlib/Dlsbank.cpp" "soundlib/Fastmix.cpp" "soundlib/ITCompression.cpp"
    "soundlib/ITTools.cpp" "soundlib/InstrumentExtensions.cpp" "soundlib/InstrumentSynth.cpp"
    "soundlib/Load_667.cpp" "soundlib/Load_669.cpp" "soundlib/Load_amf.cpp"
    "soundlib/Load_ams.cpp" "soundlib/Load_c67.cpp" "soundlib/Load_cba.cpp"
    "soundlib/Load_dbm.cpp" "soundlib/Load_digi.cpp" "soundlib/Load_dmf.cpp"
    "soundlib/Load_dsm.cpp" "soundlib/Load_dsym.cpp" "soundlib/Load_dtm.cpp"
    "soundlib/Load_etx.cpp" "soundlib/Load_far.cpp" "soundlib/Load_fc.cpp"
    "soundlib/Load_fmt.cpp" "soundlib/Load_ftm.cpp" "soundlib/Load_gdm.cpp"
    "soundlib/Load_gmc.cpp" "soundlib/Load_gt2.cpp" "soundlib/Load_ice.cpp"
    "soundlib/Load_imf.cpp" "soundlib/Load_ims.cpp" "soundlib/Load_it.cpp"
    "soundlib/Load_itp.cpp" "soundlib/Load_kris.cpp" "soundlib/Load_mdl.cpp"
    "soundlib/Load_med.cpp" "soundlib/Load_mid.cpp" "soundlib/Load_mo3.cpp"
    "soundlib/Load_mod.cpp" "soundlib/Load_mt2.cpp" "soundlib/Load_mtm.cpp"
    "soundlib/Load_mus_km.cpp" "soundlib/Load_okt.cpp" "soundlib/Load_plm.cpp"
    "soundlib/Load_psm.cpp" "soundlib/Load_pt36.cpp" "soundlib/Load_ptm.cpp"
    "soundlib/Load_puma.cpp" "soundlib/Load_rtm.cpp" "soundlib/Load_s3m.cpp"
    "soundlib/Load_sfx.cpp" "soundlib/Load_stk.cpp" "soundlib/Load_stm.cpp"
    "soundlib/Load_stp.cpp" "soundlib/Load_symmod.cpp" "soundlib/Load_tcb.cpp"
    "soundlib/Load_uax.cpp" "soundlib/Load_ult.cpp" "soundlib/Load_unic.cpp"
    "soundlib/Load_wav.cpp" "soundlib/Load_xm.cpp" "soundlib/Load_xmf.cpp"
    "soundlib/MIDIEvents.cpp" "soundlib/MIDIMacroParser.cpp" "soundlib/MIDIMacros.cpp"
    "soundlib/MODTools.cpp" "soundlib/MPEGFrame.cpp" "soundlib/Message.cpp"
    "soundlib/MixFuncTable.cpp" "soundlib/MixerLoops.cpp" "soundlib/MixerSettings.cpp"
    "soundlib/ModChannel.cpp" "soundlib/ModInstrument.cpp" "soundlib/ModSample.cpp"
    "soundlib/ModSequence.cpp" "soundlib/OPL.cpp" "soundlib/OggStream.cpp"
    "soundlib/Paula.cpp" "soundlib/PlayState.cpp" "soundlib/PlaybackTest.cpp"
    "soundlib/RowVisitor.cpp" "soundlib/S3MTools.cpp" "soundlib/SampleFormatBRR.cpp"
    "soundlib/SampleFormatFLAC.cpp" "soundlib/SampleFormatMP3.cpp" "soundlib/SampleFormatMediaFoundation.cpp"
    "soundlib/SampleFormatOpus.cpp" "soundlib/SampleFormatSFZ.cpp" "soundlib/SampleFormatVorbis.cpp"
    "soundlib/SampleFormats.cpp" "soundlib/SampleIO.cpp" "soundlib/Snd_flt.cpp"
    "soundlib/Snd_fx.cpp" "soundlib/Sndfile.cpp" "soundlib/Sndmix.cpp"
    "soundlib/SoundFilePlayConfig.cpp" "soundlib/Tables.cpp" "soundlib/Tagging.cpp"
    "soundlib/TinyFFT.cpp" "soundlib/UMXTools.cpp" "soundlib/UpgradeModule.cpp"
    "soundlib/WAVTools.cpp" "soundlib/WindowedFIR.cpp" "soundlib/XMTools.cpp"
    "soundlib/load_j2b.cpp" "soundlib/mod_specifications.cpp" "soundlib/modcommand.cpp"
    "soundlib/modsmp_ctrl.cpp" "soundlib/pattern.cpp" "soundlib/patternContainer.cpp"
    "soundlib/tuning.cpp" "soundlib/tuningCollection.cpp" "soundlib/plugins/DigiBoosterEcho.cpp"
    "soundlib/plugins/LFOPlugin.cpp" "soundlib/plugins/PlugInterface.cpp" "soundlib/plugins/PluginManager.cpp"
    "soundlib/plugins/SymMODEcho.cpp" "soundlib/plugins/dmo/Chorus.cpp" "soundlib/plugins/dmo/Compressor.cpp"
    "soundlib/plugins/dmo/DMOPlugin.cpp" "soundlib/plugins/dmo/DMOUtils.cpp" "soundlib/plugins/dmo/Distortion.cpp"
    "soundlib/plugins/dmo/Echo.cpp" "soundlib/plugins/dmo/Flanger.cpp" "soundlib/plugins/dmo/Gargle.cpp"
    "soundlib/plugins/dmo/I3DL2Reverb.cpp" "soundlib/plugins/dmo/ParamEq.cpp" "soundlib/plugins/dmo/WavesReverb.cpp"
    "sounddsp/AGC.cpp" "sounddsp/DSP.cpp" "sounddsp/EQ.cpp"
    "sounddsp/Reverb.cpp" "libopenmpt/libopenmpt_c.cpp" "libopenmpt/libopenmpt_cxx.cpp"
    "libopenmpt/libopenmpt_ext_impl.cpp" "libopenmpt/libopenmpt_impl.cpp"
)
list(LENGTH EPIC_LIBOPENMPT_SOURCES EPIC_LIBOPENMPT_SOURCE_COUNT)
if(NOT EPIC_LIBOPENMPT_SOURCE_COUNT EQUAL 149)
    message(FATAL_ERROR "The pinned libopenmpt baseline must contain exactly 149 translation units")
endif()

set(EPIC_LIBOPENMPT_ABSOLUTE_SOURCES)
foreach(relative IN LISTS EPIC_LIBOPENMPT_SOURCES)
    if(NOT EXISTS "${EPIC_LIBOPENMPT_SOURCE_DIR}/${relative}")
        message(FATAL_ERROR "Pinned libopenmpt source is missing: ${relative}")
    endif()
    list(APPEND EPIC_LIBOPENMPT_ABSOLUTE_SOURCES "${EPIC_LIBOPENMPT_SOURCE_DIR}/${relative}")
endforeach()

add_library(epic_libopenmpt STATIC ${EPIC_LIBOPENMPT_ABSOLUTE_SOURCES})
add_library(epic::libopenmpt ALIAS epic_libopenmpt)
set_target_properties(epic_libopenmpt PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
)
# These are the include roots used by the upstream makefile: -Isrc -Icommon
# -I.  The public root exposes libopenmpt/libopenmpt.h to our C++ wrapper.
target_include_directories(epic_libopenmpt
    PUBLIC "${EPIC_LIBOPENMPT_SOURCE_DIR}"
    PRIVATE "${EPIC_LIBOPENMPT_SOURCE_DIR}/src"
            "${EPIC_LIBOPENMPT_SOURCE_DIR}/common"
)
# LIBOPENMPT_BUILD selects the upstream library defaults (including its normal
# NO_DSP/NO_EQ/NO_AGC settings), but not NO_REVERB or NO_PLUGINS.  Codec and
# audio-device backends are absent because their sources and MPT_WITH_*
# definitions are absent: zlib, mpg123, ogg, vorbis, miniz, minimp3,
# stb_vorbis, portaudio, pulse, SDL, FLAC and sndfile are all disabled.
target_compile_definitions(epic_libopenmpt PRIVATE LIBOPENMPT_BUILD)
if(MSVC)
    # Use cl and the same MSVC CRT as the consuming desktop targets.  Exceptions
    # and RTTI are required by libopenmpt; do not substitute a MinGW archive.
    target_compile_options(epic_libopenmpt PRIVATE /EHsc /GR)
    target_compile_definitions(epic_libopenmpt PRIVATE
        _CRT_SECURE_NO_WARNINGS NOMINMAX UNICODE _UNICODE
    )
else()
    target_compile_options(epic_libopenmpt PRIVATE -fexceptions -frtti)
    if(UNIX)
        target_link_libraries(epic_libopenmpt PUBLIC m ${CMAKE_DL_LIBS} pthread)
    endif()
endif()

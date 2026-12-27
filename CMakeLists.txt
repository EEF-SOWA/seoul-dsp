cmake_minimum_required(VERSION 3.22)
project(HybridWavetable VERSION 0.1.0 LANGUAGES C CXX)

if (APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal macOS build" FORCE)
endif()

# Vendored header-only DSP core (ADAA, half-band oversampling, ZDF/WDF filters,
# solvers, circuit stages). See third_party/eon_dsp/PROVENANCE.md for the pinned
# source revision and the external-dependency audit. Deliberately JUCE-free so
# the same headers can be unit tested and reused outside JUCE.
add_library(eon_dsp INTERFACE)
add_library(eon::dsp ALIAS eon_dsp)
target_include_directories(eon_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/eon_dsp)
target_compile_features(eon_dsp INTERFACE cxx_std_20)

include(FetchContent)
FetchContent_Declare(
  JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.14
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

FetchContent_Declare(
  melatonin_inspector
  GIT_REPOSITORY https://github.com/sudara/melatonin_inspector.git
  GIT_TAG 9c483f865854d83fe9873e1c20e3fd772f695f80
  # juce_add_module derives the module name from the directory basename, so the
  # default _deps/melatonin_inspector-src path fails header discovery.
  SOURCE_DIR ${CMAKE_BINARY_DIR}/melatonin_inspector)
FetchContent_MakeAvailable(melatonin_inspector)

if (APPLE)
  set(HYBRID_PLUGIN_FORMATS VST3 AU Standalone)
else()
  # AU is Apple-only. Other platforms still build VST3, Standalone, and CTest.
  set(HYBRID_PLUGIN_FORMATS VST3 Standalone)
endif()

juce_add_plugin(HybridWavetable
  COMPANY_NAME "EON Audio"
  COMPANY_COPYRIGHT "Copyright (c) 2026 EON Audio"
  BUNDLE_ID com.eonaudio.hybridwavetable
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD TRUE
  PLUGIN_MANUFACTURER_CODE Eona
  PLUGIN_CODE Hwbl
  AU_SANDBOX_SAFE FALSE
  FORMATS ${HYBRID_PLUGIN_FORMATS}
  PRODUCT_NAME "SEOUL DSP")

juce_generate_juce_header(HybridWavetable)

target_sources(HybridWavetable PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/DSP/WavetableOscillator.cpp
  Source/DSP/WavetableImporter.cpp
  Source/DSP/OutputSafety.cpp
  Source/DSP/SynthVoice.cpp
  Source/DSP/UnisonBank.cpp)

target_compile_features(HybridWavetable PRIVATE cxx_std_20)
target_compile_definitions(HybridWavetable PRIVATE
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
# Fast-math is scoped to the per-sample DSP sources only: processor-side code
# (OutputSafety, state handling) keeps strict FP so NaN/inf contract checks
# stay honest. Golden/contract tests cover the audible difference.
set_source_files_properties(
  Source/DSP/WavetableOscillator.cpp
  Source/DSP/UnisonBank.cpp
  Source/DSP/SynthVoice.cpp
  PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Release>:-ffast-math>")
target_link_libraries(HybridWavetable PRIVATE
  juce::juce_audio_utils
  juce::juce_audio_processors
  juce::juce_dsp
  juce::juce_gui_extra)
target_link_libraries(HybridWavetable PUBLIC
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
target_link_libraries(HybridWavetable PUBLIC
  "$<$<CONFIG:Debug>:melatonin_inspector>")
target_compile_definitions(HybridWavetable PUBLIC
  "$<$<CONFIG:Debug>:MELATONIN_INSPECTOR_ENABLED=1>")

# Public because Source/DSP/SynthVoice.h pulls the vendored eon headers into
# every target that compiles a voice, including via PluginProcessor.h.
target_link_libraries(HybridWavetable PUBLIC eon::dsp)

set_target_properties(HybridWavetable PROPERTIES
  MACOSX_DEPLOYMENT_TARGET "12.0")

include(CTest)
if (BUILD_TESTING)
  # Headless UI snapshot used by the design/acceptance review. This renders
  # the actual editor component without opening a DAW or relying on a logged-in
  # desktop session, so the PNG remains deterministic and inspectable in CI.
  add_executable(SeoulDSP_UISnapshot Tools/UiSnapshot.cpp)
  target_compile_features(SeoulDSP_UISnapshot PRIVATE cxx_std_20)
  target_compile_definitions(SeoulDSP_UISnapshot PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_include_directories(SeoulDSP_UISnapshot PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/HybridWavetable_artefacts/JuceLibraryCode)
  target_link_libraries(SeoulDSP_UISnapshot PRIVATE
    HybridWavetable juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(SeoulDSP_UISnapshot PROPERTIES
    MACOSX_DEPLOYMENT_TARGET "12.0")

  add_executable(CpuBench Tools/CpuBench.cpp)
  target_compile_features(CpuBench PRIVATE cxx_std_20)
  target_compile_definitions(CpuBench PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_include_directories(CpuBench PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/HybridWavetable_artefacts/JuceLibraryCode)
  target_link_libraries(CpuBench PRIVATE
    HybridWavetable juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(CpuBench PROPERTIES
    MACOSX_DEPLOYMENT_TARGET "12.0")

  # Generates the design system guide from Source/DesignTokens.h. The guide
  # is generated rather than hand-written so the documentation cannot drift
  # away from what the plug-in actually renders.
  add_executable(DesignSystemGuide Tools/DesignSystemGuide.cpp)
  target_compile_features(DesignSystemGuide PRIVATE cxx_std_20)
  target_include_directories(DesignSystemGuide PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source)
  set_target_properties(DesignSystemGuide PROPERTIES
    MACOSX_DEPLOYMENT_TARGET "12.0")

  # Docs freshness gate: regenerates the guide into a scratch file and
  # compares it with the checked-in page, so a token change cannot silently
  # leave docs/design/design-system.html stale in CI.
  add_test(NAME DesignDocsFresh
    COMMAND ${CMAKE_COMMAND}
      "-DGUIDE=$<TARGET_FILE:DesignSystemGuide>"
      "-DDOC=${CMAKE_CURRENT_SOURCE_DIR}/docs/design/design-system.html"
      "-DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}"
      -P ${CMAKE_CURRENT_SOURCE_DIR}/Tools/checkDesignDoc.cmake)

  add_library(AudioQualitySupport STATIC
    Tests/AudioQuality/Metrics.cpp)
  target_compile_features(AudioQualitySupport PUBLIC cxx_std_20)
  target_compile_definitions(AudioQualitySupport PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(AudioQualitySupport PUBLIC
    juce::juce_audio_basics juce::juce_audio_formats juce::juce_core juce::juce_dsp)
  set_target_properties(AudioQualitySupport PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")

  # Fixture manifest reading lives with the plugin rather than in
  # AudioQualitySupport, because resolving a preset name needs the real
  # processor. Every target that links this also links PluginProcessor.cpp.
  add_library(AudioQualityFixtures STATIC
    Tests/AudioQuality/FixtureState.cpp
    Tests/AudioQuality/FixtureManifest.cpp)
  target_compile_features(AudioQualityFixtures PRIVATE cxx_std_20)
  target_compile_definitions(AudioQualityFixtures PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(AudioQualityFixtures PRIVATE
    AudioQualitySupport juce::juce_audio_basics juce::juce_audio_formats
    juce::juce_audio_processors juce::juce_core juce::juce_cryptography juce::juce_dsp)
  target_link_libraries(AudioQualityFixtures PRIVATE eon::dsp)
  # The fixture sources include Source/PluginProcessor.h, which expects the
  # JuceHeader.h a juce_add_* target produces. This test executable exists only
  # to provide that header; the library itself is never linked against it.
  juce_add_console_app(AudioQualityFixturesHeader PRODUCT_NAME "Fixture Header")
  juce_generate_juce_header(AudioQualityFixturesHeader)
  target_sources(AudioQualityFixturesHeader PRIVATE Tests/AudioQuality/FixtureHeaderStub.cpp)
  target_link_libraries(AudioQualityFixturesHeader PRIVATE
    juce::juce_audio_basics juce::juce_audio_processors juce::juce_audio_utils
    juce::juce_cryptography juce::juce_data_structures juce::juce_dsp
    juce::juce_graphics juce::juce_gui_basics juce::juce_gui_extra)
  set_target_properties(AudioQualityFixtures PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  target_include_directories(AudioQualityFixtures PUBLIC
    $<TARGET_PROPERTY:AudioQualityFixturesHeader,JUCE_GENERATED_SOURCES_DIRECTORY>)
  # Without this a clean parallel build can compile before JuceHeader.h exists.
  add_dependencies(AudioQualityFixtures AudioQualityFixturesHeader)

  juce_add_console_app(AudioQualityMetricsTests PRODUCT_NAME "Audio Quality Metrics Tests")
  juce_generate_juce_header(AudioQualityMetricsTests)
  target_sources(AudioQualityMetricsTests PRIVATE
    Tests/AudioQuality/MetricsTests.cpp)
  target_compile_features(AudioQualityMetricsTests PRIVATE cxx_std_20)
  target_compile_definitions(AudioQualityMetricsTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(AudioQualityMetricsTests PRIVATE AudioQualitySupport AudioQualityFixtures)
  set_target_properties(AudioQualityMetricsTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME AudioQualityMetrics COMMAND AudioQualityMetricsTests)

  juce_add_console_app(ProcessorQualityTests PRODUCT_NAME "Processor Quality Tests")
  juce_generate_juce_header(ProcessorQualityTests)
  target_sources(ProcessorQualityTests PRIVATE
    Tests/AudioQuality/ProcessorQualityTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(ProcessorQualityTests PRIVATE cxx_std_20)
  target_compile_definitions(ProcessorQualityTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(ProcessorQualityTests PRIVATE
    AudioQualitySupport juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(ProcessorQualityTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME ProcessorQuality COMMAND ProcessorQualityTests)
  # Compiles a voice, so it needs the vendored eon include path.
  target_link_libraries(ProcessorQualityTests PRIVATE eon::dsp)

  # Renderer-backed alias-quality instrument and baseline (Plan B Task 2). Runs
  # the real processor so a future saturation quality tier can be gated on
  # measured folded-harmonic energy instead of an advertised label.
  juce_add_console_app(QualityOrderTests PRODUCT_NAME "Quality Order Tests")
  juce_generate_juce_header(QualityOrderTests)
  target_sources(QualityOrderTests PRIVATE
    Tests/AudioQuality/QualityOrderTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(QualityOrderTests PRIVATE cxx_std_20)
  target_compile_definitions(QualityOrderTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(QualityOrderTests PRIVATE
    AudioQualitySupport juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(QualityOrderTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME QualityOrder COMMAND QualityOrderTests)
  # Compiles a voice, so it needs the vendored eon include path.
  target_link_libraries(QualityOrderTests PRIVATE eon::dsp)

  juce_add_console_app(OfflineRendererTests PRODUCT_NAME "Offline Renderer Tests")
  juce_generate_juce_header(OfflineRendererTests)
  target_sources(OfflineRendererTests PRIVATE
    Tests/AudioQuality/OfflineRendererTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(OfflineRendererTests PRIVATE cxx_std_20)
  target_compile_definitions(OfflineRendererTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(OfflineRendererTests PRIVATE
    AudioQualitySupport AudioQualityFixtures juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(OfflineRendererTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME OfflineRenderer COMMAND OfflineRendererTests)
  target_link_libraries(OfflineRendererTests PRIVATE eon::dsp)

  juce_add_console_app(GoldenComparatorTests PRODUCT_NAME "Golden Comparator Tests")
  juce_generate_juce_header(GoldenComparatorTests)
  target_sources(GoldenComparatorTests PRIVATE
    Tests/AudioQuality/GoldenComparatorTests.cpp
    Tests/AudioQuality/GoldenComparator.cpp)
  target_compile_features(GoldenComparatorTests PRIVATE cxx_std_20)
  target_compile_definitions(GoldenComparatorTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(GoldenComparatorTests PRIVATE AudioQualitySupport juce::juce_dsp)
  set_target_properties(GoldenComparatorTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME GoldenComparator COMMAND GoldenComparatorTests)

  juce_add_console_app(DesignSystemTests PRODUCT_NAME "Design System Tests")
  juce_generate_juce_header(DesignSystemTests)
  target_sources(DesignSystemTests PRIVATE
    Tests/AudioQuality/DesignSystemTests.cpp)
  target_compile_features(DesignSystemTests PRIVATE cxx_std_20)
  target_compile_definitions(DesignSystemTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(DesignSystemTests PRIVATE juce::juce_graphics)
  set_target_properties(DesignSystemTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME DesignSystem COMMAND DesignSystemTests)

  juce_add_console_app(AudioQualityRunner PRODUCT_NAME "Audio Quality Runner")
  juce_generate_juce_header(AudioQualityRunner)
  target_sources(AudioQualityRunner PRIVATE
    Tests/AudioQuality/AudioQualityRunner.cpp
    Tests/AudioQuality/QualityReport.cpp
    Tests/AudioQuality/GoldenComparator.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(AudioQualityRunner PRIVATE cxx_std_20)
  target_compile_definitions(AudioQualityRunner PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(AudioQualityRunner PRIVATE
    AudioQualitySupport AudioQualityFixtures juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_audio_formats juce::juce_cryptography juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(AudioQualityRunner PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  target_link_libraries(AudioQualityRunner PRIVATE eon::dsp)

  # Guards the smoother-resync contract: a parameter written before the first
  # audio block (fixture configure, editor opening, state restore) must be
  # heard on that block instead of fading in from the prepare-time default.
  juce_add_console_app(LevelResyncTests PRODUCT_NAME "Level Resync Tests")
  juce_generate_juce_header(LevelResyncTests)
  target_sources(LevelResyncTests PRIVATE
    Tests/AudioQuality/LevelResyncTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(LevelResyncTests PRIVATE cxx_std_20)
  target_compile_definitions(LevelResyncTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(LevelResyncTests PRIVATE
    AudioQualitySupport AudioQualityFixtures juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_audio_formats juce::juce_cryptography juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(LevelResyncTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  target_link_libraries(LevelResyncTests PRIVATE eon::dsp)
  add_test(NAME LevelResync COMMAND LevelResyncTests)

  # Guards the manifest's own honesty: differently-named fixtures must render
  # different audio, and only the fixture called "silence" may be silent. The
  # v1 manifest failed all three checks while its reports looked complete.
  juce_add_console_app(FixtureDistinctnessTests PRODUCT_NAME "Fixture Distinctness Tests")
  juce_generate_juce_header(FixtureDistinctnessTests)
  target_sources(FixtureDistinctnessTests PRIVATE
    Tests/AudioQuality/FixtureDistinctnessTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Tests/AudioQuality/Metrics.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(FixtureDistinctnessTests PRIVATE cxx_std_20)
  target_compile_definitions(FixtureDistinctnessTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(FixtureDistinctnessTests PRIVATE
    AudioQualitySupport AudioQualityFixtures juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_audio_formats juce::juce_cryptography juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(FixtureDistinctnessTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  target_link_libraries(FixtureDistinctnessTests PRIVATE eon::dsp)
  add_test(NAME FixtureDistinctness COMMAND FixtureDistinctnessTests)

  # D0-6: the patch a new instance opens with must be a measurable reference
  # (saw-like centroid, 1/h harmonics, -18 LUFS, no click), not a personality.
  juce_add_console_app(InitPatchTests PRODUCT_NAME "Init Patch Tests")
  juce_generate_juce_header(InitPatchTests)
  target_sources(InitPatchTests PRIVATE
    Tests/AudioQuality/InitPatchTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Tests/AudioQuality/Metrics.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(InitPatchTests PRIVATE cxx_std_20)
  target_compile_definitions(InitPatchTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(InitPatchTests PRIVATE
    AudioQualitySupport AudioQualityFixtures juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_audio_formats juce::juce_cryptography juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(InitPatchTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  target_link_libraries(InitPatchTests PRIVATE eon::dsp)
  add_test(NAME InitPatch COMMAND InitPatchTests)

  juce_add_console_app(UnisonBankTests PRODUCT_NAME "Unison Bank Tests")
  juce_generate_juce_header(UnisonBankTests)
  target_sources(UnisonBankTests PRIVATE
    Tests/AudioQuality/UnisonBankTests.cpp Source/DSP/UnisonBank.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp)
  target_compile_features(UnisonBankTests PRIVATE cxx_std_20)
  target_compile_definitions(UnisonBankTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(UnisonBankTests PRIVATE juce::juce_audio_basics juce::juce_core juce::juce_dsp)
  target_link_libraries(UnisonBankTests PRIVATE eon::dsp)
  set_target_properties(UnisonBankTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME UnisonBank COMMAND UnisonBankTests)

  juce_add_console_app(WavetableTests PRODUCT_NAME "Wavetable Tests")
  juce_generate_juce_header(WavetableTests)
  target_sources(WavetableTests PRIVATE
    Tests/WavetableTests.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp)
  target_compile_features(WavetableTests PRIVATE cxx_std_20)
  target_compile_definitions(WavetableTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(WavetableTests PRIVATE juce::juce_audio_basics juce::juce_core juce::juce_dsp)
  set_target_properties(WavetableTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME WavetableDSP COMMAND WavetableTests)

  juce_add_console_app(WavetableImporterTests PRODUCT_NAME "Wavetable Importer Tests")
  juce_generate_juce_header(WavetableImporterTests)
  target_sources(WavetableImporterTests PRIVATE
    Tests/AudioQuality/WavetableImporterTests.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp)
  target_compile_features(WavetableImporterTests PRIVATE cxx_std_20)
  target_compile_definitions(WavetableImporterTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(WavetableImporterTests PRIVATE
    juce::juce_audio_basics juce::juce_core juce::juce_dsp)
  set_target_properties(WavetableImporterTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME WavetableImporter COMMAND WavetableImporterTests)

  juce_add_console_app(OutputSafetyTests PRODUCT_NAME "Output Safety Tests")
  juce_generate_juce_header(OutputSafetyTests)
  target_sources(OutputSafetyTests PRIVATE
    Tests/AudioQuality/OutputSafetyTests.cpp Source/DSP/OutputSafety.cpp)
  target_compile_features(OutputSafetyTests PRIVATE cxx_std_20)
  target_compile_definitions(OutputSafetyTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(OutputSafetyTests PRIVATE juce::juce_audio_basics juce::juce_core)
  target_link_libraries(OutputSafetyTests PRIVATE eon::dsp)
  set_target_properties(OutputSafetyTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME OutputSafety COMMAND OutputSafetyTests)

  juce_add_console_app(ProcessorSmokeTests PRODUCT_NAME "Processor Smoke Tests")
  juce_generate_juce_header(ProcessorSmokeTests)
  target_sources(ProcessorSmokeTests PRIVATE
    Tests/ProcessorSmokeTests.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(ProcessorSmokeTests PRIVATE cxx_std_20)
  target_compile_definitions(ProcessorSmokeTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(ProcessorSmokeTests PRIVATE
    juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(ProcessorSmokeTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME ProcessorSmoke COMMAND ProcessorSmokeTests)
  target_link_libraries(ProcessorSmokeTests PRIVATE eon::dsp)

  # Vendored-copy guard: proves the checked-in third_party/eon_dsp headers
  # compile in this toolchain and still honour the contracts the Plan B
  # sound-quality upgrade depends on. Needs no JUCE.
  add_executable(EonDspContractTests Tests/EonDspContractTests.cpp)
  target_link_libraries(EonDspContractTests PRIVATE eon::dsp)
  target_compile_options(EonDspContractTests PRIVATE -Wall -Wextra)
  set_target_properties(EonDspContractTests PROPERTIES
    MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME EonDspContract COMMAND EonDspContractTests)

  # Conditional Plan B Task 5 candidate render. This is intentionally a
  # standalone evaluation: rejected analog colour must not alter the shipping
  # SynthVoice path or add an unapproved parameter.
  add_executable(AnalogColorCandidateTests Tests/AudioQuality/AnalogColorCandidateTests.cpp)
  target_link_libraries(AnalogColorCandidateTests PRIVATE eon::dsp)
  target_compile_options(AnalogColorCandidateTests PRIVATE -Wall -Wextra)
  set_target_properties(AnalogColorCandidateTests PROPERTIES
    MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME AnalogColorCandidate COMMAND AnalogColorCandidateTests)
endif()

if(BUILD_TESTING)
  # Renderer-backed filter resonance gate. The knob's range, not the TPT
  # section, is what a host automates and what the reference wavetable synths
  # (Serum, Vital, Massive, Surge XT) all expose, so this measures the rendered
  # corner gain and ringing rather than the internal damping coefficient.
  juce_add_console_app(FilterResonanceTests PRODUCT_NAME "Filter Resonance Tests")
  juce_generate_juce_header(FilterResonanceTests)
  target_sources(FilterResonanceTests PRIVATE
    Tests/AudioQuality/FilterResonanceTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(FilterResonanceTests PRIVATE cxx_std_20)
  target_compile_definitions(FilterResonanceTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(FilterResonanceTests PRIVATE
    AudioQualitySupport juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(FilterResonanceTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME FilterResonance COMMAND FilterResonanceTests)
  target_link_libraries(FilterResonanceTests PRIVATE eon::dsp)

  # Factory presets, rendered and audited. The bank used to be ten fixed-seed
  # random patches with names that promised characters the generator never
  # aimed for; these gates check the contract, the ordering, and the level reach
  # so a curated entry cannot silently ship inaudible, duplicated, or off-name.
  juce_add_console_app(FactoryPresetTests PRODUCT_NAME "Factory Preset Tests")
  juce_generate_juce_header(FactoryPresetTests)
  target_sources(FactoryPresetTests PRIVATE
    Tests/AudioQuality/FactoryPresetTests.cpp
    Tests/AudioQuality/OfflineRenderer.cpp
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/DSP/WavetableOscillator.cpp Source/DSP/WavetableImporter.cpp Source/DSP/OutputSafety.cpp Source/DSP/SynthVoice.cpp
    Source/DSP/UnisonBank.cpp)
  target_compile_features(FactoryPresetTests PRIVATE cxx_std_20)
  target_compile_definitions(FactoryPresetTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(FactoryPresetTests PRIVATE
    AudioQualitySupport juce::juce_audio_utils juce::juce_audio_processors
    juce::juce_dsp juce::juce_gui_extra)
  set_target_properties(FactoryPresetTests PROPERTIES MACOSX_DEPLOYMENT_TARGET "12.0")
  add_test(NAME FactoryPreset COMMAND FactoryPresetTests)
  target_link_libraries(FactoryPresetTests PRIVATE eon::dsp)
endif()

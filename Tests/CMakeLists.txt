include(FetchContent)
FetchContent_Declare(
    googletest
    # Specify the commit you depend on and update it regularly.
    # Note that we use C++14, so we should only choose a commit that is not depending on higher c++ standards.
    URL https://github.com/google/googletest/archive/5376968f6948923e2411081fd9372e71a59d8e77.zip # C++14
    # URL https://github.com/google/googletest/archive/03597a01ee50ed33e9dfd640b249b4be3799d395.zip # C++17
)
# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Provides gtest_discover_tests(), which registers every TEST_F/TEST_P as its own ctest
# case so `ctest -j` can run them in parallel, each in its own process (true isolation).
include(GoogleTest)

message(STATUS "Tests enabled")

# Copy the test fixture panels to the build directory
file(GLOB FixtureFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/*.panel")
foreach(FixtureFile ${FixtureFiles})
    get_filename_component(FixtureName "${FixtureFile}" NAME)
    configure_file("${FixtureFile}" "fixtures/${FixtureName}" COPYONLY)
endforeach()

# find all test sources
file(GLOB_RECURSE MockFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/mock*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/mock*.h")
file(GLOB_RECURSE TestProcessorFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_Processor*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/test_Processor*.h")
# Organize the test source in the Tests/ folder in Xcode
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/ PREFIX "" FILES ${MockFiles} ${TestProcessorFiles})

add_executable(TestsProcessor ${MockFiles} ${TestProcessorFiles})
# NOTE: link gtest/gmock (NOT gtest_main/gmock_main). TestsProcessor provides its own main()
# in test_ProcessorMain.cpp so it can bracket the run with a juce::ScopedJuceInitialiser_GUI.
target_link_libraries(TestsProcessor
    PRIVATE
    gtest
    gmock
    ${PROJECT_NAME})
target_compile_definitions(TestsProcessor PRIVATE $<TARGET_PROPERTY:${PROJECT_NAME},COMPILE_DEFINITIONS>)
target_include_directories(TestsProcessor PRIVATE $<TARGET_PROPERTY:${PROJECT_NAME},INCLUDE_DIRECTORIES>)
# The manual's link check looks at the files that its links to the repository name
target_compile_definitions(TestsProcessor PRIVATE CTRLRX_REPO_DIR="${CMAKE_SOURCE_DIR}")
if (TARGET "${PROJECT_NAME}_Standalone")
    target_compile_definitions(TestsProcessor PRIVATE
        CTRLRX_STANDALONE_BINARY="$<TARGET_FILE:${PROJECT_NAME}_Standalone>")
endif ()
if ((LINUX OR APPLE) AND TARGET "${PROJECT_NAME}_VST3")
    target_compile_definitions(TestsProcessor PRIVATE
        CTRLRX_VST3_BINARY="$<TARGET_FILE:${PROJECT_NAME}_VST3>")

    # A small host, not linked with CtrlrX code: loads a VST3 and makes its component
    add_executable(CtrlrVst3FactoryProbe vst3factory_Main.cpp)
    target_include_directories(CtrlrVst3FactoryProbe PRIVATE
        "${CMAKE_SOURCE_DIR}/JUCE/modules/juce_audio_processors_headless/format_types/VST3_SDK")
    target_compile_features(CtrlrVst3FactoryProbe PRIVATE cxx_std_17)
    target_compile_definitions(CtrlrVst3FactoryProbe PRIVATE $<IF:$<CONFIG:Debug>,DEVELOPMENT=1,RELEASE=1>)
    target_link_libraries(CtrlrVst3FactoryProbe PRIVATE ${CMAKE_DL_LIBS} $<$<PLATFORM_ID:Darwin>:-framework\ CoreFoundation>)
    add_dependencies(TestsProcessor CtrlrVst3FactoryProbe)
    target_compile_definitions(TestsProcessor PRIVATE
        CTRLRX_VST3_FACTORY_PROBE="$<TARGET_FILE:CtrlrVst3FactoryProbe>")
endif ()

# Small separate VST3 host executable (deliberately NOT linked with SharedCode / CtrlrX) used to
# load two exported .vst3 bundles simultaneously in one process via juce::VST3PluginFormat.
if (LINUX)
    juce_add_console_app(CtrlrVst3HostProbe PRODUCT_NAME "CtrlrVst3HostProbe")
    target_sources(CtrlrVst3HostProbe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/vst3host_Main.cpp")
    target_compile_features(CtrlrVst3HostProbe PRIVATE cxx_std_17)
    target_compile_definitions(CtrlrVst3HostProbe PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(CtrlrVst3HostProbe PRIVATE
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_events
        juce::juce_core
        juce::juce_recommended_config_flags)
    target_compile_definitions(TestsProcessor PRIVATE
        CTRLRX_VST3_HOST_PROBE_BINARY="$<TARGET_FILE:CtrlrVst3HostProbe>")
endif ()

# JUCE 7 and later need C++17
target_compile_features(TestsProcessor PRIVATE cxx_std_17)

if ((DEFINED ENV{CI}))
    target_compile_definitions(TestsProcessor PUBLIC CI=1)
endif ()

# Register each GoogleTest case (including every parameterised TEST_P/.../0,/1 instance) as an
# individual ctest test, named with its exact gtest fully-qualified name -- the same strings used
# in known_failures.txt. PRE_TEST enumerates at ctest time rather than running the freshly-built
# binary during `cmake --build`. Run with `ctest -jN` for parallel, per-process isolation.
gtest_discover_tests(TestsProcessor
    DISCOVERY_MODE PRE_TEST
    PROPERTIES TIMEOUT 120)

# ----------------------------------------------------------------------------------------------
# CtrlrPanelProbe -- headless one-shot panel behaviour probe (see Doc/PanelProbe.md).
#
# Not a gtest binary: it drives a real CtrlrProcessor outside any TEST, but reuses the same mock
# MIDI layer (${MockFiles}) and links SharedCode (${PROJECT_NAME}) exactly like TestsProcessor.
# ----------------------------------------------------------------------------------------------
file(GLOB_RECURSE ProbeFiles CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/probe_*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/probe_*.h")
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/ PREFIX "" FILES ${ProbeFiles})

add_executable(CtrlrPanelProbe ${MockFiles} ${ProbeFiles})
# Links gmock (for NiceMock/ON_CALL used by the mock MIDI layer) but provides its own main().
target_link_libraries(CtrlrPanelProbe
    PRIVATE
    gtest
    gmock
    ${PROJECT_NAME})
target_compile_definitions(CtrlrPanelProbe PRIVATE $<TARGET_PROPERTY:${PROJECT_NAME},COMPILE_DEFINITIONS>)
target_include_directories(CtrlrPanelProbe PRIVATE $<TARGET_PROPERTY:${PROJECT_NAME},INCLUDE_DIRECTORIES>)
target_compile_features(CtrlrPanelProbe PRIVATE cxx_std_17)
# The Source/ headers mix `override` with unmarked overrides, which Clang reports once per including
# translation unit. SharedCode itself builds with -w; keep the probe's own build log readable.
if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(CtrlrPanelProbe PRIVATE -Wno-inconsistent-missing-override)
endif ()

if ((DEFINED ENV{CI}))
    target_compile_definitions(CtrlrPanelProbe PUBLIC CI=1)
endif ()

# Self-test: drives the probe against known fixtures and validates the JSON report + exit codes.
# Registered as an individual ctest case, fitting the existing per-test parallel layout.
# With GTEST_OUTPUT=xml:<dir>/ it also writes <dir>/PanelProbeSelfTest.xml, one JUnit case per
# scenario, for ci_check_test_results.py.
configure_file("probe_selftest.json" "probe_selftest.json" COPYONLY)
configure_file("probe_selftest.py" "probe_selftest.py" COPYONLY)
configure_file("png_sample.py" "png_sample.py" COPYONLY) # pixel sampler the self-test imports
# Probe fixtures are moved with the fixtures glob above.
# Probe scripts (click, visibility, console/args, setLayerVisible).
configure_file("probe_click.json"      "probe_click.json"      COPYONLY)
configure_file("probe_visibility.json" "probe_visibility.json" COPYONLY)
configure_file("probe_console.json"    "probe_console.json"    COPYONLY)
configure_file("probe_layers.json"     "probe_layers.json"     COPYONLY)
# Located rather than hardcoded: Windows installs `python`, not `python3`.
find_package(Python3 COMPONENTS Interpreter)
if (Python3_Interpreter_FOUND)
    add_test(NAME PanelProbeSelfTest
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_BINARY_DIR}/probe_selftest.py" $<TARGET_FILE:CtrlrPanelProbe>)
    # Scenario 14 is a timing guard (30 steps must finish well inside 3 s of step time), so give the
    # whole self-test enough headroom to stay meaningful on a loaded CI box without going flaky.
    set_tests_properties(PanelProbeSelfTest PROPERTIES TIMEOUT 300)
else ()
    message(STATUS "Python 3 not found: PanelProbeSelfTest is not registered")
endif ()


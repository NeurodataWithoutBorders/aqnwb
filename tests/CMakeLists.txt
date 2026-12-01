# Parent project does not export its library target, so this CML implicitly
# depends on being added from it, i.e. the testing is done only from the build
# tree and is not feasible from an install location

project(aqnwbTests LANGUAGES CXX)

# ---- Dependencies ----

find_package(Catch2 REQUIRED)
include(Catch)

# ---- Tests ----

add_executable(aqnwb_test
    testBaseIO.cpp
    testChannel.cpp
    testData.cpp
    testDurationVectorData.cpp
    testDevice.cpp
    testDynamicTable.cpp
    testDynamicTableForwardDeclaredMeanings.cpp
    testDynamicTableRegion.cpp
    testEcephys.cpp
    testElementIdentifiers.cpp
    testEventsTable.cpp
    testFile.cpp
    testHDF5IO.cpp
    testHDF5ArrayDataSetConfig.cpp
    testHDF5RecordingData.cpp
    testMeaningsTable.cpp
    testMisc.cpp
    testNamespaceRegistry.cpp
    testNWBFile.cpp
    testProcessingModule.cpp
    testReadIO.cpp
    testRecordingWorkflow.cpp
    testRecordingObjects.cpp
    testRegisteredType.cpp
    testRegisteredTypeSpec.cpp
    testSubject.cpp
    testTimeSeries.cpp
    testTimestampVectorData.cpp
    testTypes.cpp
    testUtilsFunctions.cpp
    testVectorData.cpp
    testVectorIndex.cpp
    testTimeIntervals.cpp
    testModules.cpp
    examples/test_HDF5IO_examples.cpp
    examples/test_example.cpp
    examples/testWorkflowExamples.cpp
    examples/testEventsWorkflowExamples.cpp
    examples/test_ecephys_data_read.cpp
    examples/test_link_timeseries_example.cpp
    examples/test_RegisteredType_example.cpp
    examples/test_remfile_read_example.cpp
    examples/test_ros3_read_example.cpp
    examples/test_templated_RegisteredType_example.cpp
    examples/testTimeIntervalsWorkflowExamples.cpp
)

# Tests of the optional modules
if(AQNWB_ENABLE_OPHYS)
  target_sources(aqnwb_test PRIVATE
      testOphys.cpp
      testOphysRois.cpp
      testOphysDeferred.cpp
      examples/testOphysWorkflowExamples.cpp
  )
endif()

if(AQNWB_ENABLE_OGEN)
  target_sources(aqnwb_test PRIVATE
      testOgen.cpp
      examples/testOgenWorkflowExamples.cpp
  )
endif()

# Ensure the aqnwb_test target can include headers from the current directory
target_include_directories(aqnwb_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}  # Include current directory
)

target_link_libraries(
    aqnwb_test PRIVATE
    aqnwb::aqnwb
    Catch2::Catch2WithMain
)
set_target_properties(aqnwb_test PROPERTIES
    CXX_STANDARD ${AQNWB_CXX_STANDARD}
    CXX_STANDARD_REQUIRED ON
)
target_compile_definitions(aqnwb_test PRIVATE BUILD_CONFIG=\"$<CONFIG>\")
catch_discover_tests(aqnwb_test)

# ---- Custom Executable ----

add_executable(reader_executable
    reader.cpp
)

# Ensure the reader_executable target can include headers from the current directory
target_include_directories(reader_executable PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}  # Include current directory
)

target_link_libraries(
    reader_executable PRIVATE
    aqnwb_aqnwb
)

set_target_properties(reader_executable PROPERTIES
    CXX_STANDARD ${AQNWB_CXX_STANDARD}
    CXX_STANDARD_REQUIRED ON
)

# ---- End-of-file commands ----

add_folders(aqnwbTests)

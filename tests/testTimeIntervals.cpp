#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "io/hdf5/HDF5IO.hpp"
#include "nwb/epoch/TimeIntervals.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "nwb/hdmf/table/VectorIndex.hpp"
#include "testUtils.hpp"

using namespace AQNWB;
using namespace AQNWB::NWB;
using namespace AQNWB::IO;
using namespace AQNWB::IO::HDF5;

TEST_CASE("TimeIntervals - createDefaultColumnSpecs", "[TimeIntervals]")
{
  SECTION("Without tags column")
  {
    auto specs = TimeIntervals::createDefaultColumnSpecs(
        "/intervals/epochs", 100, false);

    // Should have id, start_time, stop_time
    REQUIRE(specs.size() == 3);
    REQUIRE(specs[0]->name == "id");
    REQUIRE(specs[1]->name == "start_time");
    REQUIRE(specs[2]->name == "stop_time");
  }

  SECTION("With tags column")
  {
    auto specs =
        TimeIntervals::createDefaultColumnSpecs("/intervals/epochs", 100, true);

    // Should have id, start_time, stop_time, tags, tags_index
    REQUIRE(specs.size() == 5);
    REQUIRE(specs[0]->name == "id");
    REQUIRE(specs[1]->name == "start_time");
    REQUIRE(specs[2]->name == "stop_time");
    REQUIRE(specs[3]->name == "tags");
    REQUIRE(specs[4]->name == "tags_index");
  }
}

TEST_CASE("TimeIntervals - column spec validation", "[TimeIntervals]")
{
  auto io = createIO("HDF5",
                     getTestFilePath("testTimeIntervalsDataSpecValidation.h5"));
  io->open();

  auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);
  auto validSpecs =
      TimeIntervals::createDefaultColumnSpecs("/intervals/epochs");
  REQUIRE(timeIntervals->validateColumnSpecs(validSpecs) == Status::Success);

  // Each required time column must use VectorData, be one-dimensional, and
  // store 32-bit floats.
  auto wrongStartTimeSpecType = validSpecs;
  wrongStartTimeSpecType[1] = ColumnSpec<ElementIdentifiers>::create(
      "start_time",
      ElementIdentifiers::Spec().withData(
          ArrayDataSetConfig(BaseDataType::I32, {0}, {10})));
  auto wrongStartTimeShape = validSpecs;
  wrongStartTimeShape[1] = ColumnSpec<VectorData>::create(
      "start_time",
      VectorData::Spec()
          .withData(ArrayDataSetConfig(BaseDataType::F32, {0, 1}, {1, 1}))
          .withDescription("start time"));
  auto wrongStartTimeDataType = validSpecs;
  wrongStartTimeDataType[1] = ColumnSpec<VectorData>::create(
      "start_time",
      VectorData::Spec()
          .withData(ArrayDataSetConfig(BaseDataType::I32, {0}, {10}))
          .withDescription("start time"));

  auto wrongStopTimeSpecType = validSpecs;
  wrongStopTimeSpecType[2] = ColumnSpec<ElementIdentifiers>::create(
      "stop_time",
      ElementIdentifiers::Spec().withData(
          ArrayDataSetConfig(BaseDataType::I32, {0}, {10})));
  auto wrongStopTimeShape = validSpecs;
  wrongStopTimeShape[2] = ColumnSpec<VectorData>::create(
      "stop_time",
      VectorData::Spec()
          .withData(ArrayDataSetConfig(BaseDataType::F32, {0, 1}, {1, 1}))
          .withDescription("stop time"));
  auto wrongStopTimeDataType = validSpecs;
  wrongStopTimeDataType[2] = ColumnSpec<VectorData>::create(
      "stop_time",
      VectorData::Spec()
          .withData(ArrayDataSetConfig(BaseDataType::I32, {0}, {10}))
          .withDescription("stop time"));

  REQUIRE(timeIntervals->validateColumnSpecs(wrongStartTimeSpecType)
          == Status::Failure);
  REQUIRE(timeIntervals->validateColumnSpecs(wrongStartTimeShape)
          == Status::Failure);
  REQUIRE(timeIntervals->validateColumnSpecs(wrongStartTimeDataType)
          == Status::Failure);
  REQUIRE(timeIntervals->validateColumnSpecs(wrongStopTimeSpecType)
          == Status::Failure);
  REQUIRE(timeIntervals->validateColumnSpecs(wrongStopTimeShape)
          == Status::Failure);
  REQUIRE(timeIntervals->validateColumnSpecs(wrongStopTimeDataType)
          == Status::Failure);

  // The optional columns are checked only if they exist.
  auto withTags =
      TimeIntervals::createDefaultColumnSpecs("/intervals/epochs", 100, true);
  REQUIRE(timeIntervals->validateColumnSpecs(withTags) == Status::Success);
  auto wrongTagsDataType = withTags;
  wrongTagsDataType[3] = ColumnSpec<VectorData>::create(
      "tags",
      VectorData::Spec()
          .withData(ArrayDataSetConfig(BaseDataType::I32, {0}, {10}))
          .withDescription("tags"));
  auto wrongTagsIndexSpecType = withTags;
  wrongTagsIndexSpecType[4] = ColumnSpec<VectorData>::create(
      "tags_index",
      VectorData::Spec()
          .withData(ArrayDataSetConfig(BaseDataType::U64, {0}, {10}))
          .withDescription("tags index"));
  REQUIRE(timeIntervals->validateColumnSpecs(wrongTagsDataType)
          == Status::Failure);
  REQUIRE(timeIntervals->validateColumnSpecs(wrongTagsIndexSpecType)
          == Status::Failure);

  REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                        .withDescription("Test intervals")
                                        .withColumns(wrongStartTimeSpecType))
          == Status::Failure);
  REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                        .withDescription("Test intervals")
                                        .withColumns(wrongStartTimeShape))
          == Status::Failure);
  REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                        .withDescription("Test intervals")
                                        .withColumns(wrongStartTimeDataType))
          == Status::Failure);
  REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                        .withDescription("Test intervals")
                                        .withColumns(wrongStopTimeSpecType))
          == Status::Failure);
  REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                        .withDescription("Test intervals")
                                        .withColumns(wrongStopTimeShape))
          == Status::Failure);
  REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                        .withDescription("Test intervals")
                                        .withColumns(wrongStopTimeDataType))
          == Status::Failure);

  io->close();
}

TEST_CASE("TimeIntervals - Initialize and Add Rows", "[TimeIntervals]")
{
  std::string filename = getTestFilePath("testTimeIntervals.h5");

  SECTION("Basic initialization and row addition")
  {
    {
      auto io = createIO("HDF5", filename);
      io->open(FileMode::Overwrite);

      // Verify intervals group does not exist initially
      REQUIRE(io->objectExists("/intervals") == false);

      auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);

      REQUIRE(timeIntervals != nullptr);

      Status status = timeIntervals->initialize(
          TimeIntervals::Spec().withDescription("Test epochs"));
      REQUIRE(status == Status::Success);

      // Verify intervals group was created
      REQUIRE(io->objectExists("/intervals") == true);

      // Add some rows
      AQNWB::Types::RowData row1 = {{"start_time", 1.0f}, {"stop_time", 2.0f}};

      AQNWB::Types::RowData row2 = {{"start_time", 2.5f}, {"stop_time", 3.5f}};

      REQUIRE(timeIntervals->addRow(row1) == Status::Success);
      REQUIRE(timeIntervals->addRow(row2) == Status::Success);

      REQUIRE(timeIntervals->finalize() == Status::Success);
    }

    // Read back and verify
    {
      auto io = createIO("HDF5", filename);
      io->open(FileMode::ReadOnly);
      auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);

      REQUIRE(timeIntervals != nullptr);

      auto startTimeCol = timeIntervals->readStartTime();
      REQUIRE(startTimeCol != nullptr);

      auto stopTimeCol = timeIntervals->readStopTime();
      REQUIRE(stopTimeCol != nullptr);

      auto startTimeData = startTimeCol->readData();
      auto stopTimeData = stopTimeCol->readData();

      REQUIRE(startTimeData->getShape()[0] == 2);
      REQUIRE(stopTimeData->getShape()[0] == 2);

      auto startTimes = startTimeData->values().data;
      auto stopTimes = stopTimeData->values().data;

      REQUIRE(startTimes[0] == Catch::Approx(1.0f));
      REQUIRE(startTimes[1] == Catch::Approx(2.5f));

      REQUIRE(stopTimes[0] == Catch::Approx(2.0f));
      REQUIRE(stopTimes[1] == Catch::Approx(3.5f));
    }
  }

  SECTION("Initialization at non-intervals path")
  {
    {
      auto io = createIO("HDF5", filename);
      io->open(FileMode::Overwrite);

      // Verify intervals group does not exist initially
      REQUIRE(io->objectExists("/intervals") == false);
      REQUIRE(io->createGroup("/intervals2") == Status::Success);

      auto timeIntervals = TimeIntervals::create("/intervals2/epochs", io);

      REQUIRE(timeIntervals != nullptr);

      Status status = timeIntervals->initialize(
          TimeIntervals::Spec().withDescription("Test epochs"));
      REQUIRE(status == Status::Success);

      // Verify intervals group was NOT created
      REQUIRE(io->objectExists("/intervals") == false);
    }
  }

  SECTION("Initialization with tags column")
  {
    {
      auto io = createIO("HDF5", filename);
      io->open(FileMode::Overwrite);

      // Verify intervals group does not exist initially
      REQUIRE(io->objectExists("/intervals") == false);

      auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);

      REQUIRE(timeIntervals != nullptr);

      auto specs = TimeIntervals::createDefaultColumnSpecs(
          "/intervals/epochs", 100, true);
      Status status = timeIntervals->initialize(
          TimeIntervals::Spec()
              .withDescription("Test epochs with tags")
              .withColumns(specs));
      REQUIRE(status == Status::Success);

      // Verify intervals group was created
      REQUIRE(io->objectExists("/intervals") == true);

      // Add rows with tags
      AQNWB::Types::RowData row1 = {
          {"start_time", 1.0f},
          {"stop_time", 2.0f},
          {"tags", std::vector<std::string> {"tag1", "tag2"}}};

      AQNWB::Types::RowData row2 = {
          {"start_time", 2.5f},
          {"stop_time", 3.5f},
          {"tags", std::vector<std::string> {"tag3"}}};

      REQUIRE(timeIntervals->addRow(row1) == Status::Success);
      REQUIRE(timeIntervals->addRow(row2) == Status::Success);

      REQUIRE(timeIntervals->finalize() == Status::Success);
    }

    // Read back and verify
    {
      auto io = createIO("HDF5", filename);
      io->open(FileMode::ReadOnly);
      auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);

      REQUIRE(timeIntervals != nullptr);

      auto tagsCol = timeIntervals->readTags();
      REQUIRE(tagsCol != nullptr);

      auto tagsIndexCol = timeIntervals->readTagsIndex();
      REQUIRE(tagsIndexCol != nullptr);

      auto tagsData = tagsCol->readData();
      auto tagsIndexData = tagsIndexCol->readData();

      REQUIRE(tagsData->getShape()[0] == 3);  // 3 tags total
      REQUIRE(tagsIndexData->getShape()[0] == 2);  // 2 rows

      auto tags = tagsData->values().data;

      REQUIRE(tags[0] == "tag1");
      REQUIRE(tags[1] == "tag2");
      REQUIRE(tags[2] == "tag3");

      auto tagsIndex = tagsIndexData->values().data;

      REQUIRE(tagsIndex[0] == 2);
      REQUIRE(tagsIndex[1] == 3);
    }
  }
}
TEST_CASE("TimeIntervals - float64 start_time and stop_time", "[TimeIntervals]")
{
  std::string filename = getTestFilePath("testTimeIntervalsFloat64.h5");
  // times for which float32 is not precise enough (spacing ~0.24 ms at 1 h)
  const std::vector<double> startTimes = {3600.0001, 3600.0002};
  const std::vector<double> stopTimes = {3600.00015, 3600.00025};

  {
    auto io = createIO("HDF5", filename);
    io->open(FileMode::Overwrite);
    auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);
    REQUIRE(timeIntervals != nullptr);

    // replace the default float32 time columns with float64 columns
    auto specs = TimeIntervals::createDefaultColumnSpecs("/intervals/epochs");
    std::transform(
        specs.begin(),
        specs.end(),
        specs.begin(),
        [](const DynamicTable::ColumnSpecPtr& spec)
            -> DynamicTable::ColumnSpecPtr
        {
          if (spec->name != "start_time" && spec->name != "stop_time") {
            return spec;
          }
          return ColumnSpec<VectorData>::create(
              spec->name,
              VectorData::Spec()
                  .withData(ArrayDataSetConfig(
                      BaseDataType::F64, SizeArray {0}, SizeArray {100}))
                  .withDescription(
                      "Start or stop time of the interval, in seconds."));
        });
    REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                          .withDescription("Test epochs")
                                          .withColumns(specs))
            == Status::Success);
    for (size_t i = 0; i < startTimes.size(); ++i) {
      AQNWB::Types::RowData row = {{"start_time", startTimes[i]},
                                   {"stop_time", stopTimes[i]}};
      REQUIRE(timeIntervals->addRow(row) == Status::Success);
    }
    REQUIRE(timeIntervals->finalize() == Status::Success);
    io->close();
  }

  {
    auto io = createIO("HDF5", filename);
    io->open(FileMode::ReadOnly);
    auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);
    REQUIRE(timeIntervals != nullptr);
    REQUIRE(io->getStorageObjectDataType("/intervals/epochs/start_time")
            == BaseDataType::F64);
    auto readStart =
        timeIntervals->readColumn<double>("start_time")->readData()->values();
    auto readStop =
        timeIntervals->readColumn<double>("stop_time")->readData()->values();
    REQUIRE(readStart.data == startTimes);
    REQUIRE(readStop.data == stopTimes);
    io->close();
  }
}

TEST_CASE("TimeIntervals - invalid start_time data type", "[TimeIntervals]")
{
  std::string filename = getTestFilePath("testTimeIntervalsInvalidType.h5");
  auto io = createIO("HDF5", filename);
  io->open(FileMode::Overwrite);
  auto timeIntervals = TimeIntervals::create("/intervals/epochs", io);
  REQUIRE(timeIntervals != nullptr);
  auto specs = TimeIntervals::createDefaultColumnSpecs("/intervals/epochs");
  std::transform(
      specs.begin(),
      specs.end(),
      specs.begin(),
      [](const DynamicTable::ColumnSpecPtr& spec) -> DynamicTable::ColumnSpecPtr
      {
        if (spec->name != "start_time") {
          return spec;
        }
        return ColumnSpec<VectorData>::create(
            spec->name,
            VectorData::Spec()
                .withData(ArrayDataSetConfig(
                    BaseDataType::I32, SizeArray {0}, SizeArray {100}))
                .withDescription("Start time of the interval, in seconds."));
      });
  // invalid column specs are rejected by DynamicTable::initialize
  REQUIRE(timeIntervals->initialize(TimeIntervals::Spec()
                                        .withDescription("Test epochs")
                                        .withColumns(specs))
          == Status::Failure);
  io->close();
}

TEST_CASE("TimeIntervals::Spec", "[epoch]")
{
  std::string path = getTestFilePath("testTimeIntervalsSpec.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("default columns")
  {
    auto intervals = NWB::TimeIntervals::create("/epochs", io);
    REQUIRE(intervals->initialize(
                NWB::TimeIntervals::Spec().withDescription("epochs"))
            == Status::Success);
    REQUIRE(io->objectExists("/epochs/start_time"));
  }

  SECTION("invalid columns write nothing")
  {
    std::vector<NWB::DynamicTable::ColumnSpecPtr> noId = {
        NWB::ColumnSpec<NWB::VectorData>::create(
            "col",
            NWB::VectorData::Spec()
                .withData(IO::ArrayDataSetConfig(
                    IO::BaseDataType::F32, SizeArray {0}, SizeArray {10}))
                .withDescription("col"))};
    REQUIRE(NWB::TimeIntervals::create("/intervals/bad", io)
                ->initialize(NWB::TimeIntervals::Spec().withColumns(noId))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/intervals"));
  }
  io->close();
}

// Disable deprecation warnings to test the deprecated methods
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)
#endif

TEST_CASE("TimeIntervals deprecated positional initialize", "[epoch]")
{
  std::string path =
      getTestFilePath("testTimeIntervalsDeprecatedInitialize.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("forwards to the spec")
  {
    auto intervals = NWB::TimeIntervals::create("/intervals_table", io);
    REQUIRE(intervals->initialize("epochs") == Status::Success);
    REQUIRE(io->objectExists("/intervals_table/start_time"));
  }

  SECTION("fails for invalid columns without writing anything")
  {
    std::vector<NWB::DynamicTable::ColumnSpecPtr> noId = {
        NWB::ColumnSpec<NWB::VectorData>::create(
            "col",
            NWB::VectorData::Spec()
                .withData(IO::ArrayDataSetConfig(
                    IO::BaseDataType::F32, SizeArray {0}, SizeArray {10}))
                .withDescription("col"))};
    REQUIRE(NWB::TimeIntervals::create("/bad_ti", io)->initialize("t", noId)
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/bad_ti"));
  }
  io->close();
}

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

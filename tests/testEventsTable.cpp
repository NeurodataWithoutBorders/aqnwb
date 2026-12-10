#include <algorithm>
#include <optional>
#include <stdexcept>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Types.hpp"
#include "io/BaseIO.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/event/DurationVectorData.hpp"
#include "nwb/event/EventsTable.hpp"
#include "nwb/event/TimestampVectorData.hpp"
#include "nwb/hdmf/table/ElementIdentifiers.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("EventsTable", "[event]")
{
  SECTION("test EventsTable is registered as a subclass of RegisteredType")
  {
    auto registry = AQNWB::NWB::RegisteredType::getRegistry();
    REQUIRE(registry.find("core::EventsTable") != registry.end());
  }

  SECTION("test EventsTable initialize, write, and read")
  {
    std::string path = getTestFilePath("testEventsTable.h5");
    std::string tablePath = "/events/test_events";
    std::string description = "Test events table";
    std::string sourceDescription = "Test source description";

    std::vector<float> timestamps = {0.0f, 0.1f, 0.25f, 0.5f, 0.75f};
    std::vector<float> durations = {0.01f, 0.02f, 0.03f, 0.04f, 0.05f};
    std::vector<std::string> annotations = {"a", "b", "c", "d", "e"};
    std::vector<int> ids = {1, 2, 3, 4, 5};

    SizeArray dataShape = {timestamps.size()};
    SizeArray positionOffset = {0};

    {
      std::shared_ptr<BaseIO> io = createIO("HDF5", path);
      io->open();

      // Verify events group does not exist initially
      REQUIRE(io->objectExists("/events") == false);

      auto eventsTable = AQNWB::NWB::EventsTable::create(tablePath, io);
      REQUIRE(eventsTable != nullptr);

      float timestampResolution = 1.0f / 30000.0f;
      float durationResolution = 1.0f / 30000.0f;
      auto specs = NWB::EventsTable::createDefaultColumnSpecs(
          timestampResolution, true, durationResolution, true, 100);
      Status initStatus =
          eventsTable->initialize(NWB::EventsTable::Spec()
                                      .withDescription(description)
                                      .withSourceDescription(sourceDescription)
                                      .withColumns(specs));
      REQUIRE(initStatus == Status::Success);

      // Verify events group was created
      REQUIRE(io->objectExists("/events") == true);

      // Write timestamps
      auto timestampColumn = eventsTable->readTimestampColumn();
      REQUIRE(timestampColumn != nullptr);
      Status writeTimestampStatus =
          timestampColumn->recordData()->writeDataBlock(
              dataShape, positionOffset, BaseDataType::F32, timestamps.data());
      REQUIRE(writeTimestampStatus == Status::Success);

      // Write durations
      auto durationColumn = eventsTable->readDurationColumn();
      REQUIRE(durationColumn != nullptr);
      Status writeDurationStatus = durationColumn->recordData()->writeDataBlock(
          dataShape, positionOffset, BaseDataType::F32, durations.data());
      REQUIRE(writeDurationStatus == Status::Success);

      // Write annotations
      auto annotationColumn = eventsTable->readAnnotationColumn();
      REQUIRE(annotationColumn != nullptr);
      Status writeAnnotationStatus =
          annotationColumn->recordData()->writeDataBlock(
              dataShape, positionOffset, BaseDataType::V_STR, annotations);
      REQUIRE(writeAnnotationStatus == Status::Success);

      // Set row IDs
      Status setRowIDsStatus = eventsTable->setRowIDs(ids);
      REQUIRE(setRowIDsStatus == Status::Success);

      Status finalizeStatus = eventsTable->finalize();
      REQUIRE(finalizeStatus == Status::Success);

      io->close();
    }

    {
      std::shared_ptr<BaseIO> io = createIO("HDF5", path);
      io->open();

      auto readDataUntyped = NWB::RegisteredType::create(tablePath, io);
      REQUIRE(readDataUntyped != nullptr);

      auto readEventsTable =
          std::dynamic_pointer_cast<AQNWB::NWB::EventsTable>(readDataUntyped);
      REQUIRE(readEventsTable != nullptr);

      REQUIRE(readEventsTable->getNamespace() == "core");
      REQUIRE(readEventsTable->getTypeName() == "EventsTable");

      auto descriptionData = readEventsTable->readDescription();
      REQUIRE(descriptionData->values().data[0] == description);

      auto sourceDescriptionData = readEventsTable->readSourceDescription();
      REQUIRE(sourceDescriptionData->values().data[0] == sourceDescription);

      // readRows resolves and caches columns before the typed accessors below.
      const auto rows = readEventsTable->readRows();
      REQUIRE(rows.size() == timestamps.size());

      // Read timestamps
      auto readTimestampColumn = readEventsTable->readTimestampColumn();
      REQUIRE(readTimestampColumn != nullptr);
      auto readTimestampValues = readTimestampColumn->readData()->values().data;
      REQUIRE(readTimestampValues.size() == timestamps.size());
      for (size_t i = 0; i < readTimestampValues.size(); ++i) {
        REQUIRE(readTimestampValues[i] == Catch::Approx(timestamps[i]));
      }

      // Read durations
      auto readDurationColumn = readEventsTable->readDurationColumn();
      REQUIRE(readDurationColumn != nullptr);
      auto readDurationValues = readDurationColumn->readData()->values().data;
      REQUIRE(readDurationValues.size() == durations.size());
      for (size_t i = 0; i < readDurationValues.size(); ++i) {
        REQUIRE(readDurationValues[i] == Catch::Approx(durations[i]));
      }

      // Read annotations
      auto readAnnotationColumn = readEventsTable->readAnnotationColumn();
      REQUIRE(readAnnotationColumn != nullptr);
      auto readAnnotationColumnTyped =
          AQNWB::NWB::VectorDataTyped<std::string>::fromVectorData(
              readAnnotationColumn);
      REQUIRE(readAnnotationColumnTyped != nullptr);
      auto readAnnotationValues =
          readAnnotationColumnTyped->readData()->values().data;
      REQUIRE(readAnnotationValues.size() == annotations.size());
      for (size_t i = 0; i < readAnnotationValues.size(); ++i) {
        REQUIRE(readAnnotationValues[i] == annotations[i]);
      }

      // Read row IDs
      auto readIdsData =
          readEventsTable->readIdColumn()->readData()->values().data;
      REQUIRE(readIdsData == ids);

      io->close();
    }
  }

  SECTION("test EventsTable initialize with optional parameters")
  {
    std::string path = getTestFilePath("testEventsTableOptional.h5");
    std::string tablePath = "/events/test_events_optional";
    std::string description = "Test events table optional";

    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    auto eventsTable = AQNWB::NWB::EventsTable::create(tablePath, io);
    REQUIRE(eventsTable != nullptr);

    // Use std::nullopt for resolutions and sourceDescription
    auto specs = NWB::EventsTable::createDefaultColumnSpecs(
        std::nullopt, false, std::nullopt, false, 100);
    Status initStatus =
        eventsTable->initialize(NWB::EventsTable::Spec()
                                    .withDescription(description)
                                    .withColumns(specs));
    REQUIRE(initStatus == Status::Success);

    // Verify timestamp column exists but has no resolution attribute
    auto timestampColumn = eventsTable->readTimestampColumn();
    REQUIRE(timestampColumn != nullptr);
    auto timestampRes = timestampColumn->readResolution();
    REQUIRE(timestampRes->exists() == false);  // Should not exist

    // Verify duration column does not exist
    auto durationColumn = eventsTable->readDurationColumn();
    REQUIRE(durationColumn == nullptr);

    // Verify source_description attribute does not exist
    auto sourceDesc = eventsTable->readSourceDescription();
    REQUIRE(sourceDesc->exists() == false);

    io->close();
  }

  SECTION("test EventsTable initialize at non-events path")
  {
    std::string path = getTestFilePath("testEventsTableNonEventsPath.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Verify events group does not exist initially
    REQUIRE(io->objectExists("/events") == false);
    REQUIRE(io->createGroup("/events2") == Status::Success);

    auto eventsTable =
        AQNWB::NWB::EventsTable::create("/events2/test_events", io);
    REQUIRE(eventsTable != nullptr);

    auto specs = NWB::EventsTable::createDefaultColumnSpecs(
        0.01f, true, 0.01f, true, 100);
    Status initStatus = eventsTable->initialize(
        NWB::EventsTable::Spec()
            .withDescription("Test events table")
            .withSourceDescription("Test source description")
            .withColumns(specs));
    REQUIRE(initStatus == Status::Success);

    // Verify events group was NOT created
    REQUIRE(io->objectExists("/events") == false);

    io->close();
  }

  SECTION("test EventsTable initialize fails after IO deletion")
  {
    auto io = createIO("HDF5", getTestFilePath("testEventsTableNoIO.h5"));
    auto eventsTable =
        AQNWB::NWB::EventsTable::create("/events/test_events", io);
    REQUIRE(eventsTable != nullptr);

    io.reset();

    auto specs = NWB::EventsTable::createDefaultColumnSpecs(
        0.01f, true, 0.01f, true, 100);
    Status initStatus =
        eventsTable->initialize(NWB::EventsTable::Spec()
                                    .withDescription("Missing IO")
                                    .withSourceDescription("")
                                    .withColumns(specs));
    REQUIRE(initStatus == Status::Failure);
  }

  SECTION("test EventsTable validation")
  {
    std::string path = getTestFilePath("testEventsTableValidation.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    auto eventsTable =
        AQNWB::NWB::EventsTable::create("/events/test_events", io);

    // 1. Valid default specs contain a TimestampVectorData timestamp column.
    std::vector<NWB::DynamicTable::ColumnSpecPtr> validSpecs =
        NWB::EventsTable::createDefaultColumnSpecs();
    REQUIRE(eventsTable->validateColumnSpecs(validSpecs) == Status::Success);

    // 2. Timestamp must have the expected column type, shape, and dtype.
    auto wrongTimestampSpecType = validSpecs;
    wrongTimestampSpecType[1] = NWB::ColumnSpec<NWB::VectorData>::create(
        "timestamp",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
            .withDescription("timestamp"));
    auto wrongTimestampShape = validSpecs;
    wrongTimestampShape[1] = NWB::ColumnSpec<NWB::TimestampVectorData>::create(
        "timestamp",
        NWB::TimestampVectorData::Spec()
            .withData(
                IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0, 1}, {1, 1}))
            .withDescription("timestamp"));
    auto wrongTimestampDataType = validSpecs;
    wrongTimestampDataType[1] =
        NWB::ColumnSpec<NWB::TimestampVectorData>::create(
            "timestamp",
            NWB::TimestampVectorData::Spec()
                .withData(
                    IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}))
                .withDescription("timestamp"));

    REQUIRE(eventsTable->validateColumnSpecs(wrongTimestampSpecType)
            == Status::Failure);
    REQUIRE(eventsTable->validateColumnSpecs(wrongTimestampShape)
            == Status::Failure);
    REQUIRE(eventsTable->validateColumnSpecs(wrongTimestampDataType)
            == Status::Failure);

    // 3. The optional columns are checked only if they exist.
    auto withOptionalColumns = NWB::EventsTable::createDefaultColumnSpecs(
        std::nullopt, true, std::nullopt, true);
    REQUIRE(eventsTable->validateColumnSpecs(withOptionalColumns)
            == Status::Success);
    auto float64Duration = validSpecs;
    float64Duration.push_back(NWB::ColumnSpec<NWB::DurationVectorData>::create(
        "duration",
        NWB::DurationVectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F64, {0}, {10}))
            .withDescription("duration")));
    REQUIRE(eventsTable->validateColumnSpecs(float64Duration)
            == Status::Success);
    auto wrongDurationSpecType = validSpecs;
    wrongDurationSpecType.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
        "duration",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
            .withDescription("duration")));
    auto wrongDurationDataType = validSpecs;
    wrongDurationDataType.push_back(
        NWB::ColumnSpec<NWB::DurationVectorData>::create(
            "duration",
            NWB::DurationVectorData::Spec()
                .withData(
                    IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}))
                .withDescription("duration")));
    auto wrongAnnotationDataType = validSpecs;
    wrongAnnotationDataType.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
        "annotation",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
            .withDescription("annotation")));
    REQUIRE(eventsTable->validateColumnSpecs(wrongDurationSpecType)
            == Status::Failure);
    REQUIRE(eventsTable->validateColumnSpecs(wrongDurationDataType)
            == Status::Failure);
    REQUIRE(eventsTable->validateColumnSpecs(wrongAnnotationDataType)
            == Status::Failure);

    REQUIRE(eventsTable->initialize(NWB::EventsTable::Spec()
                                        .withDescription("Test Events")
                                        .withSourceDescription("")
                                        .withColumns(wrongTimestampSpecType))
            == Status::Failure);
    REQUIRE(eventsTable->initialize(NWB::EventsTable::Spec()
                                        .withDescription("Test Events")
                                        .withSourceDescription("")
                                        .withColumns(wrongTimestampShape))
            == Status::Failure);
    REQUIRE(eventsTable->initialize(NWB::EventsTable::Spec()
                                        .withDescription("Test Events")
                                        .withSourceDescription("")
                                        .withColumns(wrongTimestampDataType))
            == Status::Failure);

    io->close();
  }

  SECTION("test EventsTable addColumn checks the optional columns")
  {
    std::string path = getTestFilePath("testEventsTableAddColumnCheck.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    auto eventsTable =
        AQNWB::NWB::EventsTable::create("/events/test_events", io);
    REQUIRE(eventsTable->initialize(
                NWB::EventsTable::Spec().withDescription("Test events"))
            == Status::Success);

    auto wrongDuration = NWB::ColumnSpec<NWB::VectorData>::create(
        "duration",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
            .withDescription("duration"));
    auto duration = NWB::ColumnSpec<NWB::DurationVectorData>::create(
        "duration",
        NWB::DurationVectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
            .withDescription("duration"));

    // A subset of the columns: the missing timestamp column is not an error
    REQUIRE(eventsTable->validateColumnSpecs({duration}, true)
            == Status::Success);
    REQUIRE(eventsTable->validateColumnSpecs({duration}) == Status::Failure);
    REQUIRE(eventsTable->validateColumnSpecs({wrongDuration}, true)
            == Status::Failure);

    // addColumn checks the column against the schema before writing
    REQUIRE(eventsTable->addColumn(wrongDuration) == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/events/test_events/duration"));
    REQUIRE(eventsTable->addColumn(duration) == Status::Success);
    REQUIRE(io->objectExists("/events/test_events/duration"));

    io->close();
  }

  SECTION("test EventsTable initialize with defaulted columnSpecs")
  {
    std::string path = getTestFilePath("testEventsTableDefaultedSpecs.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    auto eventsTable =
        AQNWB::NWB::EventsTable::create("/events/test_events", io);
    REQUIRE(eventsTable != nullptr);

    // Call initialize with only description, allowing columnSpecs to default
    Status initStatus = eventsTable->initialize(
        NWB::EventsTable::Spec().withDescription("Test events"));
    REQUIRE(initStatus == Status::Success);

    // Verify timestamp column was created
    auto timestampColumn = eventsTable->readTimestampColumn();
    REQUIRE(timestampColumn != nullptr);

    io->close();
  }
}

TEST_CASE("EventsTable - float64 timestamp column", "[event]")
{
  std::string path = getTestFilePath("testEventsTableFloat64.h5");
  std::string tablePath = "/events/test_events";
  // times for which float32 is not precise enough (spacing ~0.24 ms at 1 h)
  const std::vector<double> timestamps = {3600.0001, 3600.0002, 3600.00033};

  {
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();
    auto eventsTable = NWB::EventsTable::create(tablePath, io);
    REQUIRE(eventsTable != nullptr);

    // replace the default float32 timestamp column with a float64 column
    auto specs = NWB::EventsTable::createDefaultColumnSpecs(1.0f / 30000.0f);
    const NWB::DynamicTable::ColumnSpecPtr float64Timestamp =
        NWB::ColumnSpec<NWB::TimestampVectorData>::create(
            "timestamp",
            NWB::TimestampVectorData::Spec()
                .withData(IO::ArrayDataSetConfig(
                    IO::BaseDataType::F64, SizeArray {0}, SizeArray {100}))
                .withDescription("Time of each event, in seconds.")
                .withResolution(1.0f / 30000.0f));
    std::replace_if(
        specs.begin(),
        specs.end(),
        [](const NWB::DynamicTable::ColumnSpecPtr& spec)
        { return spec->name == "timestamp"; },
        float64Timestamp);
    REQUIRE(eventsTable->initialize(NWB::EventsTable::Spec()
                                        .withDescription("Test events")
                                        .withSourceDescription("Test source")
                                        .withColumns(specs))
            == Status::Success);
    for (double timestamp : timestamps) {
      AQNWB::Types::RowData row = {{"timestamp", timestamp}};
      REQUIRE(eventsTable->addRow(row) == Status::Success);
    }
    REQUIRE(eventsTable->finalize() == Status::Success);
    io->close();
  }

  {
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open(IO::FileMode::ReadOnly);
    auto eventsTable = NWB::EventsTable::create(tablePath, io);
    REQUIRE(eventsTable != nullptr);
    REQUIRE(io->getStorageObjectDataType(tablePath + "/timestamp")
            == IO::BaseDataType::F64);
    auto readTimestamps =
        eventsTable->readColumn<double>("timestamp")->readData()->values();
    REQUIRE(readTimestamps.data == timestamps);
    io->close();
  }
}

TEST_CASE("EventsTable::Spec", "[event]")
{
  std::string path = getTestFilePath("testEventsTableSpec.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("default columns and attributes")
  {
    auto events = NWB::EventsTable::create("/events_table", io);
    REQUIRE(events->initialize(NWB::EventsTable::Spec()
                                   .withDescription("events")
                                   .withSourceDescription("a source"))
            == Status::Success);
    REQUIRE(io->objectExists("/events_table/timestamp"));
    REQUIRE(io->attributeExists("/events_table/source_description"));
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
    REQUIRE(NWB::EventsTable::create("/events/bad", io)
                ->initialize(NWB::EventsTable::Spec().withColumns(noId))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/events"));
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

TEST_CASE("EventsTable deprecated positional initialize and names", "[event]")
{
  std::string path = getTestFilePath("testEventsTableDeprecatedInitialize.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("forwards to the spec")
  {
    auto events = NWB::EventsTable::create("/events_table", io);
    REQUIRE(events->initialize("events", "a source") == Status::Success);
    REQUIRE(events->readSourceDescription()->values().data[0] == "a source");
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
    REQUIRE(NWB::EventsTable::create("/bad_et", io)
                ->initialize("t", std::nullopt, noId)
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/bad_et"));
  }

  SECTION("createDefaultDataSpecs is the old name of createDefaultColumnSpecs")
  {
    REQUIRE(NWB::EventsTable::createDefaultDataSpecs().size()
            == NWB::EventsTable::createDefaultColumnSpecs().size());
  }
  io->close();
}

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

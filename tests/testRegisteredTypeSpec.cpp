#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Channel.hpp"
#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/hdf5/HDF5ArrayDataSetConfig.hpp"
#include "io/nwbio_utils.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/RegisteredTypeSpec.hpp"
#include "nwb/base/ProcessingModule.hpp"
#include "nwb/base/TimeSeries.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/ecephys/ElectricalSeries.hpp"
#include "nwb/ecephys/SpikeEventSeries.hpp"
#include "nwb/epoch/TimeIntervals.hpp"
#include "nwb/event/DurationVectorData.hpp"
#include "nwb/event/EventsTable.hpp"
#include "nwb/event/TimestampVectorData.hpp"
#include "nwb/file/ElectrodeGroup.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "nwb/file/Subject.hpp"
#include "nwb/hdmf/table/ColumnSpec.hpp"
#include "nwb/hdmf/table/DynamicTable.hpp"
#include "nwb/hdmf/table/ElementIdentifiers.hpp"
#include "nwb/hdmf/table/MeaningsTable.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "nwb/hdmf/table/VectorIndex.hpp"
#include "nwb/misc/AnnotationSeries.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

namespace
{
/// Configuration that does not override clone
class IncompleteDataSetConfig : public IO::ArrayDataSetConfig
{
public:
  using IO::ArrayDataSetConfig::ArrayDataSetConfig;
};

/// Spec with optional list fields to test the setters of DEFINE_SPEC_FIELD
struct OptionalFieldsSpec : public NWB::RegisteredTypeSpec
{
  DEFINE_SPEC_FIELD(OptionalFieldsSpec,
                    std::optional<std::vector<std::string>>,
                    keywords,
                    withKeywords,
                    std::nullopt)
  DEFINE_SPEC_FIELD(OptionalFieldsSpec,
                    std::optional<std::string>,
                    lab,
                    withLab,
                    std::nullopt)
  DEFINE_SPEC_FIELD(
      OptionalFieldsSpec, std::vector<int>, counts, withCounts, {})
};

/// Derived spec that re-exposes the setters of OptionalFieldsSpec
struct DerivedOptionalFieldsSpec : public OptionalFieldsSpec
{
  INHERIT_SPEC_SETTER(DerivedOptionalFieldsSpec,
                      OptionalFieldsSpec,
                      keywords,
                      withKeywords)
  INHERIT_SPEC_SETTER(DerivedOptionalFieldsSpec,
                      OptionalFieldsSpec,
                      lab,
                      withLab)
};

// Types to test the checks of REGISTER_SUBCLASS_IMPL for the Spec convention
struct ConventionBase
{
  struct Spec : public NWB::RegisteredTypeSpec
  {
  };
  Status initialize(const Spec& spec);
};

/// Adds no fields, so it uses the Spec and initialize of its parent
struct ConventionInherited : public ConventionBase
{
};

/// Defines its own Spec and initialize
struct ConventionOwnSpec : public ConventionBase
{
  struct Spec : public ConventionBase::Spec
  {
  };
  Status initialize(const Spec& spec);
};

/// Defines its own Spec, but the initialize of the parent would ignore it
struct ConventionMissingInitialize : public ConventionBase
{
  struct Spec : public ConventionBase::Spec
  {
  };
};

/// A positional initialize hides the initialize of the parent
struct ConventionPositionalOnly : public ConventionBase
{
  Status initialize(const std::string& description);
};

/// The Spec does not derive from RegisteredTypeSpec
struct ConventionPlainSpec
{
  struct Spec
  {
  };
  Status initialize(const Spec& spec);
};

/// The initialize method is not public
class ConventionPrivateInitialize
{
public:
  struct Spec : public NWB::RegisteredTypeSpec
  {
  };

private:
  Status initialize(const Spec& spec);
};
}  // namespace

TEST_CASE("Spec convention checks of REGISTER_SUBCLASS_IMPL", "[spec]")
{
  // REGISTER_SUBCLASS_IMPL checks these traits at compile time for all
  // registered types, so these checks only need to compile.
  using NWB::detail::HasRegisteredTypeSpec;
  using NWB::detail::HasSpecInitialize;

  // Registered types, including types that use the spec of their parent
  static_assert(HasRegisteredTypeSpec<NWB::TimeSeries>::value);
  static_assert(HasSpecInitialize<NWB::TimeSeries>::value);
  static_assert(HasSpecInitialize<NWB::ElementIdentifiers>::value);
  static_assert(HasSpecInitialize<NWB::TimeIntervals>::value);
  static_assert(HasSpecInitialize<NWB::NWBFile>::value);

  static_assert(HasRegisteredTypeSpec<ConventionInherited>::value);
  static_assert(HasSpecInitialize<ConventionInherited>::value);
  static_assert(HasSpecInitialize<ConventionOwnSpec>::value);

  static_assert(!HasRegisteredTypeSpec<NWB::RegisteredType>::value);
  static_assert(!HasSpecInitialize<ConventionMissingInitialize>::value);
  static_assert(!HasSpecInitialize<ConventionPositionalOnly>::value);
  static_assert(!HasRegisteredTypeSpec<ConventionPlainSpec>::value);
  static_assert(!HasSpecInitialize<ConventionPrivateInitialize>::value);
  SUCCEED();
}

TEST_CASE("RegisteredTypeSpec base class", "[spec]")
{
  SECTION("DataSpecs are RegisteredTypeSpecs")
  {
    auto dataSpec = NWB::ColumnSpec<NWB::VectorData>::create(
        "col",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}))
            .withDescription("a column"));
    std::shared_ptr<NWB::RegisteredTypeSpec> baseSpec = dataSpec;
    REQUIRE(baseSpec->validate() == Status::Success);
  }
}

TEST_CASE("RegisteredTypeSpec fields and setters", "[spec]")
{
  IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0, 2}, {10, 2});

  SECTION("default values")
  {
    NWB::TimeSeries::Spec spec;
    REQUIRE(spec.data == nullptr);
    REQUIRE(spec.unit.empty());
    REQUIRE(spec.description == "no description");
    REQUIRE(spec.comments == "no comments");
    REQUIRE(spec.continuity == NWB::TimeSeries::ContinuityType::Undefined);
    REQUIRE_FALSE(spec.startingTime.has_value());
    REQUIRE(spec.controlDescription.empty());

    REQUIRE(NWB::ElectricalSeries::Spec().unit == "volts");
    REQUIRE(NWB::ElectricalSeries::Spec().useChannelConversion);
    REQUIRE(NWB::AnnotationSeries::Spec().unit == "n/a");
    REQUIRE_FALSE(NWB::Device::Spec().manufacturer.has_value());
  }

  SECTION("setters store values and data configurations are copied")
  {
    auto spec = NWB::TimeSeries::Spec()
                    .withData(config)
                    .withUnit("volts")
                    .withStartingTime(1.5)
                    .withControlDescription({"a", "b"});
    REQUIRE(spec.data != nullptr);
    REQUIRE(spec.data.get() != &config);
    REQUIRE(spec.unit == "volts");
    REQUIRE(spec.startingTime.value() > 1.0);
    REQUIRE(spec.controlDescription.size() == 2);
  }

  SECTION("withData keeps the dynamic type of the configuration")
  {
    IO::HDF5::HDF5ArrayDataSetConfig hdf5Config(
        IO::BaseDataType::F32, {0, 2}, {10, 2});
    const IO::BaseArrayDataSetConfig& baseRef = hdf5Config;
    auto spec = NWB::TimeSeries::Spec().withData(baseRef);
    REQUIRE(std::dynamic_pointer_cast<const IO::HDF5::HDF5ArrayDataSetConfig>(
                spec.data)
            != nullptr);
    auto linkSpec = NWB::TimeSeries::Spec().withData(
        IO::LinkArrayDataSetConfig("/some/data"));
    REQUIRE(linkSpec.data->isLink());

    // Column specs keep the dynamic type of the configuration as well
    auto columnSpec = NWB::ColumnSpec<NWB::VectorData>::create(
        "col",
        NWB::VectorData::Spec()
            .withData(hdf5Config)
            .withDescription("a column"));
    REQUIRE(dynamic_cast<const IO::HDF5::HDF5ArrayDataSetConfig*>(
                columnSpec->getDataConfig())
            != nullptr);
  }

  SECTION("a configuration that does not override clone is not copied")
  {
    // A copy as ArrayDataSetConfig would lose the settings of the subclass
    IncompleteDataSetConfig incomplete(IO::BaseDataType::F32, {0}, {10});
    REQUIRE(incomplete.clone() == nullptr);
    auto spec = NWB::TimeSeries::Spec().withData(incomplete).withUnit("volts");
    REQUIRE(spec.data == nullptr);
    REQUIRE(spec.validate() == Status::Failure);
    // Column specs report it via validate, before anything is written
    auto columnSpec = NWB::ColumnSpec<NWB::VectorData>::create(
        "col",
        NWB::VectorData::Spec()
            .withData(incomplete)
            .withDescription("a column"));
    REQUIRE(columnSpec->validate() == Status::Failure);
  }

  SECTION("links to other objects are shared, not copied")
  {
    std::string path = getTestFilePath("testSpecSharedLink.h5");
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();
    auto device = NWB::Device::create("/device", io);
    auto spec = NWB::ElectrodeGroup::Spec().withDevice(device);
    REQUIRE(spec.device == device);
    io->close();
  }

  SECTION("chaining inherited setters returns the derived spec")
  {
    Types::ChannelVector channels = getMockChannelArrays(2, 1)[0];
    auto spec = NWB::SpikeEventSeries::Spec()
                    .withData(config)
                    .withDescription("spikes")
                    .withChannelVector(channels)
                    .withUseChannelConversion(false);
    static_assert(std::is_same_v<decltype(spec), NWB::SpikeEventSeries::Spec>,
                  "chained setters must return the derived spec");
    static_assert(std::is_same_v<
                      decltype(NWB::ElectricalSeries::Spec().withComments("c")),
                      NWB::ElectricalSeries::Spec&>,
                  "inherited setters must return the derived spec");
    REQUIRE(spec.description == "spikes");
    REQUIRE(spec.channelVector.size() == 2);
    REQUIRE_FALSE(spec.useChannelConversion);
  }

  SECTION("inherited setters accept braced lists and all base overloads")
  {
    Types::ChannelVector channels = getMockChannelArrays(2, 1)[0];
    // A braced list uses the overload with the type of the field
    auto spec = NWB::SpikeEventSeries::Spec()
                    .withChannelVector({channels[0], channels[1]})
                    .withControlDescription({"a", "b"});
    static_assert(std::is_same_v<decltype(spec), NWB::SpikeEventSeries::Spec>,
                  "chained setters must return the derived spec");
    REQUIRE(spec.channelVector.size() == 2);
    REQUIRE(spec.controlDescription == std::vector<std::string> {"a", "b"});

    // Both withData overloads of TimeSeries::Spec remain available
    auto configPtr = std::make_shared<const IO::ArrayDataSetConfig>(config);
    NWB::TimeSeries::Spec::DataConfigPtr dataPtr = configPtr;
    REQUIRE(NWB::SpikeEventSeries::Spec().withData(dataPtr).data == dataPtr);
    REQUIRE(NWB::SpikeEventSeries::Spec().withData(configPtr).data == dataPtr);
    auto copied = NWB::SpikeEventSeries::Spec().withData(config).data;
    REQUIRE(copied != nullptr);
    REQUIRE(copied != dataPtr);  // copied via clone
  }
}

TEST_CASE("Setters of optional spec fields", "[spec]")
{
  SECTION("braced lists and plain values")
  {
    auto spec = OptionalFieldsSpec()
                    .withKeywords({"a", "b"})
                    .withLab("Test lab")
                    .withCounts({1, 2});
    REQUIRE(spec.keywords == std::vector<std::string> {"a", "b"});
    REQUIRE(spec.lab == std::string("Test lab"));
    REQUIRE(spec.counts == std::vector<int> {1, 2});
  }

  SECTION("set from an std::optional and unset via std::nullopt")
  {
    std::optional<std::string> lab = "Test lab";
    auto spec = OptionalFieldsSpec().withLab(lab).withKeywords({"a"});
    REQUIRE(spec.lab == lab);
    spec.withLab(std::nullopt).withKeywords(std::nullopt);
    REQUIRE_FALSE(spec.lab.has_value());
    REQUIRE_FALSE(spec.keywords.has_value());
    const std::optional<std::vector<std::string>> unset;
    REQUIRE_FALSE(OptionalFieldsSpec()
                      .withKeywords({"a"})
                      .withKeywords(unset)
                      .keywords.has_value());
  }

  SECTION("inherited setters of optional fields")
  {
    auto spec = DerivedOptionalFieldsSpec()
                    .withKeywords({"a", "b"})
                    .withLab("Test lab");
    static_assert(std::is_same_v<decltype(spec), DerivedOptionalFieldsSpec>,
                  "chained setters must return the derived spec");
    REQUIRE(spec.keywords == std::vector<std::string> {"a", "b"});
    spec.withLab(std::nullopt)
        .withKeywords(std::optional<std::vector<std::string>>());
    REQUIRE_FALSE(spec.lab.has_value());
    REQUIRE_FALSE(spec.keywords.has_value());
  }

  SECTION("optional fields of the NWB types")
  {
    auto series = NWB::ElectricalSeries::Spec().withStartingTime(0.5);
    REQUIRE(series.startingTime == 0.5);
    REQUIRE_FALSE(
        series.withStartingTime(std::nullopt).startingTime.has_value());
    auto subject = NWB::Subject::Spec().withAge("P90D").withAge(std::nullopt);
    REQUIRE_FALSE(subject.age.has_value());
  }
}

TEST_CASE("RegisteredTypeSpec validation", "[spec]")
{
  IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0}, {10});

  SECTION("TimeSeries")
  {
    REQUIRE(NWB::TimeSeries::Spec().withUnit("volts").validate()
            == Status::Failure);  // missing data
    REQUIRE(NWB::TimeSeries::Spec().withData(config).validate()
            == Status::Failure);  // missing unit
    REQUIRE(NWB::TimeSeries::Spec()
                .withData(config)
                .withUnit("volts")
                .withStartingTime(-1.0)
                .validate()
            == Status::Failure);  // negative starting time
    REQUIRE(NWB::TimeSeries::Spec()
                .withData(config)
                .withUnit("volts")
                .withStartingTime(0.0)
                .withStartingTimeRate(0.0f)
                .validate()
            == Status::Failure);  // invalid rate
    REQUIRE(
        NWB::TimeSeries::Spec().withData(config).withUnit("volts").validate()
        == Status::Success);
  }

  SECTION("ElectricalSeries")
  {
    Types::ChannelVector channels = getMockChannelArrays(2, 1)[0];
    REQUIRE(NWB::ElectricalSeries::Spec().withData(config).validate()
            == Status::Failure);  // missing channels
    REQUIRE(NWB::ElectricalSeries::Spec()
                .withData(config)
                .withChannelVector(channels)
                .withUnit("millivolts")
                .validate()
            == Status::Failure);  // unit is fixed to volts
    REQUIRE(NWB::ElectricalSeries::Spec()
                .withData(config)
                .withChannelVector(channels)
                .validate()
            == Status::Success);
  }

  SECTION("AnnotationSeries")
  {
    REQUIRE(NWB::AnnotationSeries::Spec().withData(config).validate()
            == Status::Success);
    // The fixed values can only be changed via the TimeSeries::Spec setters,
    // which validate() rejects
    REQUIRE(NWB::AnnotationSeries::Spec()
                .withData(config)
                .withUnit("volts")
                .validate()
            == Status::Failure);
    REQUIRE(NWB::AnnotationSeries::Spec()
                .withData(config)
                .withConversion(2.0f)
                .validate()
            == Status::Failure);
  }

  SECTION("ElectrodeGroup")
  {
    REQUIRE(NWB::ElectrodeGroup::Spec().withLocation("CA1").validate()
            == Status::Failure);  // missing device
  }

  SECTION("validation through a base spec reference uses the derived checks")
  {
    NWB::ElectricalSeries::Spec esSpec;
    esSpec.withData(config);
    const NWB::TimeSeries::Spec& tsRef = esSpec;
    REQUIRE(tsRef.validate() == Status::Failure);  // missing channels
  }
}

TEST_CASE("Initialize RegisteredTypes from specs", "[spec]")
{
  SECTION("invalid specs fail without creating the object")
  {
    std::string path = getTestFilePath("testSpecInvalid.h5");
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();
    auto ts = NWB::TimeSeries::create("/ts", io);
    REQUIRE(ts->initialize(NWB::TimeSeries::Spec().withUnit("volts"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/ts"));

    auto device = NWB::Device::create("/device", io);
    auto group = NWB::ElectrodeGroup::create("/group", io);
    REQUIRE(group->initialize(NWB::ElectrodeGroup::Spec().withLocation("CA1"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/group"));
    io->close();
  }

  SECTION("create and initialize from a spec")
  {
    std::string path = getTestFilePath("testSpecCreateInitialize.h5");
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();

    auto module = NWB::ProcessingModule::create("/processing_module", io);
    REQUIRE(module != nullptr);
    REQUIRE(module->initialize(
                NWB::ProcessingModule::Spec().withDescription("processed data"))
            == Status::Success);
    REQUIRE(module->getPath() == "/processing_module");

    auto device = NWB::Device::create("/device", io);
    REQUIRE(device != nullptr);
    REQUIRE(device->initialize(NWB::Device::Spec().withDescription("a device"))
            == Status::Success);

    auto invalidGroup = NWB::ElectrodeGroup::create("/invalid_group", io);
    REQUIRE(invalidGroup->initialize(NWB::ElectrodeGroup::Spec())
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/invalid_group"));
    io->close();

    std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
    readIO->open(IO::FileMode::ReadOnly);
    auto readModule = NWB::RegisteredType::create<NWB::ProcessingModule>(
        "/processing_module", readIO);
    REQUIRE(readModule->readDescription()->values().data[0]
            == "processed data");
    auto readDevice =
        NWB::RegisteredType::create<NWB::Device>("/device", readIO);
    REQUIRE(readDevice->readDescription()->values().data[0] == "a device");
    // manufacturer is optional and not written if not set
    REQUIRE_FALSE(readDevice->readManufacturer()->exists());
    readIO->close();
  }

  SECTION("TimeSeries with a regular sampling rate")
  {
    std::string path = getTestFilePath("testSpecTimeSeriesRate.h5");
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();
    auto ts = NWB::TimeSeries::create("/ts", io);
    IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0}, {10});
    REQUIRE(ts->initialize(NWB::TimeSeries::Spec()
                               .withData(config)
                               .withUnit("m/s")
                               .withStartingTime(2.0)
                               .withStartingTimeRate(100.0f))
            == Status::Success);
    io->close();

    std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
    readIO->open(IO::FileMode::ReadOnly);
    auto readTs = NWB::RegisteredType::create<NWB::TimeSeries>("/ts", readIO);
    REQUIRE(readTs->readStartingTime()->exists());
    REQUIRE_FALSE(readTs->readTimestamps()->exists());
    REQUIRE(readTs->readStartingTimeRate()->values().data[0] > 99.0f);
    readIO->close();
  }
}

TEST_CASE("Initialize a DynamicTable from a spec", "[spec]")
{
  std::string path = getTestFilePath("testSpecDynamicTable.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  auto columns = NWB::DynamicTable::createDefaultColumnSpecs();
  columns.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
      "values",
      NWB::VectorData::Spec()
          .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
          .withDescription("the values")));
  auto spec = NWB::DynamicTable::Spec()
                  .withDescription("a test table")
                  .withColumns(columns);

  auto table = NWB::DynamicTable::create("/table", io);
  REQUIRE(table->initialize(spec) == Status::Success);
  REQUIRE(table->finalize() == Status::Success);
  io->close();

  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readTable =
      NWB::RegisteredType::create<NWB::DynamicTable>("/table", readIO);
  REQUIRE(readTable->readDescription()->values().data[0] == "a test table");
  REQUIRE(readIO->objectExists("/table/id"));
  REQUIRE(readIO->objectExists("/table/values"));
  readIO->close();
}

// Disable deprecation warnings to test the deprecated positional initialize
// overloads, which are kept for backward compatibility
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)
#endif

TEST_CASE("Deprecated positional initialize methods", "[spec]")
{
  std::string path = getTestFilePath("testSpecDeprecatedInitialize.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(2, 1);
  std::string groupName = mockArrays[0][0].getGroupName();
  io->createGroup("/general");
  io->createGroup("/general/devices");
  io->createGroup("/general/extracellular_ephys");

  auto device = NWB::Device::create("/general/devices/" + groupName, io);
  REQUIRE(device->initialize("description", "unknown") == Status::Success);
  auto elecGroup = NWB::ElectrodeGroup::create(
      "/general/extracellular_ephys/" + groupName, io);
  REQUIRE(elecGroup->initialize("description", "unknown", device)
          == Status::Success);
  auto elecTable = NWB::ElectrodesTable::create(io);
  REQUIRE(elecTable->initialize("description") == Status::Success);
  elecTable->addElectrodes(mockArrays[0]);
  REQUIRE(elecTable->finalize() == Status::Success);

  IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0, 2}, {10, 2});
  auto es = NWB::ElectricalSeries::create("/es", io);
  REQUIRE(es->initialize(config, mockArrays[0], "es") == Status::Success);
  IO::ArrayDataSetConfig sesConfig(
      IO::BaseDataType::F32, {0, 2, 5}, {10, 0, 0});
  auto ses = NWB::SpikeEventSeries::create("/ses", io);
  REQUIRE(ses->initialize(sesConfig, mockArrays[0], "ses") == Status::Success);

  IO::ArrayDataSetConfig tsConfig(IO::BaseDataType::F32, {0}, {10});
  auto ts = NWB::TimeSeries::create("/ts", io);
  REQUIRE(ts->initialize(tsConfig,
                         "m/s",
                         "description",
                         "comments",
                         1.0f,
                         -1.0f,
                         0.0f,
                         NWB::TimeSeries::ContinuityType::Continuous,
                         0.0,  // starting time
                         10.0f)
          == Status::Success);

  IO::ArrayDataSetConfig asConfig(IO::BaseDataType::V_STR, {0}, {10});
  auto as = NWB::AnnotationSeries::create("/as", io);
  REQUIRE(as->initialize("annotations", "comments", asConfig)
          == Status::Success);

  auto module = NWB::ProcessingModule::create("/module", io);
  REQUIRE(module->initialize("module") == Status::Success);

  NWB::Subject::SubjectSpec subjectSpec;  // deprecated alias of Subject::Spec
  subjectSpec.withSubjectId("subject");
  static_assert(std::is_same_v<NWB::Subject::SubjectSpec, NWB::Subject::Spec>,
                "SubjectSpec must be an alias of Subject::Spec");
  io->close();

  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readEs =
      NWB::RegisteredType::create<NWB::ElectricalSeries>("/es", readIO);
  // the comments of the deprecated method are taken from the first channel
  REQUIRE(readEs->readComments()->values().data[0]
          == mockArrays[0][0].getComments());
  auto readTs = NWB::RegisteredType::create<NWB::TimeSeries>("/ts", readIO);
  REQUIRE(readTs->readStartingTime()->exists());
  auto readDevice = NWB::RegisteredType::create<NWB::Device>(
      "/general/devices/" + groupName, readIO);
  REQUIRE(readDevice->readManufacturer()->values().data[0] == "unknown");
  readIO->close();
}

TEST_CASE("Deprecated methods and names of dataset types and column specs",
          "[spec]")
{
  std::string path = getTestFilePath("testSpecDeprecatedDatasets.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  IO::ArrayDataSetConfig floatConfig(IO::BaseDataType::F32, {0}, {10});
  IO::ArrayDataSetConfig indexConfig(IO::BaseDataType::U32, {0}, {10});

  SECTION("positional initialize methods forward to the specs")
  {
    auto data = NWB::VectorData::create("/vd", io);
    REQUIRE(data->initialize(floatConfig, "values") == Status::Success);
    REQUIRE(data->readDescription()->values().data[0] == "values");
    auto index = NWB::VectorIndex::create("/vd_index", io);
    REQUIRE(index->initialize(indexConfig, "index", "/vd") == Status::Success);
    auto ids = NWB::ElementIdentifiers::create("/ids", io);
    REQUIRE(ids->initialize(
                IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}))
            == Status::Success);
    auto timestamps = NWB::TimestampVectorData::create("/timestamps", io);
    REQUIRE(timestamps->initialize(floatConfig, "timestamps", 0.001f)
            == Status::Success);
    REQUIRE(timestamps->readResolution()->values().data[0]
            == Catch::Approx(0.001f));
    auto durations = NWB::DurationVectorData::create("/durations", io);
    REQUIRE(durations->initialize(floatConfig, "durations") == Status::Success);
  }

  SECTION("positional VectorIndex::initialize still throws for invalid data")
  {
    auto index = NWB::VectorIndex::create("/bad_index", io);
    REQUIRE_THROWS_AS(index->initialize(IO::ArrayDataSetConfig(
                                            IO::BaseDataType::I32, {0}, {10}),
                                        "index",
                                        "/vd"),
                      std::invalid_argument);
  }

  SECTION("positional initialize of the table types forwards to the specs")
  {
    auto table = NWB::DynamicTable::create("/dt", io);
    REQUIRE(table->initialize("a table") == Status::Success);
    REQUIRE(table->readDescription()->values().data[0] == "a table");

    auto intervals = NWB::TimeIntervals::create("/intervals_table", io);
    REQUIRE(intervals->initialize("epochs") == Status::Success);
    REQUIRE(io->objectExists("/intervals_table/start_time"));

    auto events = NWB::EventsTable::create("/events_table", io);
    REQUIRE(events->initialize("events", "a source") == Status::Success);
    REQUIRE(events->readSourceDescription()->values().data[0] == "a source");

    auto target = NWB::VectorData::create("/dt/codes", io);
    REQUIRE(target->initialize(NWB::VectorData::Spec()
                                   .withData(IO::ArrayDataSetConfig(
                                       IO::BaseDataType::I32, {0}, {10}))
                                   .withDescription("codes"))
            == Status::Success);
    auto meanings = NWB::MeaningsTable::create("/dt/codes_meanings", io);
    REQUIRE(meanings->initialize(*target, IO::BaseDataType::I32)
            == Status::Success);
    REQUIRE(io->objectExists("/dt/codes_meanings/value"));
  }

  SECTION("positional initialize of the table types throws for invalid columns")
  {
    std::vector<NWB::DynamicTable::ColumnSpecPtr> noId = {
        NWB::ColumnSpec<NWB::VectorData>::create("col",
                                                 NWB::VectorData::Spec()
                                                     .withData(floatConfig)
                                                     .withDescription("col"))};
    REQUIRE_THROWS_AS(
        NWB::DynamicTable::create("/bad_dt", io)->initialize("t", noId),
        std::invalid_argument);
    REQUIRE_THROWS_AS(
        NWB::TimeIntervals::create("/bad_ti", io)->initialize("t", noId),
        std::invalid_argument);
    REQUIRE_THROWS_AS(NWB::EventsTable::create("/bad_et", io)
                          ->initialize("t", std::nullopt, noId),
                      std::invalid_argument);
    REQUIRE_FALSE(io->objectExists("/bad_dt"));
    REQUIRE_FALSE(io->objectExists("/bad_ti"));
    REQUIRE_FALSE(io->objectExists("/bad_et"));
  }

  SECTION("old column spec names are aliases of the new ones")
  {
    static_assert(std::is_same_v<NWB::VectorData::DataSpec,
                                 NWB::ColumnSpec<NWB::VectorData>>,
                  "VectorData::DataSpec must be ColumnSpec<VectorData>");
    static_assert(std::is_same_v<NWB::DynamicTable::DataSpecPtr,
                                 NWB::DynamicTable::ColumnSpecPtr>,
                  "DataSpecPtr must be ColumnSpecPtr");
    static_assert(std::is_same_v<NWB::Data::DataSpecBase, NWB::ColumnSpecBase>,
                  "Data::DataSpecBase must be ColumnSpecBase");
    // The constructors of the old DataSpec structs are kept
    NWB::VectorData::DataSpec constructed("col", floatConfig, "a column");
    REQUIRE(constructed.name == "col");
    REQUIRE(constructed.getSpec().description == "a column");
    NWB::VectorIndex::DataSpec indexSpec(
        "col_index", indexConfig, "index", "/table/col");
    REQUIRE(indexSpec.getSpec().targetPath == "/table/col");
    NWB::ElementIdentifiers::DataSpec idSpec("id", floatConfig);
    REQUIRE(idSpec.getDataConfig() != nullptr);
    NWB::TimestampVectorData::DataSpec timestampSpec(
        "timestamp", floatConfig, "times", 0.5f);
    REQUIRE(timestampSpec.getSpec().resolution.value() == Catch::Approx(0.5f));
    NWB::DurationVectorData::DataSpec durationSpec(
        "duration", floatConfig, "durations");
    REQUIRE_FALSE(durationSpec.getSpec().resolution.has_value());

    auto column =
        NWB::VectorData::createDataSpec("col", floatConfig, "a column");
    REQUIRE(column->name == "col");
    REQUIRE(column->getSpec().description == "a column");
    auto timestampColumn = NWB::TimestampVectorData::createDataSpec(
        "timestamp", floatConfig, "times", 0.5f);
    REQUIRE(timestampColumn->getSpec().resolution.value()
            == Catch::Approx(0.5f));
    REQUIRE(NWB::ElementIdentifiers::createDataSpec("id", floatConfig)->name
            == "id");
    REQUIRE(NWB::DynamicTable::createDefaultDataSpecs(10).size() == 1);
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

TEST_CASE("Specs of dataset types and column specs", "[spec]")
{
  std::string path = getTestFilePath("testSpecDatasets.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  IO::ArrayDataSetConfig floatConfig(IO::BaseDataType::F32, {0}, {10});

  SECTION("validation of the dataset specs")
  {
    REQUIRE(NWB::Data::Spec().validate() == Status::Failure);  // no data
    REQUIRE(NWB::VectorData::Spec().withData(floatConfig).validate()
            == Status::Success);
    // VectorIndex requires a target and 1D unsigned integer data
    auto index =
        NWB::VectorIndex::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::U32, {0}, {10}))
            .withDescription("index");
    REQUIRE(index.validate() == Status::Failure);
    REQUIRE(index.withTargetPath("/target").validate() == Status::Success);
    // Chained setters of the derived specs return the derived spec
    static_assert(std::is_same_v<decltype(NWB::TimestampVectorData::Spec()
                                              .withData(floatConfig)
                                              .withDescription("t")),
                                 NWB::TimestampVectorData::Spec&>,
                  "inherited setters must return the derived spec");
  }

  SECTION("initialize from a spec writes the attributes")
  {
    auto timestamps = NWB::TimestampVectorData::create("/timestamps", io);
    REQUIRE(timestamps->initialize(NWB::TimestampVectorData::Spec()
                                       .withData(floatConfig)
                                       .withDescription("times")
                                       .withResolution(0.25f))
            == Status::Success);
    REQUIRE(timestamps->readDescription()->values().data[0] == "times");
    REQUIRE(timestamps->readUnit()->values().data[0] == "seconds");
    REQUIRE(timestamps->readResolution()->values().data[0]
            == Catch::Approx(0.25f));
  }

  SECTION("invalid specs write nothing")
  {
    auto data = NWB::VectorData::create("/no_data", io);
    REQUIRE(data->initialize(NWB::VectorData::Spec().withDescription("x"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/no_data"));

    // Link targets without the attributes required by the type
    io->createArrayDataSet(floatConfig, "/plain");
    auto linkedData = NWB::Data::create("/linked_data", io);
    REQUIRE(linkedData->initialize(NWB::Data::Spec().withData(
                IO::LinkArrayDataSetConfig("/plain")))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/linked_data"));
    auto plainData = NWB::Data::create("/plain_data", io);
    REQUIRE(plainData->initialize(NWB::Data::Spec().withData(floatConfig))
            == Status::Success);
    auto linkedVector = NWB::VectorData::create("/linked_vector", io);
    REQUIRE(linkedVector->initialize(
                NWB::VectorData::Spec()
                    .withData(IO::LinkArrayDataSetConfig("/plain_data"))
                    .withDescription("x"))
            == Status::Failure);  // no description
    REQUIRE_FALSE(io->objectExists("/linked_vector"));

    // Index targets that do not exist or are not datasets
    IO::ArrayDataSetConfig indexConfig(IO::BaseDataType::U32, {0}, {10});
    auto index = NWB::VectorIndex::create("/index", io);
    REQUIRE(index->initialize(NWB::VectorIndex::Spec()
                                  .withData(indexConfig)
                                  .withDescription("index")
                                  .withTargetPath("/missing"))
            == Status::Failure);
    io->createGroup("/group");
    REQUIRE(index->initialize(NWB::VectorIndex::Spec()
                                  .withData(indexConfig)
                                  .withDescription("index")
                                  .withTargetPath("/group"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/index"));
  }

  SECTION("linked timestamps")
  {
    auto timestamps = NWB::TimestampVectorData::create("/timestamps", io);
    REQUIRE(timestamps->initialize(NWB::TimestampVectorData::Spec()
                                       .withData(floatConfig)
                                       .withDescription("times"))
            == Status::Success);
    // Linked data keeps the attributes of its target
    auto linked = NWB::TimestampVectorData::create("/linked_timestamps", io);
    REQUIRE(linked->initialize(
                NWB::TimestampVectorData::Spec()
                    .withData(IO::LinkArrayDataSetConfig("/timestamps"))
                    .withDescription("times")
                    .withResolution(0.1f))
            == Status::Failure);  // the resolution cannot be set
    REQUIRE_FALSE(io->objectExists("/linked_timestamps"));
    REQUIRE(linked->initialize(
                NWB::TimestampVectorData::Spec()
                    .withData(IO::LinkArrayDataSetConfig("/timestamps"))
                    .withDescription("times"))
            == Status::Success);
    REQUIRE(io->isLink("/linked_timestamps"));
  }

  SECTION("column specs")
  {
    auto column = NWB::ColumnSpec<NWB::VectorData>::create(
        "col",
        NWB::VectorData::Spec().withData(floatConfig).withDescription("col"));
    REQUIRE(column->validate() == Status::Success);
    REQUIRE(column->getDataConfig()->getType() == IO::BaseDataType::F32);
    // Columns need a name and an ArrayDataSetConfig (no links)
    REQUIRE(NWB::ColumnSpec<NWB::VectorData>::create(
                "", NWB::VectorData::Spec().withData(floatConfig))
                ->validate()
            == Status::Failure);
    auto linkColumn = NWB::ColumnSpec<NWB::VectorData>::create(
        "link",
        NWB::VectorData::Spec().withData(
            IO::LinkArrayDataSetConfig("/some/data")));
    REQUIRE(linkColumn->getDataConfig() == nullptr);
    REQUIRE(linkColumn->validate() == Status::Failure);
  }

  SECTION("invalid column specs write nothing")
  {
    auto table = NWB::DynamicTable::create("/table", io);
    auto specs = NWB::DynamicTable::createDefaultColumnSpecs();
    specs.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
        "col", NWB::VectorData::Spec().withDescription("no data")));
    REQUIRE(table->validateColumnSpecs(specs) == Status::Failure);
    REQUIRE(table->initialize(
                NWB::DynamicTable::Spec().withDescription("table").withColumns(
                    specs))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/table"));

    // addColumn checks the spec before anything is written
    REQUIRE(
        table->initialize(NWB::DynamicTable::Spec().withDescription("table"))
        == Status::Success);
    REQUIRE(table->addColumn(specs.back()) == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/table/col"));
  }
  io->close();
}

TEST_CASE("Specs of table types", "[spec]")
{
  std::string path = getTestFilePath("testSpecTables.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("default columns and attributes")
  {
    auto intervals = NWB::TimeIntervals::create("/epochs", io);
    REQUIRE(intervals->initialize(
                NWB::TimeIntervals::Spec().withDescription("epochs"))
            == Status::Success);
    REQUIRE(io->objectExists("/epochs/start_time"));

    auto events = NWB::EventsTable::create("/events_table", io);
    REQUIRE(events->initialize(NWB::EventsTable::Spec()
                                   .withDescription("events")
                                   .withSourceDescription("a source"))
            == Status::Success);
    REQUIRE(io->objectExists("/events_table/timestamp"));
    REQUIRE(io->attributeExists("/events_table/source_description"));

    REQUIRE(NWB::ElectrodesTable::Spec().description
            == "metadata about extracellular electrodes");
  }

  SECTION("MeaningsTable spec")
  {
    REQUIRE(NWB::MeaningsTable::Spec()
                .withValueType(IO::BaseDataType::I32)
                .validate()
            == Status::Failure);  // no target
    REQUIRE(NWB::MeaningsTable::Spec().withTargetPath("/codes").validate()
            == Status::Failure);  // no value type and no columns
    REQUIRE(NWB::MeaningsTable::Spec()
                .withTargetPath("/codes")
                .withValueType(IO::BaseDataType::I32)
                .validate()
            == Status::Success);

    auto target = NWB::VectorData::create("/codes", io);
    REQUIRE(target->initialize(NWB::VectorData::Spec()
                                   .withData(IO::ArrayDataSetConfig(
                                       IO::BaseDataType::I32, {0}, {10}))
                                   .withDescription("codes"))
            == Status::Success);
    auto meanings = NWB::MeaningsTable::create("/codes_meanings", io);
    REQUIRE(
        meanings->initialize(
            NWB::MeaningsTable::Spec().withTargetPath("/codes").withValueType(
                IO::BaseDataType::I32))
        == Status::Success);
    REQUIRE(io->objectExists("/codes_meanings/value"));
    REQUIRE(io->attributeExists("/codes_meanings/target"));
  }

  SECTION("invalid specs write nothing")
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
    REQUIRE(NWB::EventsTable::create("/events/bad", io)
                ->initialize(NWB::EventsTable::Spec().withColumns(noId))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/events"));
    REQUIRE(NWB::MeaningsTable::create("/bad_meanings", io)
                ->initialize(NWB::MeaningsTable::Spec())
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/bad_meanings"));
    // The target of a MeaningsTable must be an existing dataset
    io->createGroup("/a_group");
    for (const std::string target : {"/missing", "/a_group"}) {
      REQUIRE(NWB::MeaningsTable::create("/bad_meanings", io)
                  ->initialize(NWB::MeaningsTable::Spec()
                                   .withTargetPath(target)
                                   .withValueType(IO::BaseDataType::I32))
              == Status::Failure);
      REQUIRE_FALSE(io->objectExists("/bad_meanings"));
    }

    // Columns that reference objects which do not exist and are not earlier
    // columns of the table
    auto columns = NWB::DynamicTable::createDefaultColumnSpecs();
    columns.push_back(NWB::ColumnSpec<NWB::VectorIndex>::create(
        "values_index",
        NWB::VectorIndex::Spec()
            .withData(IO::ArrayDataSetConfig(
                IO::BaseDataType::U32, SizeArray {0}, SizeArray {10}))
            .withDescription("index")
            .withTargetPath("/bad_table/values")));
    columns.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
        "values",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(
                IO::BaseDataType::F32, SizeArray {0}, SizeArray {10}))
            .withDescription("values")));
    REQUIRE(
        NWB::DynamicTable::create("/bad_table", io)
            ->initialize(
                NWB::DynamicTable::Spec().withDescription("table").withColumns(
                    columns))
        == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/bad_table"));
    // In the right order, the index refers to an earlier column
    std::swap(columns[1], columns[2]);
    REQUIRE(
        NWB::DynamicTable::create("/bad_table", io)
            ->initialize(
                NWB::DynamicTable::Spec().withDescription("table").withColumns(
                    columns))
        == Status::Success);
  }
  io->close();
}

TEST_CASE("TimeSeries::appendSamples", "[spec]")
{
  std::string path = getTestFilePath("testAppendSamples.h5");
  {
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();
    auto rate = NWB::TimeSeries::create("/rate", io);
    REQUIRE(rate->initialize(NWB::TimeSeries::Spec()
                                 .withData(IO::ArrayDataSetConfig(
                                     IO::BaseDataType::F32, {0, 2}, {10, 2}))
                                 .withUnit("volts")
                                 .withStartingTime(0.0)
                                 .withStartingTimeRate(10.0f))
            == Status::Success);
    auto stamped = NWB::TimeSeries::create("/stamped", io);
    REQUIRE(stamped->initialize(NWB::TimeSeries::Spec()
                                    .withData(IO::ArrayDataSetConfig(
                                        IO::BaseDataType::F32, {0}, {10}))
                                    .withUnit("volts"))
            == Status::Success);
    auto linked = NWB::TimeSeries::create("/linked", io);
    REQUIRE(linked->initialize(
                NWB::TimeSeries::Spec()
                    .withData(IO::LinkArrayDataSetConfig("/stamped/data"))
                    .withUnit("volts"))
            == Status::Success);

    std::vector<float> values = {1.0f, 2.0f, 3.0f, 4.0f};
    std::vector<double> timestamps = {0.0, 0.1};
    REQUIRE(rate->appendSamples(2, values.data()) == Status::Success);
    // The generic helper appends to any TimeSeries recording object
    REQUIRE(IO::appendTimeSeriesData(io->getRecordingObjects(),
                                     rate->getRecordingObjectIndex(),
                                     1,
                                     values.data())
            == Status::Success);
    Status nullStatus = IO::appendTimeSeriesData(nullptr, 0, 1, values.data());
    // cppcheck-suppress knownConditionTrueFalse
    REQUIRE(nullStatus == Status::Failure);
    // Timing mode mismatches fail instead of writing inconsistent data
    REQUIRE(rate->appendSamples(2, values.data(), timestamps.data())
            == Status::Failure);
    REQUIRE(rate->writeData({1, 2}, {2, 0}, values.data(), timestamps.data())
            == Status::Failure);  // no timestamps dataset
    REQUIRE(
        rate->writeData({1, 2}, {2, 0}, values.data(), nullptr, values.data())
        == Status::Failure);  // no control dataset
    REQUIRE(stamped->appendSamples(2, values.data()) == Status::Failure);
    REQUIRE(stamped->appendSamples(2, values.data(), timestamps.data())
            == Status::Success);
    // Writing to linked data is refused
    REQUIRE(linked->appendSamples(1, values.data(), timestamps.data())
            == Status::Failure);
    io->close();
  }

  // Append after reopening the file. The position of the data starts at 0,
  // i.e., set it to the end of the data to continue after it
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open(IO::FileMode::ReadWrite);
  auto rate = NWB::RegisteredType::create<NWB::TimeSeries>("/rate", io);
  REQUIRE(rate->recordData()->getPosition()[0] == 0);
  REQUIRE(rate->recordData()->setPosition(rate->recordData()->getShape()[0])
          == Status::Success);
  std::vector<float> values = {5.0f, 6.0f};
  REQUIRE(rate->appendSamples(1, values.data()) == Status::Success);
  // The timing mode is determined from the file after reopening
  auto stamped = NWB::RegisteredType::create<NWB::TimeSeries>("/stamped", io);
  REQUIRE(stamped->recordData()->setPosition(2) == Status::Success);
  std::vector<double> timestamps = {0.2};
  REQUIRE(stamped->appendSamples(1, values.data()) == Status::Failure);
  REQUIRE(stamped->appendSamples(1, values.data(), timestamps.data())
          == Status::Success);
  // Linked data is also detected after reopening the file
  REQUIRE(io->isLink("/linked/data"));
  REQUIRE_FALSE(io->isLink("/stamped/data"));
  auto linked = NWB::RegisteredType::create<NWB::TimeSeries>("/linked", io);
  REQUIRE(linked->appendSamples(1, values.data(), timestamps.data())
          == Status::Failure);
  io->close();

  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readRate = NWB::RegisteredType::create<NWB::TimeSeries>("/rate", readIO);
  auto data = readRate->readData<float>()->values();
  REQUIRE(data.shape == SizeArray {4, 2});
  REQUIRE(
      data.data
      == std::vector<float> {1.0f, 2.0f, 3.0f, 4.0f, 1.0f, 2.0f, 5.0f, 6.0f});
  auto readStamped =
      NWB::RegisteredType::create<NWB::TimeSeries>("/stamped", readIO);
  REQUIRE(readStamped->readData<float>()->values().shape == SizeArray {3});
  REQUIRE(readStamped->readTimestamps()->values().data
          == std::vector<double> {0.0, 0.1, 0.2});
  readIO->close();
}

TEST_CASE("appendSamples writes at the position of the data", "[spec]")
{
  std::string path = getTestFilePath("testAppendSamplesPosition.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  // The data is created with an initial extent of 4 samples
  auto ts = NWB::TimeSeries::create("/ts", io);
  REQUIRE(ts->initialize(NWB::TimeSeries::Spec()
                             .withData(IO::ArrayDataSetConfig(
                                 IO::BaseDataType::F32, {4}, {10}))
                             .withUnit("volts"))
          == Status::Success);
  std::vector<float> values = {1.0f, 2.0f, 3.0f};
  std::vector<double> timestamps = {0.0, 0.1, 0.2};

  // Writing starts at the first sample, not after the initial extent
  REQUIRE(ts->appendSamples(2, values.data(), timestamps.data())
          == Status::Success);
  REQUIRE(ts->recordData()->getPosition()[0] == 2);
  // The position can be set, e.g., to skip a sample
  REQUIRE(ts->recordData()->setPosition(3) == Status::Success);
  REQUIRE(ts->appendSamples(1, values.data() + 2, timestamps.data() + 2)
          == Status::Success);
  REQUIRE(ts->recordData()->getPosition()[0] == 4);
  io->close();

  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readTs = NWB::RegisteredType::create<NWB::TimeSeries>("/ts", readIO);
  // The skipped sample keeps the fill value
  REQUIRE(readTs->readData<float>()->values().data
          == std::vector<float> {1.0f, 2.0f, 0.0f, 3.0f});
  REQUIRE(readTs->readTimestamps()->values().data
          == std::vector<double> {0.0, 0.1, 0.0, 0.2});
  readIO->close();
}

TEST_CASE("appendSamples keeps the writers of a series consistent", "[spec]")
{
  std::string path = getTestFilePath("testAppendSamplesWriters.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec().withIdentifier("test"))
          == Status::Success);
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(2, 1);
  REQUIRE(nwbfile->createElectrodesTable(mockArrays) != nullptr);

  SECTION("ElectricalSeries")
  {
    auto es = NWB::ElectricalSeries::create("/es", io);
    REQUIRE(es->initialize(NWB::ElectricalSeries::Spec()
                               .withData(IO::ArrayDataSetConfig(
                                   IO::BaseDataType::F32, {0, 2}, {10, 2}))
                               .withChannelVector(mockArrays[0]))
            == Status::Success);
    std::vector<float> values = {1.0f, 2.0f, 3.0f, 4.0f};
    std::vector<double> timestamps = {0.0, 0.1};
    REQUIRE(es->appendSamples(2, values.data(), timestamps.data())
            == Status::Success);
    // writeAllChannels continues after the appended samples
    REQUIRE(es->writeAllChannels(1, values.data(), timestamps.data())
            == Status::Success);
    REQUIRE(es->readData<float>()->values().shape == SizeArray {3, 2});
    // appendSamples fails if the channels are at different offsets
    REQUIRE(es->writeChannel(0, 1, values.data(), timestamps.data())
            == Status::Success);
    REQUIRE(es->appendSamples(1, values.data(), timestamps.data())
            == Status::Failure);
  }

  SECTION("SpikeEventSeries")
  {
    auto ses = NWB::SpikeEventSeries::create("/ses", io);
    REQUIRE(
        ses->initialize(NWB::SpikeEventSeries::Spec()
                            .withData(IO::ArrayDataSetConfig(
                                IO::BaseDataType::F32, {0, 2, 5}, {10, 2, 5}))
                            .withChannelVector(mockArrays[0]))
        == Status::Success);
    std::vector<float> waveform(10, 1.0f);
    std::vector<double> timestamps = {0.0};
    REQUIRE(ses->appendSamples(1, waveform.data(), timestamps.data())
            == Status::Success);
    // writeSpike continues after the appended event
    REQUIRE(ses->writeSpike(5, 2, waveform.data(), timestamps.data())
            == Status::Success);
    REQUIRE(ses->readData<float>()->values().shape == SizeArray {2, 2, 5});
  }

  SECTION("AnnotationSeries")
  {
    IO::ArrayDataSetConfig strConfig(IO::BaseDataType::V_STR, {0}, {10});
    auto stamped = NWB::AnnotationSeries::create("/stamped", io);
    REQUIRE(
        stamped->initialize(NWB::AnnotationSeries::Spec().withData(strConfig))
        == Status::Success);
    std::vector<std::string> annotations = {"a", "b"};
    std::vector<double> timestamps = {0.0, 1.0};
    // String data cannot be appended via appendSamples, and nothing is written
    REQUIRE(stamped->appendSamples(2, annotations.data(), timestamps.data())
            == Status::Failure);
    REQUIRE(stamped->readTimestamps()->values().data.empty());
    // writeAnnotation respects the timing mode of the series
    REQUIRE(stamped->writeAnnotation(2, annotations, nullptr)
            == Status::Failure);
    REQUIRE(stamped->writeAnnotation(2, annotations, timestamps.data())
            == Status::Success);

    auto rate = NWB::AnnotationSeries::create("/rate", io);
    REQUIRE(rate->initialize(NWB::AnnotationSeries::Spec()
                                 .withData(strConfig)
                                 .withStartingTime(0.0)
                                 .withStartingTimeRate(1.0f))
            == Status::Success);
    REQUIRE(rate->writeAnnotation(2, annotations, timestamps.data())
            == Status::Failure);
    REQUIRE(rate->writeAnnotation(2, annotations, nullptr) == Status::Success);
    REQUIRE(rate->readData<std::string>()->values().data == annotations);
  }
  io->close();
}

TEST_CASE("Failed checks in initialize do not write anything", "[spec]")
{
  std::string path = getTestFilePath("testSpecNoPartialObjects.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("invalid spec")
  {
    auto group = NWB::ElectrodeGroup::create("/group", io);
    REQUIRE(group->initialize(NWB::ElectrodeGroup::Spec()) == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/group"));
  }

  SECTION("invalid column specs of a table")
  {
    std::vector<NWB::DynamicTable::ColumnSpecPtr> columns = {
        NWB::ColumnSpec<NWB::VectorData>::create(
            "values",
            NWB::VectorData::Spec()
                .withData(
                    IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
                .withDescription("no id column"))};
    auto table = NWB::DynamicTable::create("/table", io);
    REQUIRE(
        table->initialize(
            NWB::DynamicTable::Spec().withDescription("d").withColumns(columns))
        == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/table"));
  }

  SECTION("missing electrodes table")
  {
    auto es = NWB::ElectricalSeries::create("/es", io);
    REQUIRE(
        es->initialize(NWB::ElectricalSeries::Spec()
                           .withData(IO::ArrayDataSetConfig(
                               IO::BaseDataType::F32, {0, 2}, {10, 2}))
                           .withChannelVector(getMockChannelArrays(2, 1)[0]))
        == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/es"));
  }

  SECTION("link target of another file")
  {
    // A device at the same path in this file must not be used as the target
    auto device = NWB::Device::create("/device", io);
    REQUIRE(device->initialize(NWB::Device::Spec()) == Status::Success);
    std::shared_ptr<IO::BaseIO> otherIO =
        createIO("HDF5", getTestFilePath("testSpecOtherFile.h5"));
    otherIO->open();
    auto otherDevice = NWB::Device::create("/device", otherIO);
    REQUIRE(otherDevice->initialize(NWB::Device::Spec()) == Status::Success);
    auto group = NWB::ElectrodeGroup::create("/group", io);
    REQUIRE(group->initialize(NWB::ElectrodeGroup::Spec()
                                  .withDescription("a group")
                                  .withLocation("CA1")
                                  .withDevice(otherDevice))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/group"));
    otherIO->close();
  }

  SECTION("fixed values of an AnnotationSeries that are NaN")
  {
    NWB::AnnotationSeries::Spec spec;
    spec.withData(IO::ArrayDataSetConfig(IO::BaseDataType::V_STR, {0}, {10}));
    REQUIRE(spec.validate() == Status::Success);
    spec.conversion = std::numeric_limits<float>::quiet_NaN();
    REQUIRE(spec.validate() == Status::Failure);
  }

  SECTION("link target that is not in the file")
  {
    // The device object exists but has not been initialized in the file
    auto device = NWB::Device::create("/device", io);
    auto group = NWB::ElectrodeGroup::create("/group", io);
    REQUIRE(group->initialize(NWB::ElectrodeGroup::Spec()
                                  .withDescription("a group")
                                  .withLocation("CA1")
                                  .withDevice(device))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/group"));
  }

  SECTION("linked data with a missing target")
  {
    auto series = NWB::TimeSeries::create("/series", io);
    REQUIRE(series->initialize(
                NWB::TimeSeries::Spec()
                    .withData(IO::LinkArrayDataSetConfig("/missing/data"))
                    .withUnit("volts"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/series"));
  }
  io->close();
}

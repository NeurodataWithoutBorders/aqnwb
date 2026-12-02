#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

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
#include "nwb/file/ElectrodeGroup.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "nwb/file/Subject.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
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
}  // namespace

TEST_CASE("RegisteredTypeSpec base class", "[spec]")
{
  SECTION("DataSpecs are RegisteredTypeSpecs")
  {
    auto dataSpec = NWB::VectorData::createDataSpec(
        "col",
        IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}),
        "a column");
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
    auto columnSpec =
        NWB::VectorData::createDataSpec("col", hdf5Config, "a column");
    REQUIRE(dynamic_cast<const IO::HDF5::HDF5ArrayDataSetConfig*>(
                &columnSpec->getDataConfig())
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
    // Column specs refuse it before anything is written
    REQUIRE_THROWS_AS(
        NWB::VectorData::createDataSpec("col", incomplete, "a column"),
        std::invalid_argument);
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

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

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
  REQUIRE(nwbfile->initialize("test") == Status::Success);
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

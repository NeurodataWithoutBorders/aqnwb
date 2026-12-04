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

TEST_CASE("Validation through a base spec reference uses the derived checks",
          "[spec]")
{
  NWB::ElectricalSeries::Spec esSpec;
  esSpec.withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}));
  const NWB::TimeSeries::Spec& tsRef = esSpec;
  REQUIRE(tsRef.validate() == Status::Failure);  // missing channels
}

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/base/NWBContainer.hpp"
#include "nwb/base/TimeSeries.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/ecephys/ElectricalSeries.hpp"
#include "nwb/epoch/TimeIntervals.hpp"
#include "nwb/event/TimestampVectorData.hpp"
#include "nwb/hdmf/table/ColumnSpec.hpp"
#include "nwb/hdmf/table/DynamicTable.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "testUtils.hpp"

using namespace AQNWB;
using namespace AQNWB::NWB;

// Example types of a hypothetical extension namespace, used in the developer
// docs on how to define the Spec and initialize method of a RegisteredType

// [example_spec_class]
class MyContainer : public AQNWB::NWB::NWBContainer
{
public:
  REGISTER_SUBCLASS(MyContainer, NWBContainer, "ndx-example")

  struct Spec : public NWBContainer::Spec
  {
    /// @brief Location of the object. Required.
    DEFINE_SPEC_FIELD(Spec, std::string, location, withLocation, "")

    /// @brief Optional comment.
    DEFINE_SPEC_FIELD(
        Spec, std::optional<std::string>, comment, withComment, std::nullopt)

    /// @brief Link to the device used. Required.
    DEFINE_SPEC_FIELD(
        Spec, std::shared_ptr<Device>, device, withDevice, nullptr)

    Status validate() const override
    {
      Status status = NWBContainer::Spec::validate();
      if (location.empty() || device == nullptr) {
        status = Status::Failure;
      }
      return status;
    }
  };

  Status initialize(const Spec& spec)
  {
    auto ioPtr = getIO();
    if (!ioPtr) {
      return Status::Failure;
    }
    // Checks that need the file come before anything is written
    if (checkLinkTarget(spec.device, "device") != Status::Success) {
      return Status::Failure;
    }
    // Initializing the parent also validates the spec before write
    Status status = NWBContainer::initialize(spec);
    if (status != Status::Success) {
      return Status::Failure;
    }
    // Create the custom data elements not created by the parent
    status =
        status && ioPtr->createAttribute(spec.location, m_path, "location");
    if (spec.comment.has_value()) {
      status = status
          && ioPtr->createAttribute(spec.comment.value(), m_path, "comment");
    }
    status = status
        && ioPtr->createLink(AQNWB::mergePaths("/" + m_path, "device"),
                             AQNWB::mergePaths("/", spec.device->getPath()));
    return status;
  }
};
// [example_spec_class]

REGISTER_SUBCLASS_IMPL(MyContainer)

// [example_spec_derived]
class MySeries : public AQNWB::NWB::TimeSeries
{
public:
  REGISTER_SUBCLASS(MySeries, TimeSeries, "ndx-example")

  struct Spec : public TimeSeries::Spec
  {
    /// @brief Gain of the amplifier. Optional.
    DEFINE_SPEC_FIELD(Spec, std::optional<float>, gain, withGain, std::nullopt)

    // Re-expose the inherited setters, so that they return MySeries::Spec
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, data, withData)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, unit, withUnit)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, description, withDescription)
  };

  Status initialize(const Spec& spec)
  {
    Status status = TimeSeries::initialize(spec);
    if (status != Status::Success) {
      return Status::Failure;
    }
    if (spec.gain.has_value()) {
      status = status
          && getIO()->createAttribute(
              IO::BaseDataType::F32, &spec.gain.value(), m_path, "gain");
    }
    return status;
  }
};
// [example_spec_derived]

REGISTER_SUBCLASS_IMPL(MySeries)

TEST_CASE("RegisteredType Spec examples", "[spec]")
{
  std::string path = getTestFilePath("ExampleRegisteredTypeSpec.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto device = Device::create("/device", io);
  REQUIRE(device->initialize(Device::Spec().withDescription("a device"))
          == Status::Success);

  SECTION("create and initialize a type from a spec")
  {
    // [example_spec_usage]
    auto obj = MyContainer::create("/my_container", io);
    Status status = obj->initialize(
        MyContainer::Spec().withLocation("CA1").withDevice(device));
    // [example_spec_usage]
    REQUIRE(status == Status::Success);
    REQUIRE(io->attributeExists("/my_container/location"));
    REQUIRE_FALSE(io->attributeExists("/my_container/comment"));
    REQUIRE(io->objectExists("/my_container/device"));

    // An invalid spec writes nothing
    auto invalid = MyContainer::create("/invalid", io);
    REQUIRE(invalid->initialize(MyContainer::Spec().withLocation("CA1"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/invalid"));
  }

  SECTION("chain the setters of a derived spec")
  {
    IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0}, {100});
    auto spec = MySeries::Spec()
                    .withData(config)
                    .withUnit("volts")
                    .withDescription("amplified signal")
                    .withGain(2.0f);
    static_assert(std::is_same_v<decltype(spec), MySeries::Spec>,
                  "inherited setters return the derived spec");
    auto series = MySeries::create("/my_series", io);
    REQUIRE(series->initialize(spec) == Status::Success);
    REQUIRE(io->attributeExists("/my_series/gain"));
  }

  SECTION("initialize a TimeSeries")
  {
    auto timeSeries = TimeSeries::create("/time_series", io);
    // [example_spec_ts]
    IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0, 4}, {1024, 4});
    auto spec =
        TimeSeries::Spec().withData(config).withUnit("volts").withDescription(
            "Filtered LFP signal");
    Status status = timeSeries->initialize(spec);
    // [example_spec_ts]
    REQUIRE(status == Status::Success);
  }

  SECTION("initialize an ElectricalSeries")
  {
    auto nwbfile = NWBFile::create(io);
    REQUIRE(nwbfile->initialize(NWBFile::Spec()
                                    .withIdentifier(generateUuid())
                                    .withSessionDescription("example"))
            == Status::Success);
    std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(4, 1);
    REQUIRE(nwbfile->createElectrodesTable(mockArrays) != nullptr);
    Types::ChannelVector channels = mockArrays[0];
    auto electricalSeries = ElectricalSeries::create("/acquisition/es", io);
    // [example_spec_es]
    IO::ArrayDataSetConfig config(
        IO::BaseDataType::I16, {0, channels.size()}, {1024, channels.size()});
    auto spec = ElectricalSeries::Spec()
                    .withData(config)
                    .withChannelVector(channels)
                    .withDescription("Raw extracellular recording");
    Status status = electricalSeries->initialize(spec);
    // [example_spec_es]
    REQUIRE(status == Status::Success);
  }
  io->close();
}

TEST_CASE("Specs of dataset types, columns, and tables examples", "[spec]")
{
  std::string path = getTestFilePath("ExampleColumnSpecs.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("create a table from column specs")
  {
    // [example_column_spec]
    auto column = ColumnSpec<TimestampVectorData>::create(
        "timestamp",
        TimestampVectorData::Spec()
            .withData(IO::ArrayDataSetConfig(
                IO::BaseDataType::F32, SizeArray {0}, SizeArray {100}))
            .withDescription("time of each event")
            .withResolution(0.001f));
    // [example_column_spec]
    // [example_column_vd]
    auto location = ColumnSpec<VectorData>::create(
        "location",
        VectorData::Spec()
            .withData(
                IO::ArrayDataSetConfig(IO::BaseDataType::V_STR, {0}, {100}))
            .withDescription("the location of the electrode"));
    // [example_column_vd]
    REQUIRE(column->validate() == Status::Success);
    REQUIRE(location->validate() == Status::Success);

    // The default columns of the table (id) plus the new columns
    std::vector<ColumnSpecPtr> columns =
        DynamicTable::createDefaultColumnSpecs();
    columns.push_back(column);
    columns.push_back(location);
    auto table = DynamicTable::create("/table", io);
    REQUIRE(table->initialize(
                DynamicTable::Spec().withDescription("a table").withColumns(
                    columns))
            == Status::Success);
    REQUIRE(io->objectExists("/table/timestamp"));
    REQUIRE(io->attributeExists("/table/timestamp/resolution"));
    REQUIRE(io->objectExists("/table/location"));
  }

  SECTION("initialize a table with its default columns")
  {
    std::string tablePath = "/epochs";
    // [example_table_spec]
    auto table = TimeIntervals::create(tablePath, io);
    Status status = table->initialize(
        TimeIntervals::Spec().withDescription("experimental epochs"));
    // [example_table_spec]
    REQUIRE(status == Status::Success);
    REQUIRE(io->objectExists("/epochs/start_time"));
    REQUIRE(io->objectExists("/epochs/stop_time"));
  }
  io->close();
}

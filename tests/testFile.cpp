#include <catch2/catch_test_macros.hpp>

#include "Channel.hpp"
#include "Types.hpp"
#include "io/BaseIO.hpp"
#include "io/hdf5/HDF5IO.hpp"
#include "io/hdf5/HDF5RecordingData.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/file/ElectrodeGroup.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "nwb/hdmf/table/ElementIdentifiers.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("ElectrodesTable", "[ecephys]")
{
  SECTION("test ElectrodesTable is registered as a subclass of RegisteredType")
  {
    auto registry = AQNWB::NWB::RegisteredType::getRegistry();
    REQUIRE(registry.find("core::ElectrodesTable") != registry.end());
  }

  SECTION("test initialization and read")
  {
    std::string filename = getTestFilePath("electrodeTable.h5");
    std::shared_ptr<BaseIO> io = std::make_unique<IO::HDF5::HDF5IO>(filename);
    io->open();
    io->createGroup("/general");
    io->createGroup("/general/extracellular_ephys");
    io->createGroup("/general/extracellular_ephys/array0");

    std::vector<SizeType> channelIDs = {0, 1, 2};
    std::vector<Channel> channels = {
        Channel("ch0", "array0", 0, channelIDs[0], 0),
        Channel("ch1", "array0", 0, channelIDs[1], 1),
        Channel("ch2", "array0", 0, channelIDs[2], 2),
    };

    auto electrodeTable = NWB::ElectrodesTable::create(io);
    electrodeTable->initialize(NWB::ElectrodesTable::Spec());
    electrodeTable->addElectrodes(channels);
    electrodeTable
        ->finalize();  // Finalize the table so we can read the column names

    // Confirm that the column names are created correctly
    auto readColNames = electrodeTable->readColNames()->values().data;
    std::vector<std::string> expectedColNames = {
        "location", "group_name", "group"};
    REQUIRE(readColNames == expectedColNames);

    // Check if id datasets are created correctly
    SizeType numChannels = 3;
    std::shared_ptr<BaseRecordingData> id_data =
        io->getDataSet(NWB::ElectrodesTable::electrodesTablePath + "/id");
    std::shared_ptr<IO::HDF5::HDF5RecordingData> idDataset =
        std::dynamic_pointer_cast<IO::HDF5::HDF5RecordingData>(id_data);
    int* buffer = new int[numChannels];
    readH5DataBlock(idDataset->getDataSet(), BaseDataType::I32, buffer);
    std::vector<SizeType> read_channels(buffer, buffer + numChannels);
    delete[] buffer;
    REQUIRE(channelIDs == read_channels);

    // Test reading the location data
    auto readLocation = electrodeTable->readLocationColumn();
    REQUIRE(readLocation != nullptr);
    auto readLocationData = readLocation->readData();
    auto readLocationValues = readLocationData->values().data;
    REQUIRE(readLocationValues.size() == 3);
    std::vector<std::string> expectedLocations = {
        "unknown", "unknown", "unknown"};
    REQUIRE(readLocationValues == expectedLocations);

    // Test reading the groupName data
    auto readGroupName = electrodeTable->readGroupNameColumn();
    REQUIRE(readGroupName != nullptr);
    auto readGroupNameData = readGroupName->readData();
    auto readGroupNameValues = readGroupNameData->values().data;
    REQUIRE(readGroupNameValues.size() == 3);
    std::vector<std::string> expectedGroupNames = {
        "array0", "array0", "array0"};
    REQUIRE(readGroupNameValues == expectedGroupNames);

    // Test reading the id column
    std::shared_ptr<NWB::ElementIdentifiers> readId =
        electrodeTable->readIdColumn();
    REQUIRE(readId != nullptr);
    auto readIdData = readId->readData();
    auto readIdValues = readIdData->values().data;
    REQUIRE(readIdValues.size() == 3);
    std::vector<int> expectedIdValues = {0, 1, 2};
    REQUIRE(readIdValues == expectedIdValues);

    // Test reading columns via the generic readColumn method
    auto readGroupName2 = electrodeTable->readColumn<std::string>("group_name");
    REQUIRE(readGroupName2 != nullptr);
    auto readGroupNameData2 = readGroupName2->readData();
    auto readGroupNameValues2 = readGroupNameData2->values().data;
    REQUIRE(readGroupNameValues2.size() == 3);
    REQUIRE(readGroupNameValues2 == expectedGroupNames);

    // Test reading id column via the generic readColumn method as VectorData
    std::shared_ptr<NWB::VectorDataTyped<int>> readId2 =
        electrodeTable->readColumn<int>("id");
    REQUIRE(readId2 != nullptr);
    auto readIdData2 = readId2->readData();
    auto readIdValues2 = readIdData2->values().data;
    REQUIRE(readIdValues2.size() == 3);
    REQUIRE(readIdValues2 == expectedIdValues);
  }

  SECTION("test initialization with empty channels")
  {
    std::string filename = getTestFilePath("electrodeTableNoData.h5");
    std::shared_ptr<BaseIO> io = std::make_unique<IO::HDF5::HDF5IO>(filename);
    io->open();
    io->createGroup("/general");
    io->createGroup("/general/extracellular_ephys");
    auto electrodeTable = NWB::ElectrodesTable::create(io);
    electrodeTable->initialize(NWB::ElectrodesTable::Spec());
    electrodeTable->finalize();
    io->close();
  }

  SECTION("test ElectrodesTable validation")
  {
    std::string filename = getTestFilePath("electrodeTableValidation.h5");
    std::shared_ptr<BaseIO> io = std::make_unique<IO::HDF5::HDF5IO>(filename);
    io->open();

    auto electrodeTable = NWB::ElectrodesTable::create(io);

    // 1. Valid default specs have required VectorData string columns.
    std::vector<NWB::DynamicTable::ColumnSpecPtr> validSpecs =
        NWB::ElectrodesTable::createDefaultColumnSpecs();
    REQUIRE(electrodeTable->validateColumnSpecs(validSpecs) == Status::Success);

    // 2. Each required string column rejects the wrong column type, shape,
    // and dtype.
    auto wrongLocationSpecType = validSpecs;
    wrongLocationSpecType[1] = NWB::ColumnSpec<NWB::ElementIdentifiers>::create(
        "location",
        NWB::ElementIdentifiers::Spec().withData(
            IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10})));
    auto wrongLocationShape = validSpecs;
    wrongLocationShape[1] = NWB::ColumnSpec<NWB::VectorData>::create(
        "location",
        NWB::VectorData::Spec()
            .withData(
                IO::ArrayDataSetConfig(IO::BaseDataType::V_STR, {0, 1}, {1, 1}))
            .withDescription("location"));
    auto wrongLocationDataType = validSpecs;
    wrongLocationDataType[1] = NWB::ColumnSpec<NWB::VectorData>::create(
        "location",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}))
            .withDescription("location"));

    auto wrongGroupNameSpecType = validSpecs;
    wrongGroupNameSpecType[2] =
        NWB::ColumnSpec<NWB::ElementIdentifiers>::create(
            "group_name",
            NWB::ElementIdentifiers::Spec().withData(
                IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10})));
    auto wrongGroupNameShape = validSpecs;
    wrongGroupNameShape[2] = NWB::ColumnSpec<NWB::VectorData>::create(
        "group_name",
        NWB::VectorData::Spec()
            .withData(
                IO::ArrayDataSetConfig(IO::BaseDataType::V_STR, {0, 1}, {1, 1}))
            .withDescription("group_name"));
    auto wrongGroupNameDataType = validSpecs;
    wrongGroupNameDataType[2] = NWB::ColumnSpec<NWB::VectorData>::create(
        "group_name",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}))
            .withDescription("group_name"));

    REQUIRE(electrodeTable->validateColumnSpecs(wrongLocationSpecType)
            == Status::Failure);
    REQUIRE(electrodeTable->validateColumnSpecs(wrongLocationShape)
            == Status::Failure);
    REQUIRE(electrodeTable->validateColumnSpecs(wrongLocationDataType)
            == Status::Failure);
    REQUIRE(electrodeTable->validateColumnSpecs(wrongGroupNameSpecType)
            == Status::Failure);
    REQUIRE(electrodeTable->validateColumnSpecs(wrongGroupNameShape)
            == Status::Failure);
    REQUIRE(electrodeTable->validateColumnSpecs(wrongGroupNameDataType)
            == Status::Failure);

    // 3. The optional columns are checked only if they exist.
    auto float64X = validSpecs;
    float64X.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
        "x",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F64, {0}, {10}))
            .withDescription("x")));
    REQUIRE(electrodeTable->validateColumnSpecs(float64X) == Status::Success);
    auto wrongXDataType = validSpecs;
    wrongXDataType.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
        "x",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {10}))
            .withDescription("x")));
    auto wrongFilteringDataType = validSpecs;
    wrongFilteringDataType.push_back(NWB::ColumnSpec<NWB::VectorData>::create(
        "filtering",
        NWB::VectorData::Spec()
            .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {10}))
            .withDescription("filtering")));
    REQUIRE(electrodeTable->validateColumnSpecs(wrongXDataType)
            == Status::Failure);
    REQUIRE(electrodeTable->validateColumnSpecs(wrongFilteringDataType)
            == Status::Failure);

    REQUIRE(electrodeTable->initialize(NWB::ElectrodesTable::Spec()
                                           .withDescription("Test Table")
                                           .withColumns(wrongLocationSpecType))
            == Status::Failure);
    REQUIRE(electrodeTable->initialize(NWB::ElectrodesTable::Spec()
                                           .withDescription("Test Table")
                                           .withColumns(wrongLocationShape))
            == Status::Failure);
    REQUIRE(electrodeTable->initialize(NWB::ElectrodesTable::Spec()
                                           .withDescription("Test Table")
                                           .withColumns(wrongLocationDataType))
            == Status::Failure);
    REQUIRE(electrodeTable->initialize(NWB::ElectrodesTable::Spec()
                                           .withDescription("Test Table")
                                           .withColumns(wrongGroupNameSpecType))
            == Status::Failure);
    REQUIRE(electrodeTable->initialize(NWB::ElectrodesTable::Spec()
                                           .withDescription("Test Table")
                                           .withColumns(wrongGroupNameShape))
            == Status::Failure);
    REQUIRE(electrodeTable->initialize(NWB::ElectrodesTable::Spec()
                                           .withDescription("Test Table")
                                           .withColumns(wrongGroupNameDataType))
            == Status::Failure);

    io->close();
  }

  SECTION("test table creation with multiple arrays")
  {
    // TODO
  }
}

TEST_CASE("ElectrodeGroup::Spec", "[file]")
{
  std::string path = getTestFilePath("testElectrodeGroupSpec.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();

  SECTION("validation")
  {
    REQUIRE(NWB::ElectrodeGroup::Spec().withLocation("CA1").validate()
            == Status::Failure);  // missing device
  }

  SECTION("invalid specs write nothing")
  {
    auto group = NWB::ElectrodeGroup::create("/group", io);
    REQUIRE(group->initialize(NWB::ElectrodeGroup::Spec()) == Status::Failure);
    REQUIRE(group->initialize(NWB::ElectrodeGroup::Spec().withLocation("CA1"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/group"));
  }

  SECTION("a link target of another file writes nothing")
  {
    // A device at the same path in this file must not be used as the target
    auto device = NWB::Device::create("/device", io);
    REQUIRE(device->initialize(NWB::Device::Spec()) == Status::Success);
    std::shared_ptr<IO::BaseIO> otherIO =
        createIO("HDF5", getTestFilePath("testElectrodeGroupOtherFile.h5"));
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

  SECTION("a link target that is not in the file writes nothing")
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
  io->close();
}

// Disable deprecation warnings to test the deprecated positional initialize
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)
#endif

TEST_CASE("ElectrodeGroup deprecated positional initialize", "[file]")
{
  std::string path =
      getTestFilePath("testElectrodeGroupDeprecatedInitialize.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto device = NWB::Device::create("/device", io);
  REQUIRE(device->initialize(NWB::Device::Spec()) == Status::Success);
  auto elecGroup = NWB::ElectrodeGroup::create("/group", io);
  REQUIRE(elecGroup->initialize("description", "unknown", device)
          == Status::Success);
  io->close();
}

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

TEST_CASE("ElectrodesTable::Spec", "[ecephys]")
{
  REQUIRE(NWB::ElectrodesTable::Spec().description
          == "metadata about extracellular electrodes");
}

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/RecordingObjects.hpp"
#include "io/hdf5/HDF5RecordingData.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/base/NWBData.hpp"
#include "nwb/hdmf/base/Data.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("Data", "[base]")
{
  SECTION("test Data is registered as a subclass of RegisteredType")
  {
    auto registry = AQNWB::NWB::RegisteredType::getRegistry();
    // check that hdfm-common::Data is in the registry
    REQUIRE(registry.find("hdmf-common::Data") != registry.end());
  }

  SECTION("test Data write/read")
  {
    std::string path = getTestFilePath("testDataWR.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/data_basic";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::I32;
    std::vector<int> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    // create config for Data.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup Data object
    auto columnData = NWB::Data::create(dataPath, io);
    columnData->initialize(NWB::Data::Spec().withData(config));

    // Write data to file
    Status writeStatus = columnData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus == Status::Success);
    columnData->finalize();
    io->flush();

    // Read all fields using the standard read methods
    auto readDataUntyped = NWB::RegisteredType::create(dataPath, io);
    auto readData = std::dynamic_pointer_cast<NWB::Data>(readDataUntyped);
    REQUIRE(readData != nullptr);
    REQUIRE(readData->getTypeName() == "Data");
    REQUIRE(readData->getNamespace() == "hdmf-common");

    // Read the "namespace" attribute via the readNamespace field
    auto namespaceData = readData->readNamespace();
    std::string namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    auto neurodataTypeData = readData->readNeurodataType();
    std::string neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "Data");

    io->close();
  }

  SECTION("test record methods from DEFINE_DATASET_FIELD")
  {
    // Create a separate file for this test
    std::string recordPath = getTestFilePath("testDataRecord.h5");
    std::shared_ptr<BaseIO> recordIo = createIO("HDF5", recordPath);
    recordIo->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/data_record_test";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    BaseDataType dataType = BaseDataType::I32;

    // Create and initialize the dataset
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup Data object
    auto data = NWB::Data::create(dataPath, recordIo);
    data->initialize(NWB::Data::Spec().withData(config));

    // Test recordData method
    auto dataRecorder = data->recordData();
    REQUIRE(dataRecorder != nullptr);

    data->finalize();
    recordIo->close();
  }
}

TEST_CASE("DataTyped", "[base]")
{
  SECTION("typed data facades are not registered")
  {
    auto io = createIO("HDF5", getTestFilePath("testDataTypedFacade.h5"));
    const std::string dataPath = "/typed_data";

    auto dataTyped = NWB::DataTyped<int>::create(dataPath, io);
    REQUIRE(dataTyped != nullptr);
    REQUIRE(io->getRecordingObjects()->getRecordingObject(dataPath) == nullptr);

    auto nwbData = NWB::NWBData::create("/nwb_data", io);
    auto nwbDataTyped = NWB::NWBDataTyped<int>::fromNWBData(*nwbData);
    REQUIRE(nwbDataTyped != nullptr);
    REQUIRE(io->getRecordingObjects()->getRecordingObject("/nwb_data")
            == nwbData);
  }

  SECTION("test DataTyped<int> write/read")
  {
    std::string path = getTestFilePath("testDataTypedInt.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/data_int";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::I32;
    std::vector<int> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    // create config for Data.initialize
    IO::ArrayDataSetConfig config {dataType, dataShape, chunking};

    // setup Data object
    auto columnData = NWB::Data::create(dataPath, io);
    columnData->initialize(NWB::Data::Spec().withData(config));

    // Write data to file
    Status writeStatus = columnData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus == Status::Success);
    columnData->finalize();
    io->flush();

    // Test DataTyped<int> direct construction
    auto readDataTyped = NWB::DataTyped<int>::create(dataPath, io);
    REQUIRE(readDataTyped->getTypeName() == "Data");
    REQUIRE(readDataTyped->getNamespace() == "hdmf-common");

    // Read the data via the readData field
    auto dataData = readDataTyped->readData();
    auto dataBlockInt = dataData->values();
    REQUIRE(dataBlockInt.data == data);

    // Test fromData conversion
    auto baseData = NWB::Data::create(dataPath, io);
    auto convertedDataTyped = NWB::DataTyped<int>::fromData(baseData);
    REQUIRE(convertedDataTyped->getTypeName() == "Data");
    REQUIRE(convertedDataTyped->getNamespace() == "hdmf-common");
    auto convertedData = convertedDataTyped->readData();
    auto convertedBlockInt = convertedData->values();
    REQUIRE(convertedBlockInt.data == data);

    io->close();
  }

  SECTION("test DataTyped<double> write/read")
  {
    std::string path = getTestFilePath("testDataTypedDouble.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/data_double";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::F64;
    std::vector<double> data = {
        1.1, 2.2, 3.3, 4.4, 5.5, 6.6, 7.7, 8.8, 9.9, 10.1};

    // create config for Data.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup Data object
    auto columnData = NWB::Data::create(dataPath, io);
    columnData->initialize(NWB::Data::Spec().withData(config));

    // Write data to file
    Status writeStatus = columnData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus == Status::Success);
    columnData->finalize();
    io->flush();

    // Test DataTyped<double> direct construction
    auto readDataTyped = NWB::DataTyped<double>::create(dataPath, io);
    REQUIRE(readDataTyped->getTypeName() == "Data");
    REQUIRE(readDataTyped->getNamespace() == "hdmf-common");

    // Read the data via the readData field
    auto dataData = readDataTyped->readData();
    auto dataBlockDouble = dataData->values();
    REQUIRE(dataBlockDouble.data == data);

    // Test fromData conversion
    auto baseData = NWB::Data::create(dataPath, io);
    auto convertedDataTyped = NWB::DataTyped<double>::fromData(baseData);
    REQUIRE(convertedDataTyped->getTypeName() == "Data");
    REQUIRE(convertedDataTyped->getNamespace() == "hdmf-common");
    auto convertedData = convertedDataTyped->readData();
    auto convertedBlockDouble = convertedData->values();
    REQUIRE(convertedBlockDouble.data == data);

    io->close();
  }

  SECTION("test DataTyped<string> write/read")
  {
    std::string path = getTestFilePath("testDataTypedString.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/data_string";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::V_STR;
    std::vector<std::string> data = {"one",
                                     "two",
                                     "three",
                                     "four",
                                     "five",
                                     "six",
                                     "seven",
                                     "eight",
                                     "nine",
                                     "ten"};

    // create config for Data.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup Data object
    auto columnData = NWB::Data::create(dataPath, io);
    columnData->initialize(NWB::Data::Spec().withData(config));

    // Write data to file
    Status writeStatus = columnData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data);
    REQUIRE(writeStatus == Status::Success);
    columnData->finalize();
    io->flush();

    // Test DataTyped<string> direct construction
    auto readDataTyped = NWB::DataTyped<std::string>::create(dataPath, io);
    REQUIRE(readDataTyped->getTypeName() == "Data");
    REQUIRE(readDataTyped->getNamespace() == "hdmf-common");

    // Read the data via the readData field
    auto dataData = readDataTyped->readData();
    auto dataBlockString = dataData->values();
    REQUIRE(dataBlockString.data == data);

    // Test fromData conversion
    auto baseData = NWB::Data::create(dataPath, io);
    auto convertedDataTyped = NWB::DataTyped<std::string>::fromData(baseData);
    REQUIRE(convertedDataTyped->getTypeName() == "Data");
    REQUIRE(convertedDataTyped->getNamespace() == "hdmf-common");
    auto convertedData = convertedDataTyped->readData();
    auto convertedBlockString = convertedData->values();
    REQUIRE(convertedBlockString.data == data);

    io->close();
  }

  SECTION("test record methods from DEFINE_DATASET_FIELD for DataTyped")
  {
    // Create a separate file for this test
    std::string recordPath = getTestFilePath("testDataTypedRecord.h5");
    std::shared_ptr<BaseIO> recordIo = createIO("HDF5", recordPath);
    recordIo->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/data_typed_record_test";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    BaseDataType dataType = BaseDataType::I32;

    // Create and initialize the dataset
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup Data object
    auto columnData = NWB::Data::create(dataPath, recordIo);
    columnData->initialize(NWB::Data::Spec().withData(config));

    // setup DataTyped<int> object
    auto dataTyped = NWB::DataTyped<int>::create(dataPath, recordIo);

    // Test recordData method
    auto dataRecorder = dataTyped->recordData();
    REQUIRE(dataRecorder != nullptr);

    columnData->finalize();
    recordIo->close();
  }
}

TEST_CASE("Data::Spec", "[base]")
{
  std::string path = getTestFilePath("testDataSpec.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  IO::ArrayDataSetConfig floatConfig(IO::BaseDataType::F32, {0}, {10});

  SECTION("validation")
  {
    REQUIRE(NWB::Data::Spec().validate() == Status::Failure);  // no data
  }

  SECTION("a link target without the attributes of the type writes nothing")
  {
    io->createArrayDataSet(floatConfig, "/plain");
    auto linkedData = NWB::Data::create("/linked_data", io);
    REQUIRE(linkedData->initialize(NWB::Data::Spec().withData(
                IO::LinkArrayDataSetConfig("/plain")))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/linked_data"));
  }
  io->close();
}

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/RecordingObjects.hpp"
#include "io/hdf5/HDF5RecordingData.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("VectorData", "[base]")
{
  // [example_test_vectordata_registration_snippet]
  SECTION("test VectorData is registered as a subclass of RegisteredType")
  {
    auto registry = AQNWB::NWB::RegisteredType::getRegistry();
    // check that hdfm-common::VectorData is in the registry
    REQUIRE(registry.find("hdmf-common::VectorData") != registry.end());
  }
  // [example_test_vectordata_registration_snippet]

  SECTION("test VectorData write/read")
  {
    // Create a single file for all VectorData test sections
    std::string path = getTestFilePath("testVectorData.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata_basic";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::I32;
    std::vector<int> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    std::string description = "Test VectorData";

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, io);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // Write data to file
    Status writeStatus = columnVectorData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus == Status::Success);
    io->flush();

    // Read all fields using the standard read methods
    // [example_test_vectordata_create_snippet]
    auto readDataUntyped = NWB::RegisteredType::create(dataPath, io);
    auto readVectorData =
        std::dynamic_pointer_cast<NWB::VectorData>(readDataUntyped);
    REQUIRE(readVectorData != nullptr);
    // [example_test_vectordata_create_snippet]

    // [example_test_vectordata_read_snippet]
    // Read the "namespace" attribute via the readNamespace field
    auto namespaceData = readVectorData->readNamespace();
    std::string namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    auto neurodataTypeData = readVectorData->readNeurodataType();
    std::string neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "VectorData");

    // Read the "description" attribute via the readDescription field
    auto descriptionData = readVectorData->readDescription();
    std::string descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);
    // [example_test_vectordata_read_snippet]

    // close the I/O
    io->close();
  }

  SECTION("test VectorData.findOwnedTypes")
  {
    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::I32;
    std::vector<int> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    std::string description = "Test VectorData<int>";
    std::string path =
        getTestFilePath("testVectorDataFindOwnedRegisteredTypes.h5");

    // Create the HDF5 file to write to
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, io);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // Write data to file
    Status writeStatus = columnVectorData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus == Status::Success);
    io->flush();

    // Find all typed objects that are owned by this object
    auto types = columnVectorData->findOwnedTypes();
    REQUIRE(types.size() == 0);

    io->close();
  }

  SECTION("test record methods from DEFINE_DATASET_FIELD")
  {
    // Create a single file for all VectorData test sections
    std::string path = getTestFilePath("testVectorDataRecord.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata_record_test";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    BaseDataType dataType = BaseDataType::I32;
    std::string description = "Test VectorData record method";

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, io);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // Test recordData method
    auto dataRecorder = columnVectorData->recordData();
    REQUIRE(dataRecorder != nullptr);

    io->close();
  }
}  // TEST_CASE("VectorData", "[base]")

TEST_CASE("VectorDataTyped", "[base]")
{
  SECTION("typed vector data facades are not registered")
  {
    auto io = createIO("HDF5", getTestFilePath("testVectorDataTypedFacade.h5"));
    const std::string dataPath = "/typed_vector_data";

    auto vectorDataTyped = NWB::VectorDataTyped<int>::create(dataPath, io);
    REQUIRE(vectorDataTyped != nullptr);
    REQUIRE(io->getRecordingObjects()->getRecordingObject(dataPath) == nullptr);
  }

  SECTION("test VectorDataTyped with int")
  {
    std::string path = getTestFilePath("testVectorDataTyped_int.h5");
    auto io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata_int";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::I32;
    std::vector<int> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    std::string description = "Test VectorDataTyped with int";

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, io);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // Write data to file
    Status writeStatus = columnVectorData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus == Status::Success);
    io->flush();

    // Test using RegisteredType::create
    auto readDataUntyped = NWB::RegisteredType::create(dataPath, io);
    auto readVectorData =
        std::dynamic_pointer_cast<NWB::VectorData>(readDataUntyped);
    REQUIRE(readVectorData != nullptr);
    auto readVectorDataTyped = NWB::VectorDataTyped<int>::create(dataPath, io);
    REQUIRE(readVectorDataTyped != nullptr);

    // Read the "namespace" attribute via the readNamespace field
    auto namespaceData = readVectorDataTyped->readNamespace();
    std::string namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    auto neurodataTypeData = readVectorDataTyped->readNeurodataType();
    std::string neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "VectorData");

    // Read the "description" attribute via the readDescription field
    auto descriptionData = readVectorDataTyped->readDescription();
    std::string descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);

    // Read the data
    auto dataData = readVectorDataTyped->readData();
    auto dataBlockInt = dataData->values();
    REQUIRE(dataBlockInt.data == data);

    // Test fromVectorData conversion
    auto baseVectorData = NWB::VectorData::create(dataPath, io);
    auto convertedVectorDataTyped =
        NWB::VectorDataTyped<int>::fromVectorData(baseVectorData);
    REQUIRE(convertedVectorDataTyped != nullptr);
    REQUIRE(std::dynamic_pointer_cast<NWB::VectorDataTyped<int>>(
                convertedVectorDataTyped)
            != nullptr);

    // Read the "namespace" attribute via the readNamespace field
    namespaceData = convertedVectorDataTyped->readNamespace();
    namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    neurodataTypeData = convertedVectorDataTyped->readNeurodataType();
    neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "VectorData");

    // Read the "description" attribute via the readDescription field
    descriptionData = convertedVectorDataTyped->readDescription();
    descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);

    // Read the data
    auto convertedData = convertedVectorDataTyped->readData();
    auto convertedBlockInt = convertedData->values();
    REQUIRE(convertedBlockInt.data == data);

    io->close();
  }

  SECTION("test VectorDataTyped with double")
  {
    std::string path = getTestFilePath("testVectorDataTyped_double.h5");
    auto io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata_double";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::F64;
    std::vector<double> data = {
        1.1, 2.2, 3.3, 4.4, 5.5, 6.6, 7.7, 8.8, 9.9, 10.1};
    std::string description = "Test VectorDataTyped with double";

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, io);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // Write data to file
    Status writeStatus = columnVectorData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus == Status::Success);
    io->flush();

    // Test using RegisteredType::create
    auto readDataUntyped = NWB::RegisteredType::create(dataPath, io);
    auto readVectorData =
        std::dynamic_pointer_cast<NWB::VectorData>(readDataUntyped);
    REQUIRE(readVectorData != nullptr);
    auto readVectorDataTyped =
        NWB::VectorDataTyped<double>::create(dataPath, io);
    REQUIRE(readVectorDataTyped != nullptr);

    // Read the "namespace" attribute via the readNamespace field
    auto namespaceData = readVectorDataTyped->readNamespace();
    std::string namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    auto neurodataTypeData = readVectorDataTyped->readNeurodataType();
    std::string neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "VectorData");

    // Read the "description" attribute via the readDescription field
    auto descriptionData = readVectorDataTyped->readDescription();
    std::string descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);

    // Read the data
    auto dataData = readVectorDataTyped->readData();
    auto dataBlockDouble = dataData->values();
    REQUIRE(dataBlockDouble.data == data);

    // Test fromVectorData conversion
    auto baseVectorData = NWB::VectorData::create(dataPath, io);
    auto convertedVectorDataTyped =
        NWB::VectorDataTyped<double>::fromVectorData(baseVectorData);
    REQUIRE(convertedVectorDataTyped != nullptr);

    // Read the "namespace" attribute via the readNamespace field
    namespaceData = convertedVectorDataTyped->readNamespace();
    namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    neurodataTypeData = convertedVectorDataTyped->readNeurodataType();
    neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "VectorData");

    // Read the "description" attribute via the readDescription field
    descriptionData = convertedVectorDataTyped->readDescription();
    descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);

    // Read the data
    auto convertedData = convertedVectorDataTyped->readData();
    auto convertedBlockDouble = convertedData->values();
    REQUIRE(convertedBlockDouble.data == data);

    io->close();
  }

  SECTION("test VectorDataTyped with string")
  {
    std::string path = getTestFilePath("testVectorDataTyped_string.h5");
    auto io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata_string";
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
    std::string description = "Test VectorDataTyped with string";

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, io);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // Write data to file
    Status writeStatus = columnVectorData->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data);
    REQUIRE(writeStatus == Status::Success);
    io->flush();

    // Test using RegisteredType::create
    auto readDataUntyped = NWB::RegisteredType::create(dataPath, io);
    auto readVectorData =
        std::dynamic_pointer_cast<NWB::VectorData>(readDataUntyped);
    REQUIRE(readVectorData != nullptr);
    auto readVectorDataTyped =
        NWB::VectorDataTyped<std::string>::create(dataPath, io);
    REQUIRE(readVectorDataTyped != nullptr);

    // Read the "namespace" attribute via the readNamespace field
    auto namespaceData = readVectorDataTyped->readNamespace();
    std::string namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    auto neurodataTypeData = readVectorDataTyped->readNeurodataType();
    std::string neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "VectorData");

    // Read the "description" attribute via the readDescription field
    auto descriptionData = readVectorDataTyped->readDescription();
    std::string descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);

    // Read the data
    auto dataData = readVectorDataTyped->readData();
    auto dataBlockString = dataData->values();
    REQUIRE(dataBlockString.data == data);

    // Test fromVectorData conversion
    auto baseVectorData = NWB::VectorData::create(dataPath, io);
    auto convertedVectorDataTyped =
        NWB::VectorDataTyped<std::string>::fromVectorData(baseVectorData);
    REQUIRE(convertedVectorDataTyped != nullptr);

    // Read the "namespace" attribute via the readNamespace field
    namespaceData = convertedVectorDataTyped->readNamespace();
    namespaceStr = namespaceData->values().data[0];
    REQUIRE(namespaceStr == "hdmf-common");

    // Read the "neurodata_type" attribute via the readNeurodataType field
    neurodataTypeData = convertedVectorDataTyped->readNeurodataType();
    neurodataTypeStr = neurodataTypeData->values().data[0];
    REQUIRE(neurodataTypeStr == "VectorData");

    // Read the "description" attribute via the readDescription field
    descriptionData = convertedVectorDataTyped->readDescription();
    descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);

    // Read the data
    auto convertedData = convertedVectorDataTyped->readData();
    auto convertedBlockString = convertedData->values();
    REQUIRE(convertedBlockString.data == data);

    io->close();
  }

  SECTION("test record methods from DEFINE_DATASET_FIELD for VectorDataTyped")
  {
    // Create a separate file for this test
    std::string recordPath = getTestFilePath("testVectorDataTypedRecord.h5");
    std::shared_ptr<BaseIO> recordIo = createIO("HDF5", recordPath);
    recordIo->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata_typed_record_test";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    BaseDataType dataType = BaseDataType::I32;
    std::string description = "Test VectorDataTyped record method";

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, recordIo);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // setup VectorDataTyped<int> object
    auto vectorDataTyped =
        NWB::VectorDataTyped<int>::create(dataPath, recordIo);

    // Test recordData method
    auto dataRecorder = vectorDataTyped->recordData();
    REQUIRE(dataRecorder != nullptr);

    recordIo->close();
  }

  SECTION("test record methods from DEFINE_DATASET_FIELD for VectorDataTyped")
  {
    // Create a separate file for this test
    std::string recordPath = getTestFilePath("testVectorDataTypedRecord.h5");
    std::shared_ptr<BaseIO> recordIo = createIO("HDF5", recordPath);
    recordIo->open();

    // Prepare test data
    SizeType numSamples = 10;
    std::string dataPath = "/vdata_typed_record_test";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    BaseDataType dataType = BaseDataType::I32;
    std::string description = "Test VectorDataTyped record method";

    // create config for VectorData.initialize
    IO::ArrayDataSetConfig config(dataType, dataShape, chunking);

    // setup VectorData object
    auto columnVectorData = NWB::VectorData::create(dataPath, recordIo);
    columnVectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(description));

    // setup VectorDataTyped<int> object
    auto vectorDataTyped =
        NWB::VectorDataTyped<int>::create(dataPath, recordIo);

    // Test recordData method
    auto dataRecorder = vectorDataTyped->recordData();
    REQUIRE(dataRecorder != nullptr);

    recordIo->close();
  }

  SECTION("test appendValue with std::vector")
  {
    std::string path = getTestFilePath("testVectorDataAppendVector.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    std::string dataPath = "/vdata_append_vector";
    IO::ArrayDataSetConfig config(BaseDataType::I32, {0}, {10});
    auto vectorData = NWB::VectorData::create(dataPath, io);
    vectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(
            "Test append vector"));

    std::vector<int> vec1 = {1, 2, 3};
    std::vector<int> vec2 = {4, 5};
    std::vector<int> vec3 = {6, 7, 8, 9};

    size_t elementsAppended = 0;
    REQUIRE(vectorData->appendData(vec1, elementsAppended) == Status::Success);
    REQUIRE(elementsAppended == 3);
    REQUIRE(vectorData->appendData(vec2, elementsAppended) == Status::Success);
    REQUIRE(elementsAppended == 2);
    REQUIRE(vectorData->appendData(vec3, elementsAppended) == Status::Success);
    REQUIRE(elementsAppended == 4);

    io->flush();

    auto readDataUntyped = NWB::RegisteredType::create(dataPath, io);
    auto readVectorData =
        std::dynamic_pointer_cast<NWB::VectorData>(readDataUntyped);
    REQUIRE(readVectorData != nullptr);

    auto dataGeneric = readVectorData->readData()->valuesGeneric();
    auto dataTyped = DataBlock<int>::fromGeneric(dataGeneric);
    auto data = dataTyped.data;

    REQUIRE(data.size() == 9);
    REQUIRE(data == std::vector<int>({1, 2, 3, 4, 5, 6, 7, 8, 9}));

    io->close();
  }

  SECTION("test appendBuffer")
  {
    std::string path = getTestFilePath("testVectorDataAppendBuffer.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    std::string dataPath = "/vdata_append_buffer";
    IO::ArrayDataSetConfig config(BaseDataType::I32, {0}, {10});
    auto vectorData = NWB::VectorData::create(dataPath, io);
    vectorData->initialize(
        NWB::VectorData::Spec().withData(config).withDescription(
            "Test append buffer"));

    std::vector<int> vec1 = {1, 2, 3};
    std::vector<int> vec2 = {4, 5};
    std::vector<int> vec3 = {6, 7, 8, 9};

    IO::BaseDataType::BaseDataVectorVariant var1 = vec1;
    IO::BaseDataType::BaseDataVectorVariant var2 = vec2;
    IO::BaseDataType::BaseDataVectorVariant var3 = vec3;

    REQUIRE(vectorData->appendBuffer(var1) == Status::Success);
    REQUIRE(vectorData->appendBuffer(var2) == Status::Success);
    REQUIRE(vectorData->appendBuffer(var3) == Status::Success);

    io->flush();

    auto readDataUntyped = NWB::RegisteredType::create(dataPath, io);
    auto readVectorData =
        std::dynamic_pointer_cast<NWB::VectorData>(readDataUntyped);
    REQUIRE(readVectorData != nullptr);

    auto dataGeneric = readVectorData->readData()->valuesGeneric();
    auto dataTyped = DataBlock<int>::fromGeneric(dataGeneric);
    auto data = dataTyped.data;

    REQUIRE(data.size() == 9);
    REQUIRE(data == std::vector<int>({1, 2, 3, 4, 5, 6, 7, 8, 9}));

    io->close();
  }

  SECTION("rejects values with a mismatched dataset type")
  {
    std::string path = getTestFilePath("testVectorDataTypeMismatch.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    auto vectorData = NWB::VectorData::create("/type_mismatch", io);
    REQUIRE(vectorData->initialize(NWB::VectorData::Spec()
                                       .withData(IO::ArrayDataSetConfig(
                                           BaseDataType::F64, {0}, {10}))
                                       .withDescription("Type mismatch test"))
            == Status::Success);

    size_t elementsAppended = 42;
    REQUIRE(vectorData->appendData(int32_t {1}, elementsAppended)
            == Status::Failure);
    REQUIRE(elementsAppended == 0);
    REQUIRE(
        vectorData->appendData(std::vector<int32_t> {1, 2}, elementsAppended)
        == Status::Failure);
    REQUIRE(elementsAppended == 0);

    IO::BaseDataType::BaseDataVectorVariant buffer =
        std::vector<int32_t> {1, 2};
    REQUIRE(vectorData->appendBuffer(buffer) == Status::Failure);
    REQUIRE(vectorData->recordData()->getShape()[0] == 0);

    io->close();
  }
}  // TEST_CASE("VectorDataTyped", "[base]")

TEST_CASE("LinkArrayDataSetConfig for VectorData", "[base][link]")
{
  SECTION("create VectorData with linked data")
  {
    // Create a file for this test
    std::string path = getTestFilePath("testVectorDataWithLink.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 20;
    std::string dataPath1 = "/original_vectordata";
    std::string dataPath2 = "/linked_vectordata";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::F64;
    std::vector<double> data(numSamples);
    for (size_t i = 0; i < numSamples; ++i) {
      data[i] = static_cast<double>(i) * 1.5;
    }

    // Create first VectorData with actual data
    auto vd1 = NWB::VectorData::create(dataPath1, io);
    IO::ArrayDataSetConfig config1(dataType, dataShape, chunking);
    Status status_vd1 = vd1->initialize(
        NWB::VectorData::Spec().withData(config1).withDescription(
            "Original VectorData"));
    REQUIRE(status_vd1 == Status::Success);

    // Write data to first VectorData
    Status writeStatus1 = vd1->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus1 == Status::Success);

    // Create second VectorData with linked data
    auto vd2 = NWB::VectorData::create(dataPath2, io);
    std::string linkTarget = dataPath1;
    IO::LinkArrayDataSetConfig linkConfig(linkTarget);

    // Verify it's identified as a link
    REQUIRE(linkConfig.isLink() == true);
    REQUIRE(linkConfig.getTargetPath() == linkTarget);

    Status status_vd2 =
        vd2->initialize(NWB::VectorData::Spec()
                            .withData(linkConfig)
                            .withDescription("Linked VectorData"));
    REQUIRE(status_vd2 == Status::Success);

    io->flush();
    io->close();

    // Verify the link was created correctly using HDF5 C++ API
    H5::H5File file(path, H5F_ACC_RDONLY);
    htri_t exists = H5Lexists(file.getId(), (dataPath2).c_str(), H5P_DEFAULT);
    REQUIRE(exists > 0);
    file.close();
  }

  SECTION("verify LinkArrayDataSetConfig works with Data hierarchy")
  {
    // Create a file for this test
    std::string path = getTestFilePath("testDataHierarchyLink.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Prepare test data
    SizeType numSamples = 15;
    std::string dataPath1 = "/original_data";
    std::string dataPath2 = "/linked_data";
    SizeArray dataShape = {numSamples};
    SizeArray chunking = {numSamples};
    SizeArray positionOffset = {0};
    BaseDataType dataType = BaseDataType::I32;
    std::vector<int> data(numSamples);
    for (size_t i = 0; i < numSamples; ++i) {
      data[i] = static_cast<int>(i) * 10;
    }

    // Create first Data object with actual data
    auto data1 = NWB::Data::create(dataPath1, io);
    IO::ArrayDataSetConfig config1(dataType, dataShape, chunking);
    Status status1 = data1->initialize(NWB::Data::Spec().withData(config1));
    REQUIRE(status1 == Status::Success);

    // Write data to first Data object
    Status writeStatus1 = data1->recordData()->writeDataBlock(
        dataShape, positionOffset, dataType, data.data());
    REQUIRE(writeStatus1 == Status::Success);

    // Create second Data object with linked data
    auto data2 = NWB::Data::create(dataPath2, io);
    std::string linkTarget = dataPath1;
    IO::LinkArrayDataSetConfig linkConfig(linkTarget);

    // Verify it's identified as a link
    REQUIRE(linkConfig.isLink() == true);
    REQUIRE(linkConfig.getTargetPath() == linkTarget);

    Status status2 = data2->initialize(NWB::Data::Spec().withData(linkConfig));
    REQUIRE(status2 == Status::Success);

    io->flush();
    io->close();
  }

  SECTION(
      "Data initialize returns failure when link target lacks NWB "
      "attributes")
  {
    // Create a file with a bare dataset (no NWB common attributes)
    std::string path = getTestFilePath("testDataLinkInvalidTarget.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Create a raw dataset without namespace/object_id/neurodata_type
    std::string targetPath = "/raw_dataset";
    IO::ArrayDataSetConfig rawConfig(
        BaseDataType::I32, SizeArray {15}, SizeArray {15});
    io->createArrayDataSet(rawConfig, targetPath);

    // Linking to this bare dataset should fail validation
    auto data2 = NWB::Data::create("/linked_data2", io);
    IO::LinkArrayDataSetConfig linkConfig(targetPath);
    Status status = data2->initialize(NWB::Data::Spec().withData(linkConfig));
    REQUIRE(status == Status::Failure);

    io->close();
  }

  SECTION(
      "VectorData initialize returns failure when link target lacks "
      "required attributes")
  {
    // Create a file with a bare dataset (no VectorData attributes)
    std::string path = getTestFilePath("testVectorDataLinkInvalidTarget.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // Create a raw dataset without description/namespace/object_id attributes
    std::string targetPath = "/raw_vectordata";
    IO::ArrayDataSetConfig rawConfig(
        BaseDataType::F64, SizeArray {20}, SizeArray {20});
    io->createArrayDataSet(rawConfig, targetPath);

    // Linking to this bare dataset should fail validation
    auto vd2 = NWB::VectorData::create("/linked_vectordata2", io);
    IO::LinkArrayDataSetConfig linkConfig(targetPath);
    Status status = vd2->initialize(
        NWB::VectorData::Spec().withData(linkConfig).withDescription("Linked"));
    REQUIRE(status == Status::Failure);

    io->close();
  }
}

TEST_CASE("VectorData::Spec", "[base]")
{
  std::string path = getTestFilePath("testVectorDataSpec.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  IO::ArrayDataSetConfig floatConfig(IO::BaseDataType::F32, {0}, {10});

  SECTION("validation")
  {
    REQUIRE(NWB::VectorData::Spec()
                .withData(floatConfig)
                .withDescription("x")
                .validate()
            == Status::Success);
    // The description is required, except for a link
    REQUIRE(NWB::VectorData::Spec().withData(floatConfig).validate()
            == Status::Failure);
    REQUIRE(NWB::VectorData::Spec()
                .withData(IO::LinkArrayDataSetConfig("/some_data"))
                .validate()
            == Status::Success);
  }

  SECTION("invalid specs write nothing")
  {
    auto data = NWB::VectorData::create("/no_data", io);
    REQUIRE(data->initialize(NWB::VectorData::Spec().withDescription("x"))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/no_data"));

    // A link target without the attributes required by the type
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

TEST_CASE("VectorData deprecated positional initialize", "[base]")
{
  std::string path = getTestFilePath("testVectorDataDeprecatedInitialize.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  IO::ArrayDataSetConfig floatConfig(IO::BaseDataType::F32, {0}, {10});
  auto data = NWB::VectorData::create("/vd", io);
  REQUIRE(data->initialize(floatConfig, "values") == Status::Success);
  REQUIRE(data->readDescription()->values().data[0] == "values");
  io->close();
}

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

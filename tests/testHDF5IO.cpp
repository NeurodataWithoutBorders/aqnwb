#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

#include <H5Epublic.h>
#include <H5Rpublic.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Channel.hpp"
#include "Types.hpp"
#include "io/BaseIO.hpp"
#include "io/hdf5/HDF5ArrayDataSetConfig.hpp"
#include "io/hdf5/HDF5IO.hpp"
#include "io/hdf5/HDF5RecordingData.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "testUtils.hpp"

// Get the current working directory
std::filesystem::path currentPath = std::filesystem::current_path();
#ifdef _WIN32
std::string executablePath =
    (currentPath / BUILD_CONFIG / "reader_executable.exe").string();
#else
std::string executablePath = "./reader_executable";
#endif

using namespace AQNWB;
namespace fs = std::filesystem;

#ifdef H5_HAVE_ROS3_VFD
TEST_CASE("HDF5IO; ROS3 mode", "[hdf5io]")
{
  std::string s3Url =
      "https://dandiarchive.s3.amazonaws.com/blobs/fec/8a6/"
      "fec8a690-2ece-4437-8877-8a002ff8bd8a";

  SECTION("open with ros3 driver - region only")
  {
    IO::HDF5::HDF5IO hdf5io(s3Url);
    Status status = hdf5io.openS3("us-east-2");
    REQUIRE(status == Status::Success);
    REQUIRE(hdf5io.isOpen());
    REQUIRE(hdf5io.canModifyObjects() == false);
    REQUIRE(hdf5io.openS3("us-east-2") == Status::Failure);
    REQUIRE(hdf5io.isOpen());
    hdf5io.close();
  }

  SECTION("invalid URL returns failure")
  {
    IO::HDF5::HDF5IO hdf5io("");
    REQUIRE(hdf5io.openS3("us-east-2") == Status::Failure);
    REQUIRE_FALSE(hdf5io.isOpen());
  }
}
#endif

#ifdef AQNWB_HAVE_REMFILE_VFD
TEST_CASE("HDF5IO; REMFILE mode", "[hdf5io]")
{
  std::string s3Url =
      "https://dandiarchive.s3.amazonaws.com/blobs/fec/8a6/"
      "fec8a690-2ece-4437-8877-8a002ff8bd8a";

  SECTION("open with remfile-vfd driver - region only")
  {
    IO::HDF5::HDF5IO hdf5io(s3Url);
    Status status = hdf5io.openRemote();
    REQUIRE(status == Status::Success);
    REQUIRE(hdf5io.isOpen());
    REQUIRE(hdf5io.canModifyObjects() == false);
    REQUIRE(hdf5io.openRemote() == Status::Failure);
    REQUIRE(hdf5io.isOpen());
    hdf5io.close();
  }

  SECTION("invalid URL returns failure")
  {
    IO::HDF5::HDF5IO hdf5io("");
    REQUIRE(hdf5io.openRemote() == Status::Failure);
    REQUIRE_FALSE(hdf5io.isOpen());
  }
}
#endif

TEST_CASE("open - hdf5 file modes", "[hdf5io]")
{
  const std::string fileName = getTestFilePath("test_open_modes.h5");

  SECTION("Open file in Overwrite mode")
  {
    IO::HDF5::HDF5IO hdf5io(fileName);
    REQUIRE(hdf5io.open(IO::FileMode::Overwrite) == Status::Success);
    REQUIRE(hdf5io.isOpen());

    // Verify file is created and opened in Overwrite mode
    H5::H5File file(fileName, H5F_ACC_RDONLY);
    REQUIRE(file.getId() >= 0);

    // Clean up
    file.close();
    hdf5io.close();
    std::filesystem::remove(fileName);
  }

  SECTION("Open file in ReadWrite mode")
  {
    // Create a file first
    {
      IO::HDF5::HDF5IO hdf5io(fileName);
      REQUIRE(hdf5io.open(IO::FileMode::Overwrite) == Status::Success);
      hdf5io.close();
    }

    // Open the existing file in ReadWrite mode
    IO::HDF5::HDF5IO hdf5io(fileName);
    REQUIRE(hdf5io.open(IO::FileMode::ReadWrite) == Status::Success);
    REQUIRE(hdf5io.isOpen());

    // Verify file is opened in ReadWrite mode
    H5::H5File file(fileName, H5F_ACC_RDWR);
    REQUIRE(file.getId() >= 0);

    // Clean up
    file.close();
    hdf5io.close();
    std::filesystem::remove(fileName);
  }

  SECTION("Open file in ReadOnly mode")
  {
    // Create a file first
    {
      IO::HDF5::HDF5IO hdf5io(fileName);
      REQUIRE(hdf5io.open(IO::FileMode::Overwrite) == Status::Success);
      hdf5io.close();
    }

    // Open the existing file in ReadOnly mode
    IO::HDF5::HDF5IO hdf5io(fileName);
    REQUIRE(hdf5io.open(IO::FileMode::ReadOnly) == Status::Success);
    REQUIRE(hdf5io.isOpen());
    REQUIRE_FALSE(hdf5io.canModifyObjects());

    // Verify file is opened in ReadOnly mode
    H5::H5File file(fileName, H5F_ACC_RDONLY | H5F_ACC_SWMR_READ);
    REQUIRE(file.getId() >= 0);

    // Clean up
    file.close();
    hdf5io.close();
    std::filesystem::remove(fileName);
  }

  SECTION("Open non-existent file in ReadWrite mode")
  {
    IO::HDF5::HDF5IO hdf5io(fileName);
    REQUIRE(hdf5io.open(IO::FileMode::ReadWrite) == Status::Failure);
    REQUIRE_FALSE(hdf5io.isOpen());
  }

  SECTION("Open non-existent file in ReadOnly mode")
  {
    IO::HDF5::HDF5IO hdf5io(fileName);
    REQUIRE(hdf5io.open(IO::FileMode::ReadOnly) == Status::Failure);
    REQUIRE_FALSE(hdf5io.isOpen());
  }

  SECTION("Open a file that is not an HDF5 file")
  {
    const std::string textFileName = getTestFilePath("test_open_not_hdf5.h5");
    {
      std::ofstream textFile(textFileName);
      textFile << "not an HDF5 file";
    }

    for (const auto mode : {IO::FileMode::ReadWrite, IO::FileMode::ReadOnly}) {
      IO::HDF5::HDF5IO hdf5io(textFileName);
      REQUIRE(hdf5io.open(mode) == Status::Failure);
      REQUIRE_FALSE(hdf5io.isOpen());
    }
    std::filesystem::remove(textFileName);
  }

  SECTION("Create a file in a non-existent directory")
  {
    const std::string missingDirFileName =
        getTestFilePath("missing_directory/test_open_modes.h5");
    REQUIRE_FALSE(std::filesystem::exists(
        std::filesystem::path(missingDirFileName).parent_path()));

    IO::HDF5::HDF5IO hdf5io(missingDirFileName);
    REQUIRE(hdf5io.open(IO::FileMode::Overwrite) == Status::Failure);
    REQUIRE_FALSE(hdf5io.isOpen());
    // The IO can still be closed after a failed open
    REQUIRE(hdf5io.close() == Status::Success);
  }

  SECTION("Open with an invalid file mode")
  {
    IO::HDF5::HDF5IO hdf5io(fileName);
    REQUIRE(hdf5io.open(static_cast<IO::FileMode>(-1)) == Status::Failure);
    REQUIRE_FALSE(hdf5io.isOpen());
  }
}

TEST_CASE("createGroup", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("testGroup.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  SECTION("initialize group")
  {
    hdf5io.createGroup("/data");
    hdf5io.close();
  }
}

TEST_CASE("getStorageObjects", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("test_getStorageObjects.h5");
  AQNWB::IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  SECTION("empty group")
  {
    hdf5io.createGroup("/emptyGroup");
    auto groupContent = hdf5io.getStorageObjects("/emptyGroup");
    REQUIRE(groupContent.size() == 0);
  }

  SECTION("attribute")
  {
    int attrData1 = 42;
    hdf5io.createAttribute(BaseDataType::I32, &attrData1, "/", "attr1");
    auto attributeContent = hdf5io.getStorageObjects("/attr1");
    REQUIRE(attributeContent.size() == 0);
  }

  SECTION("dataset w/o attribute")
  {
    // Dataset without attributes
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config, "/data");
    auto datasetContent = hdf5io.getStorageObjects("/data");
    REQUIRE(datasetContent.size() == 0);

    // Dataset with attribute
    int attrData1 = 42;
    hdf5io.createAttribute(BaseDataType::I32, &attrData1, "/data", "attr1");
    auto dataContent2 = hdf5io.getStorageObjects("/data");
    REQUIRE(dataContent2.size() == 1);
    REQUIRE(
        dataContent2[0]
        == std::make_pair(std::string("attr1"), StorageObjectType::Attribute));
  }

  SECTION("invalid path")
  {
    auto invalidPathContent = hdf5io.getStorageObjects("/invalid/path");
    REQUIRE(invalidPathContent.size() == 0);
  }

  SECTION("group with datasets, subgroups, and attributes")
  {
    hdf5io.createGroup("/data");
    hdf5io.createGroup("/data/subgroup1");
    hdf5io.createGroup("/data/subgroup2");
    IO::ArrayDataSetConfig config1 {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config1, "/data/dataset1");
    IO::ArrayDataSetConfig config2 {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config2, "/data/dataset2");

    // Add attributes to the group
    int attrData1 = 42;
    hdf5io.createAttribute(BaseDataType::I32, &attrData1, "/data", "attr1");
    int attrData2 = 43;
    hdf5io.createAttribute(BaseDataType::I32, &attrData2, "/data", "attr2");

    auto groupContent = hdf5io.getStorageObjects("/data");
    REQUIRE(groupContent.size() == 6);
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("subgroup1"),
                                     StorageObjectType::Group))
            != groupContent.end());
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("subgroup2"),
                                     StorageObjectType::Group))
            != groupContent.end());
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("dataset1"),
                                     StorageObjectType::Dataset))
            != groupContent.end());
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("dataset2"),
                                     StorageObjectType::Dataset))
            != groupContent.end());
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("attr1"),
                                     StorageObjectType::Attribute))
            != groupContent.end());
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("attr2"),
                                     StorageObjectType::Attribute))
            != groupContent.end());
  }

  SECTION("root group")
  {
    hdf5io.createGroup("/rootGroup1");
    hdf5io.createGroup("/rootGroup2");

    auto groupContent = hdf5io.getStorageObjects("/");
    REQUIRE(groupContent.size() == 2);
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("rootGroup1"),
                                     StorageObjectType::Group))
            != groupContent.end());
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("rootGroup2"),
                                     StorageObjectType::Group))
            != groupContent.end());
  }

  SECTION("filter by object type")
  {
    hdf5io.createGroup("/filterGroup");
    hdf5io.createGroup("/filterGroup/subgroup1");
    IO::ArrayDataSetConfig config3 {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config3, "/filterGroup/dataset1");

    // Add attributes to the group
    int attrData = 44;
    hdf5io.createAttribute(
        BaseDataType::I32, &attrData, "/filterGroup", "attr1");

    auto groupContent =
        hdf5io.getStorageObjects("/filterGroup", StorageObjectType::Group);
    REQUIRE(groupContent.size() == 1);
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("subgroup1"),
                                     StorageObjectType::Group))
            != groupContent.end());

    groupContent =
        hdf5io.getStorageObjects("/filterGroup", StorageObjectType::Dataset);
    REQUIRE(groupContent.size() == 1);
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("dataset1"),
                                     StorageObjectType::Dataset))
            != groupContent.end());

    groupContent =
        hdf5io.getStorageObjects("/filterGroup", StorageObjectType::Attribute);
    REQUIRE(groupContent.size() == 1);
    REQUIRE(std::find(groupContent.begin(),
                      groupContent.end(),
                      std::make_pair(std::string("attr1"),
                                     StorageObjectType::Attribute))
            != groupContent.end());
  }

  // close file
  hdf5io.close();
}
// END TEST_CASE("getStorageObjects", "[hdf5io]")

TEST_CASE("getStorageObjectShape", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("testGetStorageObjectShape.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  SECTION("get shape of a dataset")
  {
    // Create a 2D dataset
    SizeArray dims = {3, 4};
    std::string dataPath = "/dataset2D";
    IO::ArrayDataSetConfig config {BaseDataType::I32, dims, SizeArray {0, 0}};
    hdf5io.createArrayDataSet(config, dataPath);

    // Get and verify shape
    auto shape = hdf5io.getStorageObjectShape(dataPath);
    REQUIRE(shape.size() == 2);
    REQUIRE(shape[0] == 3);
    REQUIRE(shape[1] == 4);
  }

  SECTION("get shape of an attribute")
  {
    // Test 1D array attribute
    const std::string groupPath = "/";
    const std::vector<int> data = {1, 2, 3, 4, 5};
    const std::string attrName = "int_array";
    const std::string attrPath = groupPath + attrName;

    hdf5io.createAttribute(
        BaseDataType::I32, data.data(), groupPath, attrName, data.size());
    auto shape = hdf5io.getStorageObjectShape(attrPath);
    REQUIRE(shape.size() == 1);
    REQUIRE(shape[0] == 5);
  }

  SECTION("get shape of a group")
  {
    std::string groupPath = "/";
    auto shape = hdf5io.getStorageObjectShape(groupPath);
    REQUIRE(shape.empty());  // Groups don't have a shape
  }

  SECTION("get shape of non-existent object")
  {
    std::string invalidPath = "/nonExistentObject";
    REQUIRE_THROWS_AS(hdf5io.getStorageObjectShape(invalidPath),
                      std::runtime_error);
  }

  // close file
  hdf5io.close();
}

TEST_CASE("HDF5IO; write datasets", "[hdf5io]")
{
  std::vector<int> testData = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

  SECTION("write 1D data block to 1D dataset")
  {
    // open file
    std::string path = getTestFilePath("test_write1DData1DDataset.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Set up test data
    std::string dataPath = "/1DData1DDataset";
    SizeType numSamples = 10;

    // Create HDF5RecordingData object and dataset
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);

    // Write data block
    SizeArray dataShape = {numSamples};
    SizeArray positionOffset = {0};
    Status writeStatus = dataset->writeDataBlock(
        dataShape, positionOffset, BaseDataType::I32, &testData[0]);
    REQUIRE(writeStatus == Status::Success);

    std::shared_ptr<BaseRecordingData> dataRead = hdf5io->getDataSet(dataPath);
    std::shared_ptr<IO::HDF5::HDF5RecordingData> datasetRead1D =
        std::dynamic_pointer_cast<IO::HDF5::HDF5RecordingData>(dataRead);
    int* buffer = new int[numSamples];
    readH5DataBlock(datasetRead1D->getDataSet(), BaseDataType::I32, buffer);
    std::vector<int> dataOut(buffer, buffer + numSamples);
    delete[] buffer;

    REQUIRE(dataOut == testData);
    hdf5io->close();
  }

  SECTION("write 1D data block to 2D dataset")
  {
    // open file
    std::string path = getTestFilePath("1DData2DDataset.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Set up test data for 3D
    SizeType numRows = 1, numCols = 10;
    std::string dataPath = "/1DData2DDataset";
    SizeArray dataShape = {numRows, numCols};
    SizeArray positionOffset = {0, 0};

    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {numRows, numCols}, SizeArray {0, 0}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);
    Status writeStatus = dataset->writeDataBlock(
        dataShape, positionOffset, BaseDataType::I32, testData.data());
    REQUIRE(writeStatus == Status::Success);

    // Read back the 1D data block from 3D dataset
    std::shared_ptr<BaseRecordingData> dataRead1D =
        hdf5io->getDataSet(dataPath);
    std::shared_ptr<IO::HDF5::HDF5RecordingData> dataset1DRead =
        std::dynamic_pointer_cast<IO::HDF5::HDF5RecordingData>(dataRead1D);
    int* buffer1D = new int[numCols];
    readH5DataBlock(dataset1DRead->getDataSet(), BaseDataType::I32, buffer1D);
    std::vector<int> dataOut1D(buffer1D, buffer1D + numCols);
    delete[] buffer1D;

    // Check if the written and read data match for 1D data block in 3D dataset
    REQUIRE(dataOut1D == testData);
    hdf5io->close();
  }

  SECTION("write 2D data block to 2D dataset")
  {
    // open file
    std::string path = getTestFilePath("2DData2DDataset.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Set up test data for 2D
    SizeType numRows = 2, numCols = 5;
    std::string dataPath = "/2DData2DDataset";
    SizeArray dataShape = {numRows, numCols};
    SizeArray positionOffset = {0, 0};

    // Create HDF5RecordingData object and dataset for 2D data
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {numRows, numCols}, SizeArray {0, 0}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);

    // Write 2D data block
    Status status = dataset->writeDataBlock(
        dataShape, positionOffset, BaseDataType::I32, testData.data());
    REQUIRE(status == Status::Success);

    // Read back the 2D data block
    std::shared_ptr<BaseRecordingData> dsetRead2D =
        hdf5io->getDataSet(dataPath);
    std::shared_ptr<IO::HDF5::HDF5RecordingData> data2DRead =
        std::dynamic_pointer_cast<IO::HDF5::HDF5RecordingData>(dsetRead2D);
    int* buffer = new int[numRows * numCols];
    readH5DataBlock(data2DRead->getDataSet(), BaseDataType::I32, buffer);
    std::vector<int> dataOut(buffer, buffer + numRows * numCols);
    delete[] buffer;

    // Check if the written and read data match
    REQUIRE(dataOut == testData);
    hdf5io->close();
  }

  SECTION("write 1D data block to 3D dataset")
  {
    // open file
    std::string path = getTestFilePath("1DData3DDataset.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Set up test data for 3D
    SizeType depth = 1, height = 1, width = 10;
    std::string dataPath = "1DData3DDataset";
    SizeArray dataShape = {depth, height, width};
    SizeArray positionOffset = {0, 0, 0};

    IO::ArrayDataSetConfig config {BaseDataType::I32,
                                   SizeArray {depth, height, width},
                                   SizeArray {0, 0, 0}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);
    Status status = dataset->writeDataBlock(
        dataShape, positionOffset, BaseDataType::I32, testData.data());
    REQUIRE(status == Status::Success);

    // Read back the 1D data block from 3D dataset
    std::shared_ptr<BaseRecordingData> dataRead1D =
        hdf5io->getDataSet(dataPath);
    std::shared_ptr<IO::HDF5::HDF5RecordingData> dSet1D =
        std::dynamic_pointer_cast<IO::HDF5::HDF5RecordingData>(dataRead1D);
    int* buffer1D =
        new int[width];  // Assuming 'width' is the size of the 1D data block
    readH5DataBlock(dSet1D->getDataSet(), BaseDataType::I32, buffer1D);
    std::vector<int> dataOut1D(buffer1D, buffer1D + width);
    delete[] buffer1D;

    // Check if the written and read data match for 1D data block in 3D dataset
    REQUIRE(dataOut1D == testData);
    hdf5io->close();
  }

  SECTION("write 2D data block to 3D dataset")
  {
    // open file
    std::string path = getTestFilePath("2DData3DDataset.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    SizeType depth = 1, height = 2, width = 5;
    std::string dataPath = "2DData3DDataset";
    SizeArray dataShape = {depth, height, width};
    SizeArray positionOffset = {0, 0, 0};

    IO::ArrayDataSetConfig config {BaseDataType::I32,
                                   SizeArray {depth, height, width},
                                   SizeArray {0, 0, 0}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);
    Status status = dataset->writeDataBlock(
        dataShape, positionOffset, BaseDataType::I32, testData.data());
    REQUIRE(status == Status::Success);

    // Read back the 2D data block from 3D dataset
    std::shared_ptr<BaseRecordingData> dataRead2D =
        hdf5io->getDataSet(dataPath);
    std::shared_ptr<IO::HDF5::HDF5RecordingData> dSetRead2D =
        std::dynamic_pointer_cast<IO::HDF5::HDF5RecordingData>(dataRead2D);
    int* buffer2D =
        new int[height * width];  // Assuming 'numRows' and 'numCols' define the
                                  // 2D data block size
    readH5DataBlock(dSetRead2D->getDataSet(), BaseDataType::I32, buffer2D);
    std::vector<int> dataOut2D(buffer2D, buffer2D + height * width);
    delete[] buffer2D;

    // Check if the written and read data match for 2D data block in 3D dataset
    REQUIRE(dataOut2D == testData);
    hdf5io->close();
  }
}

TEST_CASE("HDF5IO; createStringDataSet", "[hdf5io]")
{
  std::string path = getTestFilePath("test_createStringDataSet.h5");
  IO::HDF5::HDF5IO hdf5io(path);
  hdf5io.open();

  SECTION("scalar string")
  {
    REQUIRE(hdf5io.createStringDataSet("/scalar", "value") == Status::Success);
    auto data =
        IO::DataBlock<std::string>::fromGeneric(hdf5io.readDataset("/scalar"));
    REQUIRE(data.data == std::vector<std::string> {"value"});
  }

  SECTION("empty scalar string")
  {
    REQUIRE(hdf5io.createStringDataSet("/empty", "") == Status::Success);
    auto data =
        IO::DataBlock<std::string>::fromGeneric(hdf5io.readDataset("/empty"));
    REQUIRE(data.data.size() == 1);
    REQUIRE(data.data[0].empty());
  }

  SECTION("existing path fails")
  {
    REQUIRE(hdf5io.createStringDataSet("/scalar", "value") == Status::Success);
    REQUIRE(hdf5io.createStringDataSet("/scalar", "value") == Status::Failure);
  }

  SECTION("string array")
  {
    const std::vector<std::string> values = {"str1", "str2", "str3"};
    REQUIRE(hdf5io.createStringDataSet("/array", values) == Status::Success);
    auto data =
        IO::DataBlock<std::string>::fromGeneric(hdf5io.readDataset("/array"));
    REQUIRE(data.shape == std::vector<SizeType> {3});
    REQUIRE(data.data == values);
  }

  hdf5io.close();
}

TEST_CASE("HDF5IO; createScalarDataSet", "[hdf5io]")
{
  std::string path = getTestFilePath("test_createScalarDataSet.h5");
  IO::HDF5::HDF5IO hdf5io(path);
  hdf5io.open();

  SECTION("float")
  {
    const float value = 488.5f;
    REQUIRE(hdf5io.createScalarDataSet(IO::BaseDataType::F32, &value, "/f32")
            == Status::Success);
    auto data = IO::DataBlock<float>::fromGeneric(hdf5io.readDataset("/f32"));
    REQUIRE(data.shape.empty());
    REQUIRE(data.data.size() == 1);
    REQUIRE(std::abs(data.data[0] - value) < 1e-6f);
  }

  SECTION("unsigned integer")
  {
    const uint32_t value = 42;
    REQUIRE(hdf5io.createScalarDataSet(IO::BaseDataType::U32, &value, "/u32")
            == Status::Success);
    auto data =
        IO::DataBlock<uint32_t>::fromGeneric(hdf5io.readDataset("/u32"));
    REQUIRE(data.data == std::vector<uint32_t> {42});
  }

  SECTION("invalid inputs fail")
  {
    const double value = 1.0;
    REQUIRE(hdf5io.createScalarDataSet(IO::BaseDataType::F64, nullptr, "/null")
            == Status::Failure);
    REQUIRE(
        hdf5io.createScalarDataSet(IO::BaseDataType::V_STR, &value, "/string")
        == Status::Failure);
    REQUIRE(hdf5io.createScalarDataSet(IO::BaseDataType::F64, &value, "/f64")
            == Status::Success);
    REQUIRE(hdf5io.createScalarDataSet(IO::BaseDataType::F64, &value, "/f64")
            == Status::Failure);  // existing path
  }

  hdf5io.close();
}

TEST_CASE("HDF5IO; compound data types", "[hdf5io]")
{
  struct PixelMask
  {
    uint32_t x;
    uint32_t y;
    float weight;
  };
  const IO::BaseDataType pixelMaskType = IO::BaseDataType::Compound(
      {{"x", IO::BaseDataType::T_U32, offsetof(PixelMask, x)},
       {"y", IO::BaseDataType::T_U32, offsetof(PixelMask, y)},
       {"weight", IO::BaseDataType::T_F32, offsetof(PixelMask, weight)}},
      sizeof(PixelMask));
  REQUIRE(pixelMaskType.isCompound());
  REQUIRE(pixelMaskType.members.size() == 3);
  REQUIRE_FALSE(pixelMaskType == IO::BaseDataType::U32);

  std::string path = getTestFilePath("test_compound.h5");
  {
    IO::HDF5::HDF5IO hdf5io(path);
    hdf5io.open();
    IO::ArrayDataSetConfig config(pixelMaskType, {0}, {10});
    auto recorder = hdf5io.createArrayDataSet(config, "/pixel_mask");
    REQUIRE(recorder != nullptr);
    std::vector<PixelMask> block1 = {{1, 2, 0.5f}, {3, 4, 1.0f}};
    std::vector<PixelMask> block2 = {{5, 6, 0.25f}};
    REQUIRE(recorder->writeDataBlock({2}, {0}, pixelMaskType, block1.data())
            == Status::Success);
    REQUIRE(recorder->writeDataBlock({1}, {2}, pixelMaskType, block2.data())
            == Status::Success);
    hdf5io.close();
  }

  IO::HDF5::HDF5IO readio(path);
  readio.open(IO::FileMode::ReadOnly);
  auto block = readio.readDataset("/pixel_mask");
  REQUIRE(block.shape == SizeArray {3});
  REQUIRE(block.baseDataType.isCompound());
  REQUIRE(block.baseDataType.compoundSize == sizeof(PixelMask));
  REQUIRE(block.baseDataType.members.size() == 3);
  REQUIRE(block.baseDataType.members[2].name == "weight");
  REQUIRE(block.baseDataType.members[2].type == IO::BaseDataType::T_F32);
  auto bytes = std::any_cast<std::vector<uint8_t>>(block.data);
  REQUIRE(bytes.size() == 3 * sizeof(PixelMask));
  const auto* values = reinterpret_cast<const PixelMask*>(bytes.data());
  REQUIRE(values[0].x == 1);
  REQUIRE(values[1].y == 4);
  REQUIRE(values[2].x == 5);
  REQUIRE(std::abs(values[2].weight - 0.25f) < 1e-6f);

  // Typed read of the compound data via DataBlock
  auto typed = IO::DataBlock<PixelMask>::fromGeneric(block);
  REQUIRE(typed.data.size() == 3);
  REQUIRE(typed.shape == SizeArray {3});
  REQUIRE(typed.data[1].x == 3);
  REQUIRE(std::abs(typed.data[1].weight - 1.0f) < 1e-6f);

  // Read into a struct with a different member order by matching the names
  struct ReorderedPixelMask
  {
    float weight;
    uint32_t y;
    uint32_t x;
  };
  const IO::BaseDataType reorderedType = IO::BaseDataType::Compound(
      {{"weight",
        IO::BaseDataType::T_F32,
        offsetof(ReorderedPixelMask, weight)},
       {"y", IO::BaseDataType::T_U32, offsetof(ReorderedPixelMask, y)},
       {"x", IO::BaseDataType::T_U32, offsetof(ReorderedPixelMask, x)}},
      sizeof(ReorderedPixelMask));
  auto reordered =
      IO::DataBlock<ReorderedPixelMask>::fromCompound(block, reorderedType);
  REQUIRE(reordered.data[2].x == 5);
  REQUIRE(reordered.data[2].y == 6);
  REQUIRE(std::abs(reordered.data[2].weight - 0.25f) < 1e-6f);

  // Mismatched layouts fail
  struct WrongSize
  {
    uint32_t x;
  };
  REQUIRE_THROWS_AS(IO::DataBlock<WrongSize>::fromCompound(block),
                    std::invalid_argument);
  const IO::BaseDataType missingMemberType = IO::BaseDataType::Compound(
      {{"z", IO::BaseDataType::T_U32, 0}}, sizeof(WrongSize));
  REQUIRE_THROWS_AS(
      IO::DataBlock<WrongSize>::fromCompound(block, missingMemberType),
      std::invalid_argument);
  // Non-compound data fails
  IO::DataBlockGeneric numericBlock;
  numericBlock.baseDataType = IO::BaseDataType::U32;
  numericBlock.data = std::vector<uint8_t>(4);
  REQUIRE_THROWS_AS(IO::DataBlock<PixelMask>::fromCompound(numericBlock),
                    std::invalid_argument);
  readio.close();
}

TEST_CASE("HDF5IO; compound data type validation and layouts", "[hdf5io]")
{
  SECTION("invalid compound types")
  {
    REQUIRE_THROWS_AS(IO::BaseDataType::Compound({}, 4), std::invalid_argument);
    REQUIRE_THROWS_AS(
        IO::BaseDataType::Compound({{"x", IO::BaseDataType::T_F64, 4}}, 8),
        std::invalid_argument);  // does not fit
    REQUIRE_THROWS_AS(
        IO::BaseDataType::Compound({{"x", IO::BaseDataType::T_U32, 0},
                                    {"x", IO::BaseDataType::T_U32, 4}},
                                   8),
        std::invalid_argument);  // duplicate names
    REQUIRE_THROWS_AS(
        IO::BaseDataType::Compound({{"s", IO::BaseDataType::V_STR, 0}}, 8),
        std::invalid_argument);  // non-numeric member
  }

  SECTION("struct with padding is stored packed and read by member name")
  {
    struct Padded
    {
      uint16_t a;
      double b;
    };
    const IO::BaseDataType paddedType = IO::BaseDataType::Compound(
        {{"a", IO::BaseDataType::T_U16, offsetof(Padded, a)},
         {"b", IO::BaseDataType::T_F64, offsetof(Padded, b)}},
        sizeof(Padded));
    std::string path = getTestFilePath("test_compound_padded.h5");
    {
      IO::HDF5::HDF5IO hdf5io(path);
      hdf5io.open();
      auto recorder = hdf5io.createArrayDataSet(
          IO::ArrayDataSetConfig(paddedType, {2}, {2}), "/padded");
      std::vector<Padded> values = {{1, 0.5}, {2, 1.5}};
      REQUIRE(recorder->writeDataBlock({2}, {0}, paddedType, values.data())
              == Status::Success);
      hdf5io.close();
    }
    IO::HDF5::HDF5IO readio(path);
    readio.open(IO::FileMode::ReadOnly);
    auto block = readio.readDataset("/padded");
    // The file layout is packed (2 + 8 bytes)
    REQUIRE(block.baseDataType.compoundSize == 10);
    REQUIRE_THROWS_AS(IO::DataBlock<Padded>::fromGeneric(block),
                      std::invalid_argument);
    auto values = IO::DataBlock<Padded>::fromCompound(block, paddedType);
    REQUIRE(values.data[1].a == 2);
    REQUIRE(std::abs(values.data[1].b - 1.5) < 1e-12);

    // Out-of-bounds offsets in the target type are rejected
    IO::BaseDataType invalidTarget = paddedType;
    invalidTarget.members[1].offset = 1000;
    REQUIRE_THROWS_AS(IO::DataBlock<Padded>::fromCompound(block, invalidTarget),
                      std::invalid_argument);

    // Read into the memory type directly, which also converts member types
    // and reads subsets of the members
    auto direct = IO::DataBlock<Padded>::fromGeneric(
        readio.readCompoundDataset("/padded", paddedType));
    REQUIRE(direct.data[1].a == 2);
    REQUIRE(std::abs(direct.data[0].b - 0.5) < 1e-12);
    struct Wide
    {
      uint32_t a;
    };
    const IO::BaseDataType wideType = IO::BaseDataType::Compound(
        {{"a", IO::BaseDataType::T_U32, offsetof(Wide, a)}}, sizeof(Wide));
    auto wide = IO::DataBlock<Wide>::fromGeneric(
        readio.readCompoundDataset("/padded", wideType));
    REQUIRE(wide.data.size() == 2);
    REQUIRE(wide.data[1].a == 2);
    const IO::BaseDataType missingType = IO::BaseDataType::Compound(
        {{"c", IO::BaseDataType::T_U32, 0}}, sizeof(uint32_t));
    REQUIRE_THROWS_AS(readio.readCompoundDataset("/padded", missingType),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(readio.readCompoundDataset(
                          "/padded", IO::BaseDataType(IO::BaseDataType::T_U32)),
                      std::invalid_argument);
    readio.close();
  }

  SECTION("big-endian members are converted to the native type")
  {
    std::string path = getTestFilePath("test_compound_big_endian.h5");
    {
      IO::HDF5::HDF5IO hdf5io(path);
      hdf5io.open();
      hdf5io.close();
    }
    {
      H5::H5File file(path, H5F_ACC_RDWR);
      H5::CompType fileType(static_cast<size_t>(12));
      fileType.insertMember("id", 0, H5::PredType::STD_I32BE);
      fileType.insertMember("value", 4, H5::PredType::IEEE_F64BE);
      H5::CompType memType(static_cast<size_t>(16));
      memType.insertMember("id", 0, H5::PredType::NATIVE_INT32);
      memType.insertMember("value", 8, H5::PredType::NATIVE_DOUBLE);
      struct Entry
      {
        // cppcheck-suppress unusedStructMember ; written through memType
        int32_t id;
        double value;
      };
      std::vector<Entry> entries = {{7, 1.5}, {-3, 2.25}};
      hsize_t dims[1] = {2};
      file.createDataSet("data", fileType, H5::DataSpace(1, dims))
          .write(entries.data(), memType);
      std::vector<uint16_t> values = {1, 513};
      file.createDataSet(
              "scalars", H5::PredType::STD_U16BE, H5::DataSpace(1, dims))
          .write(values.data(), H5::PredType::NATIVE_UINT16);
    }
    IO::HDF5::HDF5IO readio(path);
    readio.open(IO::FileMode::ReadOnly);
    auto block = readio.readDataset("/data");
    REQUIRE(block.baseDataType.isCompound());
    REQUIRE(block.baseDataType.members.size() == 2);
    REQUIRE(block.baseDataType.members[0].type == IO::BaseDataType::T_I32);
    REQUIRE(block.baseDataType.members[1].type == IO::BaseDataType::T_F64);
    // The bytes are in the native byte order (with the packed layout)
    const auto& bytes = std::any_cast<const std::vector<uint8_t>&>(block.data);
    REQUIRE(bytes.size() == 24);
    int32_t id = 0;
    double value = 0.0;
    std::memcpy(&id, bytes.data() + 12, sizeof(id));
    std::memcpy(&value, bytes.data() + 16, sizeof(value));
    REQUIRE(id == -3);
    REQUIRE(std::abs(value - 2.25) < 1e-12);
    REQUIRE(readio.getStorageObjectDataType("/scalars")
            == IO::BaseDataType(IO::BaseDataType::T_U16));
    auto scalars =
        IO::DataBlock<uint16_t>::fromGeneric(readio.readDataset("/scalars"));
    REQUIRE(scalars.data == std::vector<uint16_t> {1, 513});
    readio.close();
  }

  SECTION("compound types with non-numeric members are not supported")
  {
    std::string path = getTestFilePath("test_compound_string_member.h5");
    {
      IO::HDF5::HDF5IO hdf5io(path);
      hdf5io.open();
      hdf5io.close();
    }
    {
      H5::H5File file(path, H5F_ACC_RDWR);
      H5::CompType compoundType(static_cast<size_t>(12));
      compoundType.insertMember("a", 0, H5::PredType::NATIVE_INT32);
      compoundType.insertMember("name", 4, H5::StrType(H5::PredType::C_S1, 8));
      hsize_t dims[1] = {2};
      file.createDataSet("data", compoundType, H5::DataSpace(1, dims));
    }
    IO::HDF5::HDF5IO readio(path);
    readio.open(IO::FileMode::ReadOnly);
    REQUIRE_THROWS_AS(readio.readDataset("/data"), std::runtime_error);
    readio.close();
  }
}

TEST_CASE("HDF5IO createArrayDataSet with filters", "[HDF5IO]")
{
  const std::string fileName = getTestFilePath("test.h5");

  // Define the data type, shape, and chunking
  IO::BaseDataType type(IO::BaseDataType::Type::T_I32, 1);
  SizeArray shape = {10, 10};  // Reduced size to avoid excessive data
  SizeArray chunking = {5, 5};

  // Create the HDF5IO object and open the file
  std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
      std::make_unique<IO::HDF5::HDF5IO>(fileName);
  hdf5io->open();

  SECTION("Create dataset with GZIP filter")
  {
    // Create HDF5ArrayDataSetConfig and add GZIP filter
    IO::HDF5::HDF5ArrayDataSetConfig config(type, shape, chunking);
    std::vector<unsigned int> gzip_level = {4};
    config.addFilter(H5Z_FILTER_DEFLATE, gzip_level);

    // Create the dataset
    auto baseDataset = hdf5io->createArrayDataSet(config, "/gzip_dataset");

    REQUIRE(baseDataset != nullptr);

    // Cast to HDF5RecordingData to access getDataSet()
    const auto* dataset =
        dynamic_cast<IO::HDF5::HDF5RecordingData*>(baseDataset.get());
    REQUIRE(dataset != nullptr);

    // Verify the dataset properties
    const H5::DataSet* h5Dataset = dataset->getDataSet();
    H5::DSetCreatPropList dcpl = h5Dataset->getCreatePlist();
    REQUIRE(dcpl.getNfilters() == 1);

    unsigned int flags;
    size_t cd_nelmts = 1;
    unsigned int cd_values[1];
    char name[256];
    size_t namelen = 256;
    unsigned int filter_config;
    H5Z_filter_t filter_type = dcpl.getFilter(
        0, flags, cd_nelmts, cd_values, namelen, name, filter_config);
    (void)filter_config;  // Unused variable needed for dcpl.getFilter
    REQUIRE(filter_type == H5Z_FILTER_DEFLATE);
    REQUIRE(cd_nelmts == 1);
    REQUIRE(cd_values[0] == gzip_level[0]);
  }

  SECTION("Create dataset with shuffle filter")
  {
    // Create HDF5ArrayDataSetConfig and add shuffle filter
    IO::HDF5::HDF5ArrayDataSetConfig config(type, shape, chunking);
    config.addFilter(H5Z_FILTER_SHUFFLE, {});

    // Create the dataset
    auto baseDataset = hdf5io->createArrayDataSet(config, "/shuffle_dataset");

    REQUIRE(baseDataset != nullptr);

    // Cast to HDF5RecordingData to access getDataSet()
    const auto* dataset =
        dynamic_cast<IO::HDF5::HDF5RecordingData*>(baseDataset.get());
    REQUIRE(dataset != nullptr);

    // Verify the dataset properties
    const H5::DataSet* h5Dataset = dataset->getDataSet();
    H5::DSetCreatPropList dcpl = h5Dataset->getCreatePlist();
    REQUIRE(dcpl.getNfilters() == 1);

    unsigned int flags;
    size_t cd_nelmts = 1;
    unsigned int cd_values[1];
    char name[256];
    size_t namelen = 256;
    unsigned int filter_config;
    H5Z_filter_t filter_type = dcpl.getFilter(
        0, flags, cd_nelmts, cd_values, namelen, name, filter_config);
    (void)filter_config;
    (void)cd_values;
    REQUIRE(filter_type == H5Z_FILTER_SHUFFLE);
    REQUIRE(cd_nelmts == 1);
  }

  SECTION("Create dataset with multiple filters")
  {
    // Create HDF5ArrayDataSetConfig and add multiple filters
    IO::HDF5::HDF5ArrayDataSetConfig config(type, shape, chunking);
    std::vector<unsigned int> gzip_level = {4};
    config.addFilter(H5Z_FILTER_DEFLATE, gzip_level);
    config.addFilter(H5Z_FILTER_SHUFFLE, {});

    // Create the dataset
    auto baseDataset =
        hdf5io->createArrayDataSet(config, "/multiple_filters_dataset");

    REQUIRE(baseDataset != nullptr);

    // Cast to HDF5RecordingData to access getDataSet()
    const auto* dataset =
        dynamic_cast<IO::HDF5::HDF5RecordingData*>(baseDataset.get());
    REQUIRE(dataset != nullptr);

    // Verify the dataset properties
    const H5::DataSet* h5Dataset = dataset->getDataSet();
    H5::DSetCreatPropList dcpl = h5Dataset->getCreatePlist();
    REQUIRE(dcpl.getNfilters() == 2);

    unsigned int flags;
    size_t cd_nelmts = 1;
    unsigned int cd_values[1];
    char name[256];
    size_t namelen = 256;
    unsigned int filter_config;
    H5Z_filter_t filter_type = dcpl.getFilter(
        0, flags, cd_nelmts, cd_values, namelen, name, filter_config);
    (void)filter_config;
    REQUIRE(filter_type == H5Z_FILTER_DEFLATE);
    REQUIRE(cd_nelmts == 1);
    REQUIRE(cd_values[0] == gzip_level[0]);

    cd_nelmts = 1;
    filter_type = dcpl.getFilter(
        1, flags, cd_nelmts, cd_values, namelen, name, filter_config);
    (void)filter_config;
    (void)cd_values;
    REQUIRE(filter_type == H5Z_FILTER_SHUFFLE);
    REQUIRE(cd_nelmts == 1);
  }

  SECTION("Create dataset without filters")
  {
    // Create HDF5ArrayDataSetConfig without filters
    IO::HDF5::HDF5ArrayDataSetConfig config(type, shape, chunking);

    // Create the dataset
    auto baseDataset =
        hdf5io->createArrayDataSet(config, "/no_filters_dataset");

    REQUIRE(baseDataset != nullptr);

    // Cast to HDF5RecordingData to access getDataSet()
    const auto* dataset =
        dynamic_cast<IO::HDF5::HDF5RecordingData*>(baseDataset.get());
    REQUIRE(dataset != nullptr);

    // Verify the dataset properties
    const H5::DataSet* h5Dataset = dataset->getDataSet();
    H5::DSetCreatPropList dcpl = h5Dataset->getCreatePlist();
    REQUIRE(dcpl.getNfilters() == 0);
  }
}

TEST_CASE("HDF5IO; create attributes", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("test_attributes.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  const std::string groupPath = "/data";
  hdf5io.createGroup(groupPath);

  // scalar signed int attribute
  SECTION("single_value")
  {
    const signed int data = 1;
    const std::string attrName = "single_value";
    const std::string attrPath = mergePaths(groupPath, attrName);
    hdf5io.createAttribute(BaseDataType::I32, &data, groupPath, attrName);
    REQUIRE(hdf5io.attributeExists(attrPath));

    // Read the attribute and verify the attribute data
    auto readAttrGeneric = hdf5io.readAttribute(attrPath);
    auto readAttrData = IO::DataBlock<int>::fromGeneric(readAttrGeneric);
    REQUIRE(readAttrData.shape.size() == 0);  // Scalar attribute
    REQUIRE(readAttrData.data.size() == 1);
    REQUIRE(readAttrData.data[0] == data);
  }

  // scalar string attribute
  SECTION("single_str_value")
  {
    const std::string data = "scalar string";
    const std::string attrName = "scalar_string_value";
    const std::string attrPath = mergePaths(groupPath, attrName);
    hdf5io.createAttribute(data, groupPath, attrName);
    REQUIRE(hdf5io.attributeExists(attrPath));

    // Read the attribute and verify the attribute data
    auto readAttrGeneric = hdf5io.readAttribute(attrPath);
    auto readAttrData =
        IO::DataBlock<std::string>::fromGeneric(readAttrGeneric);
    REQUIRE(readAttrData.shape.size() == 0);  // Scalar attribute
    REQUIRE(readAttrData.data.size() == 1);
    REQUIRE(readAttrData.data[0] == data);

    H5::H5File h5file(filename, H5F_ACC_RDONLY);
    H5::Group grp = h5file.openGroup(groupPath);
    H5::Attribute attr = grp.openAttribute(attrName);
    H5::StrType attrType = attr.getStrType();
    REQUIRE(attrType.getCset() == H5T_CSET_UTF8);
  }

  // integer array
  SECTION("int_array")
  {
    const std::vector<int> data = {1, 2, 3, 4, 5};
    const std::string attrName = "int_array";
    const std::string attrPath = mergePaths(groupPath, attrName);

    hdf5io.createAttribute(
        BaseDataType::I32, data.data(), groupPath, attrName, data.size());
    REQUIRE(hdf5io.attributeExists(attrPath));

    // Read the attribute as a DataBlockGeneric and verify basic properties
    auto readAttrGeneric = hdf5io.readAttribute(attrPath);
    REQUIRE(readAttrGeneric.shape.size() == 1);
    REQUIRE(readAttrGeneric.shape[0] == data.size());
    REQUIRE(readAttrGeneric.getBaseDataType() == BaseDataType::I32);

    // Read the data values of the attribute as a typed DataBlock
    // and verify they match the original data
    auto readAttrData = IO::DataBlock<int>::fromGeneric(readAttrGeneric);
    REQUIRE(readAttrData.getBaseDataType() == BaseDataType::I32);
    REQUIRE(readAttrData.shape.size() == 1);  // 1D attribute
    REQUIRE(readAttrData.data.size() == 5);
    REQUIRE(readAttrData.data == data);

    // Verify the attribute is stored with base element type (not H5T_ARRAY)
    // and a 1D dataspace. This matches pynwb behavior where the type is the
    // underlying element type and size is stored in the dataspace.
    // Directly inspect the raw HDF5 attribute type to confirm it is NOT
    // H5T_ARRAY.
    {
      H5::H5File h5file(filename, H5F_ACC_RDONLY);
      H5::Group grp = h5file.openGroup(groupPath);
      H5::Attribute attr = grp.openAttribute(attrName);
      REQUIRE(attr.getDataType().getClass() != H5T_ARRAY);
      H5::DataSpace attrSpace = attr.getSpace();
      REQUIRE(attrSpace.getSimpleExtentNdims() == 1);  // 1D dataspace
      hsize_t dim = 0;
      attrSpace.getSimpleExtentDims(&dim);
      REQUIRE(
          dim
          == static_cast<hsize_t>(data.size()));  // Size matches array length
    }
  }

  // string array with a single value
  SECTION("str_array")
  {
    const std::vector<std::string> data = {"col1"};
    const std::string attrName = "string_array_with_one_value";
    const std::string attrPath = mergePaths(groupPath, attrName);

    hdf5io.createAttribute(data, groupPath, attrName);
    REQUIRE(hdf5io.attributeExists(attrPath));

    // Read the attribute and verify the attribute data
    auto readAttrGeneric = hdf5io.readAttribute(attrPath);
    auto readAttrData =
        IO::DataBlock<std::string>::fromGeneric(readAttrGeneric);
    REQUIRE(readAttrData.shape.size() == 1);
    REQUIRE(readAttrData.data.size() == 1);
    REQUIRE(readAttrData.data == data);
  }

  // string array
  SECTION("str_array")
  {
    const std::vector<std::string> data = {"col1", "col2", "col3"};
    const std::string attrName = "string_array";
    const std::string attrPath = mergePaths(groupPath, attrName);

    hdf5io.createAttribute(data, groupPath, attrName);
    REQUIRE(hdf5io.attributeExists(attrPath));

    // Read the attribute and verify the attribute data
    auto readAttrGeneric = hdf5io.readAttribute(attrPath);
    auto readAttrData =
        IO::DataBlock<std::string>::fromGeneric(readAttrGeneric);
    REQUIRE(readAttrData.shape.size() == 1);
    REQUIRE(readAttrData.data.size() == 3);
    REQUIRE(readAttrData.data == data);

    H5::H5File h5file(filename, H5F_ACC_RDONLY);
    H5::Group grp = h5file.openGroup(groupPath);
    H5::Attribute attr = grp.openAttribute(attrName);
    H5::StrType attrType = attr.getStrType();
    REQUIRE(attrType.getCset() == H5T_CSET_UTF8);
  }

  // string array with overwrite
  SECTION("str_array_overwrite")
  {
    const std::vector<std::string> initial_data = {"initial1", "initial2"};
    const std::vector<std::string> new_data = {"new1", "new2", "new3"};
    const std::string attrName = "overwrite_string_array";
    const std::string attrPath = mergePaths(groupPath, attrName);

    // Create initial attribute
    REQUIRE(hdf5io.createAttribute(initial_data, groupPath, attrName)
            == Status::Success);
    REQUIRE(hdf5io.attributeExists(attrPath));

    // Read the attribute and verify the attribute data
    auto readAttrGeneric = hdf5io.readAttribute(attrPath);
    auto readAttrData =
        IO::DataBlock<std::string>::fromGeneric(readAttrGeneric);
    REQUIRE(readAttrData.shape.size() == 1);
    REQUIRE(readAttrData.data.size() == 2);
    REQUIRE(readAttrData.data == initial_data);

    // Attempt to create the same attribute without overwrite (should fail)
    REQUIRE(hdf5io.createAttribute(new_data, groupPath, attrName, false)
            == Status::Failure);

    // Overwrite the attribute
    REQUIRE(hdf5io.createAttribute(new_data, groupPath, attrName, true)
            == Status::Success);
    REQUIRE(hdf5io.attributeExists(attrPath));

    // Read the attribute and verify the attribute data
    auto readAttrGenericNew = hdf5io.readAttribute(attrPath);
    auto readAttrDataNew =
        IO::DataBlock<std::string>::fromGeneric(readAttrGenericNew);
    REQUIRE(readAttrDataNew.shape.size() == 1);
    REQUIRE(readAttrDataNew.data.size() == 3);
    REQUIRE(readAttrDataNew.data == new_data);
  }

  // soft link
  SECTION("link")
  {
    // Test bad link creation
    Status status = hdf5io.createLink("/bad_link", "missing_data");
    REQUIRE(status == Status::Failure);
    // Test successful link creation
    Status status2 = hdf5io.createLink("/good_link", "/");
    REQUIRE(status2 == Status::Success);
    REQUIRE(hdf5io.objectExists("/good_link"));
  }

  // reference attribute tests
  SECTION("reference")
  {
    // Create target objects that we'll reference
    hdf5io.createGroup("/referenceTargetGroup");
    auto referenceConfig =
        IO::ArrayDataSetConfig(BaseDataType::I32, SizeArray {3}, SizeArray {3});
    hdf5io.createArrayDataSet(referenceConfig, "/referenceTargetDataset");

    // Test reference to a group
    SECTION("reference to group")
    {
      hdf5io.createReferenceAttribute(
          "/referenceTargetGroup", "/data", "groupRefAttr");
      REQUIRE(hdf5io.attributeExists("/data/groupRefAttr"));

      std::string resolvedPath =
          hdf5io.readReferenceAttribute("/data/groupRefAttr");
      REQUIRE(resolvedPath == "/referenceTargetGroup");
    }

    // Test reference to a dataset
    SECTION("reference to dataset")
    {
      hdf5io.createReferenceAttribute(
          "/referenceTargetDataset", "/data", "datasetRefAttr");
      REQUIRE(hdf5io.attributeExists("/data/datasetRefAttr"));

      std::string resolvedPath =
          hdf5io.readReferenceAttribute("/data/datasetRefAttr");
      REQUIRE(resolvedPath == "/referenceTargetDataset");
    }

    // Test reading non-existent reference attribute
    SECTION("non-existent reference attribute")
    {
      REQUIRE_THROWS_AS(
          hdf5io.readReferenceAttribute("/data/nonExistentRefAttr"),
          std::invalid_argument);
    }

    // Test reading an attribute that is not a reference attribute
    SECTION("non-reference attribute")
    {
      const int data = 1;
      hdf5io.createAttribute(BaseDataType::I32, &data, "/data", "intAttr");
      REQUIRE_THROWS_AS(hdf5io.readReferenceAttribute("/data/intAttr"),
                        std::invalid_argument);
    }
  }

  // close file
  hdf5io.close();
}

TEST_CASE("HDF5IO; SWMR mode", "[hdf5io]")
{
  SECTION("useSWMRMODE")
  {
    // create and open file
    std::string path = getTestFilePath("testSWMRmodeEnable.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // add a dataset
    std::vector<int> testData = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    std::string dataPath = "/data";
    SizeType numBlocks = 3;
    SizeType numSamples = testData.size();
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);

    // try to read the file before starting SWMR mode
    std::string command = executablePath + " " + path + " " + dataPath;
    std::cout << "Executing command: " << command << std::endl;

    int retPreSWMREnabled = std::system(command.c_str());
    REQUIRE(retPreSWMREnabled
            != 0);  // process should fail if SWMR mode is not enabled

    // start recording, check that objects cannot be modified
    Status status = hdf5io->startRecording();
    REQUIRE(status == Status::Success);
    REQUIRE(hdf5io->canModifyObjects() == false);

    // Try to read the file after starting SWMR mode
    std::promise<int> promise;
    std::future<int> future = promise.get_future();
    std::thread readerThread(
        [](const std::string& cmd, std::promise<int> p)
        {
#ifdef _WIN32
          // required on Windows to allow writer process to access file
          _putenv_s("HDF5_USE_FILE_LOCKING", "FALSE");
#endif
          int ret = std::system(cmd.c_str());
          p.set_value(ret);
        },
        command,
        std::move(promise));

    // write to file
    for (SizeType b = 0; b <= numBlocks; b++) {
      // write data block and flush to file
      SizeArray dataShape = {numSamples};
      dataset->writeDataBlock(dataShape, BaseDataType::I32, &testData[0]);
      H5Dflush(static_cast<IO::HDF5::HDF5RecordingData*>(dataset.get())
                   ->getDataSet()
                   ->getId());

      // update test data values
      for (size_t i = 0; i < testData.size(); ++i) {
        testData[i] += static_cast<int>(testData.size());
      }

      // pause to simulate streaming
      std::this_thread::sleep_for(
          std::chrono::seconds(1));  // Simulate real-time data streaming
    }

    // wait for reader to finish and close file
    readerThread.join();
    int retSWMREnabled = future.get();
    REQUIRE(retSWMREnabled == 0);  // process should succeed if data was written
                                   // and read successfully

    // test flush data to disk
    REQUIRE(hdf5io->flush() == Status::Success);

    // stop recording, check that file is closed and recording cannot be
    // restarted
    status = hdf5io->stopRecording();
    REQUIRE(hdf5io->isOpen() == false);
    REQUIRE(hdf5io->startRecording() == Status::Failure);
  }

  SECTION("disableSWMRMode")
  {
    // create and open file with SWMR mode disabled
    std::string path = getTestFilePath("testSWMRmodeDisable.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // add a dataset
    std::vector<int> testData = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    std::string dataPath = "/data";
    SizeType numBlocks = 3;
    SizeType numSamples = testData.size();
    IO::ArrayDataSetConfig datasetConfig {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(datasetConfig, dataPath);

    // start recording with SWMR mode disabled, check that can still modify
    // objects
    Status status = hdf5io->startRecording(true);
    REQUIRE(status == Status::Success);
    REQUIRE(hdf5io->canModifyObjects() == true);

    // write to file
    for (SizeType b = 0; b <= numBlocks; b++) {
      // write data block and flush to file
      SizeArray dataShape = {numSamples};
      dataset->writeDataBlock(dataShape, BaseDataType::I32, &testData[0]);
      H5Dflush(static_cast<IO::HDF5::HDF5RecordingData*>(dataset.get())
                   ->getDataSet()
                   ->getId());

      // update test data values
      for (size_t i = 0; i < testData.size(); ++i) {
        testData[i] += static_cast<int>(testData.size());
      }
    }

    // stop recording, check that file is still open and recording can be
    // restarted
    status = hdf5io->stopRecording();
    REQUIRE(status == Status::Success);
    REQUIRE(hdf5io->isOpen() == true);

    // restart recording and write to a dataset
    Status statusRestart = hdf5io->startRecording(true);
    REQUIRE(statusRestart == Status::Success);

    std::string dataPathPostRestart = "/dataPostRestart/data";
    hdf5io->createGroup("/dataPostRestart");
    IO::ArrayDataSetConfig configPostRestart {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    std::unique_ptr<BaseRecordingData> datasetPostRestart =
        hdf5io->createArrayDataSet(configPostRestart, dataPathPostRestart);

    for (SizeType b = 0; b <= numBlocks; b++) {
      // write data block and flush to file
      SizeArray dataShape = {numSamples};
      datasetPostRestart->writeDataBlock(
          dataShape, BaseDataType::I32, &testData[0]);
      H5Dflush(
          static_cast<IO::HDF5::HDF5RecordingData*>(datasetPostRestart.get())
              ->getDataSet()
              ->getId());
    }

    hdf5io->close();
  }
}

TEST_CASE("getH5ObjectType", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("test_getH5ObjectType.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  SECTION("group")
  {
    hdf5io.createGroup("/group");
    REQUIRE(hdf5io.getH5ObjectType("/group") == H5O_TYPE_GROUP);
  }

  SECTION("dataset")
  {
    std::string dataPath = "/dataset";
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config, dataPath);
    REQUIRE(hdf5io.getH5ObjectType(dataPath) == H5O_TYPE_DATASET);
  }

  SECTION("non_existent_object")
  {
    REQUIRE(hdf5io.getH5ObjectType("/non_existent") == H5O_TYPE_UNKNOWN);
  }

  // close file
  hdf5io.close();
}

TEST_CASE("getNativeType", "[hdf5io]")
{
  SECTION("Integer Types")
  {
    // Test for T_I8
    IO::BaseDataType typeI8(IO::BaseDataType::T_I8, 1);
    H5::DataType nativeTypeI8 = IO::HDF5::HDF5IO::getNativeType(typeI8);
    REQUIRE(nativeTypeI8.getId() == H5::PredType::NATIVE_INT8.getId());

    // Test for T_I16
    IO::BaseDataType typeI16(IO::BaseDataType::T_I16, 1);
    H5::DataType nativeTypeI16 = IO::HDF5::HDF5IO::getNativeType(typeI16);
    REQUIRE(nativeTypeI16.getId() == H5::PredType::NATIVE_INT16.getId());

    // Test for T_I32
    IO::BaseDataType typeI32(IO::BaseDataType::T_I32, 1);
    H5::DataType nativeTypeI32 = IO::HDF5::HDF5IO::getNativeType(typeI32);
    REQUIRE(nativeTypeI32.getId() == H5::PredType::NATIVE_INT32.getId());

    // Test for T_I64
    IO::BaseDataType typeI64(IO::BaseDataType::T_I64, 1);
    H5::DataType nativeTypeI64 = IO::HDF5::HDF5IO::getNativeType(typeI64);
    REQUIRE(nativeTypeI64.getId() == H5::PredType::NATIVE_INT64.getId());

    // Test for T_U8
    IO::BaseDataType typeU8(IO::BaseDataType::T_U8, 1);
    H5::DataType nativeTypeU8 = IO::HDF5::HDF5IO::getNativeType(typeU8);
    REQUIRE(nativeTypeU8.getId() == H5::PredType::NATIVE_UINT8.getId());

    // Test for T_U16
    IO::BaseDataType typeU16(IO::BaseDataType::T_U16, 1);
    H5::DataType nativeTypeU16 = IO::HDF5::HDF5IO::getNativeType(typeU16);
    REQUIRE(nativeTypeU16.getId() == H5::PredType::NATIVE_UINT16.getId());

    // Test for T_U32
    IO::BaseDataType typeU32(IO::BaseDataType::T_U32, 1);
    H5::DataType nativeTypeU32 = IO::HDF5::HDF5IO::getNativeType(typeU32);
    REQUIRE(nativeTypeU32.getId() == H5::PredType::NATIVE_UINT32.getId());

    // Test for T_U64
    IO::BaseDataType typeU64(IO::BaseDataType::T_U64, 1);
    H5::DataType nativeTypeU64 = IO::HDF5::HDF5IO::getNativeType(typeU64);
    REQUIRE(nativeTypeU64.getId() == H5::PredType::NATIVE_UINT64.getId());
  }

  SECTION("Floating Point Types")
  {
    // Test for T_F32
    IO::BaseDataType typeF32(IO::BaseDataType::T_F32, 1);
    H5::DataType nativeTypeF32 = IO::HDF5::HDF5IO::getNativeType(typeF32);
    REQUIRE(nativeTypeF32.getId() == H5::PredType::NATIVE_FLOAT.getId());

    // Test for T_F64
    IO::BaseDataType typeF64(IO::BaseDataType::T_F64, 1);
    H5::DataType nativeTypeF64 = IO::HDF5::HDF5IO::getNativeType(typeF64);
    REQUIRE(nativeTypeF64.getId() == H5::PredType::NATIVE_DOUBLE.getId());
  }

  SECTION("String Types")
  {
    // Test for T_STR
    IO::BaseDataType typeSTR(IO::BaseDataType::T_STR, 256);
    H5::DataType nativeTypeSTR = IO::HDF5::HDF5IO::getNativeType(typeSTR);
    REQUIRE(nativeTypeSTR.getSize()
            == H5::StrType(H5::PredType::C_S1, 256).getSize());
    REQUIRE(H5Tget_cset(nativeTypeSTR.getId()) == H5T_CSET_UTF8);

    // Test for V_STR
    IO::BaseDataType typeVSTR(IO::BaseDataType::V_STR, 1);
    H5::DataType nativeTypeVSTR = IO::HDF5::HDF5IO::getNativeType(typeVSTR);
    REQUIRE(nativeTypeVSTR.getSize()
            == H5::StrType(H5::PredType::C_S1, H5T_VARIABLE).getSize());
    REQUIRE(H5Tget_cset(nativeTypeVSTR.getId()) == H5T_CSET_UTF8);
  }

  SECTION("Array Types")
  {
    // Test for array types
    IO::BaseDataType typeArray(IO::BaseDataType::T_I32, 5);
    H5::DataType nativeTypeArray = IO::HDF5::HDF5IO::getNativeType(typeArray);
    hsize_t size = 5;
    H5::ArrayType expectedArrayType(H5::PredType::NATIVE_INT32, 1, &size);
    REQUIRE(nativeTypeArray.getSize() == expectedArrayType.getSize());
  }
}

TEST_CASE("getNativeNumericTypeId", "[hdf5io]")
{
  SECTION("Numeric types match getNativeType")
  {
    const std::vector<IO::BaseDataType::Type> types = {IO::BaseDataType::T_I8,
                                                       IO::BaseDataType::T_I16,
                                                       IO::BaseDataType::T_I32,
                                                       IO::BaseDataType::T_I64,
                                                       IO::BaseDataType::T_U8,
                                                       IO::BaseDataType::T_U16,
                                                       IO::BaseDataType::T_U32,
                                                       IO::BaseDataType::T_U64,
                                                       IO::BaseDataType::T_F32,
                                                       IO::BaseDataType::T_F64};
    for (const auto t : types) {
      IO::BaseDataType type(t, 1);
      hid_t id = IO::HDF5::HDF5IO::getNativeNumericTypeId(type);
      REQUIRE(id != H5I_INVALID_HID);
      // getNativeType returns a copy of the type with its own ID
      REQUIRE(H5Tequal(id, IO::HDF5::HDF5IO::getNativeType(type).getId()) > 0);
    }
  }

  SECTION("Strings and array types have no native type ID")
  {
    REQUIRE(IO::HDF5::HDF5IO::getNativeNumericTypeId(
                IO::BaseDataType(IO::BaseDataType::T_STR, 256))
            == H5I_INVALID_HID);
    REQUIRE(IO::HDF5::HDF5IO::getNativeNumericTypeId(
                IO::BaseDataType(IO::BaseDataType::V_STR, 1))
            == H5I_INVALID_HID);
    REQUIRE(IO::HDF5::HDF5IO::getNativeNumericTypeId(
                IO::BaseDataType(IO::BaseDataType::T_I32, 5))
            == H5I_INVALID_HID);
  }
}

TEST_CASE("getH5Type", "[hdf5io]")
{
  SECTION("Integer Types")
  {
    // Test for T_I8
    IO::BaseDataType typeI8(IO::BaseDataType::T_I8, 1);
    H5::DataType h5TypeI8 = IO::HDF5::HDF5IO::getH5Type(typeI8);
    REQUIRE(h5TypeI8.getSize() == H5::PredType::STD_I8LE.getSize());

    // Test for T_I16
    IO::BaseDataType typeI16(IO::BaseDataType::T_I16, 1);
    H5::DataType h5TypeI16 = IO::HDF5::HDF5IO::getH5Type(typeI16);
    REQUIRE(h5TypeI16.getSize() == H5::PredType::STD_I16LE.getSize());

    // Test for T_I32
    IO::BaseDataType typeI32(IO::BaseDataType::T_I32, 1);
    H5::DataType h5TypeI32 = IO::HDF5::HDF5IO::getH5Type(typeI32);
    REQUIRE(h5TypeI32.getSize() == H5::PredType::STD_I32LE.getSize());

    // Test for T_I64
    IO::BaseDataType typeI64(IO::BaseDataType::T_I64, 1);
    H5::DataType h5TypeI64 = IO::HDF5::HDF5IO::getH5Type(typeI64);
    REQUIRE(h5TypeI64.getSize() == H5::PredType::STD_I64LE.getSize());

    // Test for T_U8
    IO::BaseDataType typeU8(IO::BaseDataType::T_U8, 1);
    H5::DataType h5TypeU8 = IO::HDF5::HDF5IO::getH5Type(typeU8);
    REQUIRE(h5TypeU8.getSize() == H5::PredType::STD_U8LE.getSize());

    // Test for T_U16
    IO::BaseDataType typeU16(IO::BaseDataType::T_U16, 1);
    H5::DataType h5TypeU16 = IO::HDF5::HDF5IO::getH5Type(typeU16);
    REQUIRE(h5TypeU16.getSize() == H5::PredType::STD_U16LE.getSize());

    // Test for T_U32
    IO::BaseDataType typeU32(IO::BaseDataType::T_U32, 1);
    H5::DataType h5TypeU32 = IO::HDF5::HDF5IO::getH5Type(typeU32);
    REQUIRE(h5TypeU32.getSize() == H5::PredType::STD_U32LE.getSize());

    // Test for T_U64
    IO::BaseDataType typeU64(IO::BaseDataType::T_U64, 1);
    H5::DataType h5TypeU64 = IO::HDF5::HDF5IO::getH5Type(typeU64);
    REQUIRE(h5TypeU64.getSize() == H5::PredType::STD_U64LE.getSize());
  }

  SECTION("Floating Point Types")
  {
    // Test for T_F32
    IO::BaseDataType typeF32(IO::BaseDataType::T_F32, 1);
    H5::DataType h5TypeF32 = IO::HDF5::HDF5IO::getH5Type(typeF32);
    REQUIRE(h5TypeF32.getSize() == H5::PredType::IEEE_F32LE.getSize());

    // Test for T_F64
    IO::BaseDataType typeF64(IO::BaseDataType::T_F64, 1);
    H5::DataType h5TypeF64 = IO::HDF5::HDF5IO::getH5Type(typeF64);
    REQUIRE(h5TypeF64.getSize() == H5::PredType::IEEE_F64LE.getSize());
  }

  SECTION("String Types")
  {
    // Test for T_STR
    IO::BaseDataType typeSTR(IO::BaseDataType::T_STR, 256);
    H5::DataType h5TypeSTR = IO::HDF5::HDF5IO::getH5Type(typeSTR);
    REQUIRE(h5TypeSTR.getSize()
            == H5::StrType(H5::PredType::C_S1, 256).getSize());
    REQUIRE(H5Tget_cset(h5TypeSTR.getId()) == H5T_CSET_UTF8);

    // Test for V_STR
    IO::BaseDataType typeVSTR(IO::BaseDataType::V_STR, 1);
    H5::DataType h5TypeVSTR = IO::HDF5::HDF5IO::getH5Type(typeVSTR);
    REQUIRE(h5TypeVSTR.getSize()
            == H5::StrType(H5::PredType::C_S1, H5T_VARIABLE).getSize());
    REQUIRE(H5Tget_cset(h5TypeVSTR.getId()) == H5T_CSET_UTF8);
  }

  SECTION("Array Types")
  {
    // Test for array types
    IO::BaseDataType typeArray(IO::BaseDataType::T_I32, 5);
    H5::DataType h5TypeArray = IO::HDF5::HDF5IO::getH5Type(typeArray);
    hsize_t size = 5;
    H5::ArrayType expectedArrayType(H5::PredType::STD_I32LE, 1, &size);
    REQUIRE(h5TypeArray.getSize() == expectedArrayType.getSize());
    REQUIRE(h5TypeArray.getClass() == H5T_ARRAY);

    // all numeric types, including float32, are stored as arrays of typeSize
    // values
    for (const auto& type : {IO::BaseDataType::T_I16,
                             IO::BaseDataType::T_F32,
                             IO::BaseDataType::T_F64})
    {
      H5::DataType h5Type =
          IO::HDF5::HDF5IO::getH5Type(IO::BaseDataType(type, 3));
      REQUIRE(h5Type.getClass() == H5T_ARRAY);
      REQUIRE(h5Type.getSize()
              == 3
                  * IO::HDF5::HDF5IO::getH5Type(IO::BaseDataType(type, 1))
                        .getSize());
    }
  }
}

TEST_CASE("getBaseDataType of array types", "[hdf5io]")
{
  // the typeSize is the number of values per element
  hsize_t size = 5;
  REQUIRE(IO::HDF5::HDF5IO::getBaseDataType(
              H5::ArrayType(H5::PredType::NATIVE_INT32, 1, &size))
          == IO::BaseDataType(IO::BaseDataType::T_I32, 5));
  size = 3;
  REQUIRE(IO::HDF5::HDF5IO::getBaseDataType(
              H5::ArrayType(H5::PredType::NATIVE_FLOAT, 1, &size))
          == IO::BaseDataType(IO::BaseDataType::T_F32, 3));
  hsize_t dims[2] = {2, 3};
  REQUIRE(IO::HDF5::HDF5IO::getBaseDataType(
              H5::ArrayType(H5::PredType::NATIVE_DOUBLE, 2, dims))
          == IO::BaseDataType(IO::BaseDataType::T_F64, 6));
}

TEST_CASE("HDF5IO; array-valued float32 dataset", "[hdf5io]")
{
  const std::string filename = getTestFilePath("testArrayValuedFloat32.h5");
  const IO::BaseDataType type(IO::BaseDataType::T_F32, 3);
  const std::vector<float> values = {
      0.5f, 1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6.5f, 7.5f, 8.5f, 9.5f, 10.5f, 11.5f};
  {
    IO::HDF5::HDF5IO hdf5io(filename);
    REQUIRE(hdf5io.open() == Status::Success);
    auto dataset = hdf5io.createArrayDataSet(
        IO::ArrayDataSetConfig(type, SizeArray {4}, SizeArray {4}), "/data");
    REQUIRE(dataset != nullptr);
    REQUIRE(dataset->writeDataBlock({4}, {0}, type, values.data())
            == Status::Success);
    REQUIRE(hdf5io.getStorageObjectDataType("/data") == type);
    hdf5io.close();
  }

  // the file stores 4 elements of 3 float32 values each
  H5::H5File file(filename, H5F_ACC_RDONLY);
  H5::DataSet dataset = file.openDataSet("/data");
  REQUIRE(dataset.getDataType().getClass() == H5T_ARRAY);
  hsize_t size = 3;
  std::vector<float> read(values.size());
  dataset.read(read.data(),
               H5::ArrayType(H5::PredType::NATIVE_FLOAT, 1, &size));
  REQUIRE(read == values);
}

TEST_CASE("objectExists", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("test_objectExists.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  SECTION("existing group")
  {
    hdf5io.createGroup("/existingGroup");
    REQUIRE(hdf5io.objectExists("/existingGroup") == true);
  }

  SECTION("non-existing group")
  {
    REQUIRE(hdf5io.objectExists("/nonExistingGroup") == false);
  }

  SECTION("existing dataset")
  {
    std::string dataPath = "/existingDataset";
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config, dataPath);
    REQUIRE(hdf5io.objectExists(dataPath) == true);
  }

  SECTION("non-existing dataset")
  {
    REQUIRE(hdf5io.objectExists("/nonExistingDataset") == false);
  }

  SECTION("existing attribute")
  {
    hdf5io.createGroup("/groupWithAttribute");
    const int data = 1;
    hdf5io.createAttribute(
        BaseDataType::I32, &data, "/groupWithAttribute", "existingAttribute");
    REQUIRE(hdf5io.attributeExists("/groupWithAttribute/existingAttribute")
            == true);
  }

  SECTION("non-existing attribute")
  {
    REQUIRE(hdf5io.attributeExists("/groupWithAttribute/nonExistingAttribute")
            == false);
  }

  // close file
  hdf5io.close();
}

TEST_CASE("HDF5IOI::attributeExists", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("test_attributeExists.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  hdf5io.createGroup("/data");

  SECTION("existing attribute")
  {
    const int data = 1;
    hdf5io.createAttribute(
        BaseDataType::I32, &data, "/data", "existingAttribute");
    REQUIRE(hdf5io.attributeExists("/data/existingAttribute") == true);
  }

  SECTION("non-existing attribute")
  {
    REQUIRE(hdf5io.attributeExists("/data/nonExistingAttribute") == false);
  }

  SECTION("existing string attribute")
  {
    const std::string data = "test_string";
    hdf5io.createAttribute(data, "/data", "existingStringAttribute");
    REQUIRE(hdf5io.attributeExists("/data/existingStringAttribute") == true);
  }

  SECTION("existing string array attribute")
  {
    const std::vector<std::string> data = {"str1", "str2", "str3"};
    hdf5io.createAttribute(data, "/data", "existingStringArrayAttribute");
    REQUIRE(hdf5io.attributeExists("/data/existingStringArrayAttribute")
            == true);
  }

  SECTION("existing reference attribute")
  {
    hdf5io.createGroup("/referenceTarget");
    hdf5io.createReferenceAttribute(
        "/referenceTarget", "/data", "existingReferenceAttribute");
    REQUIRE(hdf5io.attributeExists("/data/existingReferenceAttribute") == true);
  }

  // close file
  hdf5io.close();
}

TEST_CASE("getStorageObjectType", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("test_getStorageObjectType.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  SECTION("group")
  {
    hdf5io.createGroup("/testGroup");
    REQUIRE(hdf5io.getStorageObjectType("/testGroup")
            == StorageObjectType::Group);
  }

  SECTION("dataset")
  {
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config, "/testDataset");
    REQUIRE(hdf5io.getStorageObjectType("/testDataset")
            == StorageObjectType::Dataset);
  }

  SECTION("attribute")
  {
    hdf5io.createGroup("/groupWithAttribute");
    const int data = 1;
    hdf5io.createAttribute(
        BaseDataType::I32, &data, "/groupWithAttribute", "testAttribute");
    REQUIRE(hdf5io.getStorageObjectType("/groupWithAttribute/testAttribute")
            == StorageObjectType::Attribute);
  }

  SECTION("non-existing object")
  {
    REQUIRE(hdf5io.getStorageObjectType("/nonExistingObject")
            == StorageObjectType::Undefined);
  }

  SECTION("link to group")
  {
    hdf5io.createGroup("/originalGroup");
    hdf5io.createLink("/linkToGroup", "/originalGroup");
    REQUIRE(hdf5io.getStorageObjectType("/linkToGroup")
            == StorageObjectType::Group);
  }

  SECTION("link to dataset")
  {
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    hdf5io.createArrayDataSet(config, "/originalDataset");
    hdf5io.createLink("/linkToDataset", "/originalDataset");
    REQUIRE(hdf5io.getStorageObjectType("/linkToDataset")
            == StorageObjectType::Dataset);
  }

  // close file
  hdf5io.close();
}

TEST_CASE("readAttribute", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("test_readAttribute.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  hdf5io.createGroup("/data");

  SECTION("read integer attribute")
  {
    const int32_t writeData = 42;
    hdf5io.createAttribute(
        BaseDataType::I32, &writeData, "/data", "intAttribute");
    auto readDataGeneric = hdf5io.readAttribute("/data/intAttribute");
    auto readData = IO::DataBlock<int32_t>::fromGeneric(readDataGeneric);

    REQUIRE(readData.shape.empty());  // Scalar attribute
    REQUIRE(readData.data.size() == 1);
    REQUIRE(readData.data[0] == writeData);
  }

  SECTION("read float attribute")
  {
    const float writeData = 3.14f;
    hdf5io.createAttribute(
        BaseDataType::F32, &writeData, "/data", "floatAttribute");
    auto readDataGeneric = hdf5io.readAttribute("/data/floatAttribute");
    auto readData = IO::DataBlock<float>::fromGeneric(readDataGeneric);

    REQUIRE(readData.shape.empty());  // Scalar attribute
    REQUIRE(readData.data.size() == 1);
    REQUIRE(readData.data[0] == Catch::Approx(writeData).epsilon(0.001));
  }

  SECTION("read string attribute")
  {
    const std::string writeData = "test_string";
    hdf5io.createAttribute(writeData, "/data", "stringAttribute");
    auto readDataGeneric = hdf5io.readAttribute("/data/stringAttribute");
    auto readData = IO::DataBlock<std::string>::fromGeneric(readDataGeneric);

    REQUIRE(readData.shape.empty());  // Scalar attribute
    REQUIRE(readData.data.size() == 1);
    REQUIRE(readData.data[0] == writeData);
  }

  SECTION("read integer array attribute")
  {
    const int32_t writeData[] = {1, 2, 3, 4, 5};
    const int dataSize = sizeof(writeData) / sizeof(writeData[0]);
    hdf5io.createAttribute(
        BaseDataType::I32, writeData, "/data", "intArrayAttribute", dataSize);
    auto readDataGeneric = hdf5io.readAttribute("/data/intArrayAttribute");
    auto readData = IO::DataBlock<int32_t>::fromGeneric(readDataGeneric);

    REQUIRE(readData.shape.size() == 1);  // 1D array attribute
    REQUIRE(readData.shape[0] == dataSize);
    REQUIRE(readData.data.size() == dataSize);
    for (SizeType i = 0; i < dataSize; ++i) {
      REQUIRE(readData.data[i] == writeData[i]);
    }
  }

  SECTION("read double attribute")
  {
    const double writeData = 2.718;
    hdf5io.createAttribute(
        BaseDataType::F64, &writeData, "/data", "doubleAttribute");
    auto readDataGeneric = hdf5io.readAttribute("/data/doubleAttribute");
    auto readData = IO::DataBlock<double>::fromGeneric(readDataGeneric);

    REQUIRE(readData.shape.empty());  // Scalar attribute
    REQUIRE(readData.data.size() == 1);
    REQUIRE(readData.data[0] == Catch::Approx(writeData).epsilon(0.001));
  }

  SECTION("read string array attribute")
  {
    const std::vector<std::string> writeData = {"str1", "str2", "str3"};
    hdf5io.createAttribute(writeData, "/data", "stringArrayAttribute");
    auto readDataGeneric = hdf5io.readAttribute("/data/stringArrayAttribute");
    auto readData = IO::DataBlock<std::string>::fromGeneric(readDataGeneric);

    REQUIRE(readData.shape.size() == 1);  // 1D array attribute
    REQUIRE(readData.shape[0] == writeData.size());
    REQUIRE(readData.data.size() == writeData.size());
    for (size_t i = 0; i < writeData.size(); ++i) {
      REQUIRE(readData.data[i] == writeData[i]);
    }
  }

  SECTION("read reference attribute")
  {
    // Create a target group to reference
    hdf5io.createGroup("/referenceTarget");

    // Create a reference attribute pointing to the target group
    hdf5io.createReferenceAttribute(
        "/referenceTarget", "/data", "referenceAttribute");

    // Read the reference attribute
    auto readDataGeneric = hdf5io.readAttribute("/data/referenceAttribute");
    auto readData = IO::DataBlock<hobj_ref_t>::fromGeneric(readDataGeneric);

    REQUIRE(readData.shape.empty());  // Scalar attribute
    REQUIRE(readData.data.size() == 1);

    // Verify the reference points to the correct target group
    H5::H5File file(hdf5io.getFileName(), H5F_ACC_RDONLY);
    hid_t file_id = file.getId();
    hid_t ref_group_id =
        H5Rdereference2(file_id, H5P_DEFAULT, H5R_OBJECT, &readData.data[0]);

    // Check if the dereferenced ID is valid
    REQUIRE(ref_group_id >= 0);

    H5::Group refGroup(ref_group_id);
    H5::Group targetGroup(file.openGroup("/referenceTarget"));

    // Compare the paths to ensure the reference points to the correct group
    std::string refPath = refGroup.getObjName();
    std::string targetPath = targetGroup.getObjName();
    REQUIRE(refPath == targetPath);

    // Close the dereferenced group ID
    H5Gclose(ref_group_id);
  }

  SECTION("read attribute from dataset")
  {
    // Define the dimensions and chunking for the dataset
    SizeArray dims = {10};
    SizeArray chunking = {10};

    // Create the dataset using createArrayDataSet
    IO::ArrayDataSetConfig config {BaseDataType::I32, dims, chunking};
    auto dataset = hdf5io.createArrayDataSet(config, "/data/dataset");

    // Define and create the attribute
    const int32_t writeData = 123;
    hdf5io.createAttribute(
        BaseDataType::I32, &writeData, "/data/dataset", "datasetAttribute");

    // Read the attribute
    auto readDataGeneric =
        hdf5io.readAttribute("/data/dataset/datasetAttribute");
    auto readData = IO::DataBlock<int32_t>::fromGeneric(readDataGeneric);

    // Verify the attribute data
    REQUIRE(readData.shape.empty());  // Scalar attribute
    REQUIRE(readData.data.size() == 1);
    REQUIRE(readData.data[0] == writeData);
  }

  SECTION("read non-existent attribute")
  {
    REQUIRE_THROWS_AS(hdf5io.readAttribute("/data/nonExistentAttribute"),
                      std::invalid_argument);
  }

  SECTION("read attribute from invalid path")
  {
    REQUIRE_THROWS_AS(hdf5io.readAttribute("/invalidPath/attribute"),
                      std::invalid_argument);
  }

  // close file
  hdf5io.close();
}

TEST_CASE("HDF5IO; read dataset", "[hdf5io]")
{
  std::vector<int32_t> testData = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

  SECTION("read 1D data block of a 1D dataset")
  {
    // open file
    std::string path = getTestFilePath("test_Read1DData1DDataset.h5");
    std::shared_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_shared<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Set up test data
    std::string dataPath = "/1DData1DDataset";
    SizeType numSamples = 10;

    // Create HDF5RecordingData object and dataset
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {0}, SizeArray {1}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);

    // Write data block
    SizeArray dataShape = {numSamples};
    SizeArray positionOffset = {0};
    dataset->writeDataBlock(
        dataShape, positionOffset, BaseDataType::I32, &testData[0]);

    // Confirm using HDF5IO readDataset that the data is correct
    auto readData = hdf5io->readDataset(dataPath);
    REQUIRE(readData.shape[0] == 10);
    auto readDataTyped = DataBlock<int32_t>::fromGeneric(readData);
    REQUIRE(readDataTyped.shape[0] == 10);
    REQUIRE(readDataTyped.data == testData);

    // Confirm using lazy read as well
    auto readDataWrapper = std::make_unique<
        ReadDataWrapper<AQNWB::Types::StorageObjectType::Dataset, int32_t>>(
        hdf5io, dataPath);
    auto preReadShape = readDataWrapper->getShape();
    REQUIRE(readDataWrapper->getNumDimensions() == 1);
    REQUIRE(preReadShape.size() == 1);
    REQUIRE(preReadShape[0] == 10);
    auto readDataGeneric = readDataWrapper->valuesGeneric();
    REQUIRE(readDataGeneric.shape[0] == 10);
    auto readDataTypedV2 = readDataWrapper->values();
    REQUIRE(readDataTypedV2.shape[0] == 10);
    REQUIRE(readDataTypedV2.data == testData);

    hdf5io->close();
  }

  SECTION("read 2D dataset")
  {
    // open file
    std::string path = getTestFilePath("test_Read2DData2DDataset.h5");
    std::shared_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_shared<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Set up test data
    std::string dataPath = "/2DData2DDataset";
    SizeType numRows = 2, numCols = 5;
    std::vector<int32_t> testData2D = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    // Create HDF5RecordingData object and dataset
    IO::ArrayDataSetConfig config {
        BaseDataType::I32, SizeArray {numRows, numCols}, SizeArray {0, 0}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);

    // Write data block
    SizeArray dataShape = {numRows, numCols};
    SizeArray positionOffset = {0, 0};
    dataset->writeDataBlock(
        dataShape, positionOffset, BaseDataType::I32, testData2D.data());

    // Confirm using HDF5IO readDataset that the data is correct
    auto readData = hdf5io->readDataset(dataPath);
    REQUIRE(readData.shape[0] == numRows);
    REQUIRE(readData.shape[1] == numCols);
    auto readDataTyped = DataBlock<int32_t>::fromGeneric(readData);
    REQUIRE(readDataTyped.shape[0] == numRows);
    REQUIRE(readDataTyped.shape[1] == numCols);
    REQUIRE(readDataTyped.data == testData2D);

    hdf5io->close();
  }

  SECTION("read dataset with different data types")
  {
    // open file
    std::string path = getTestFilePath("test_ReadDifferentDataTypes.h5");
    std::shared_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_shared<IO::HDF5::HDF5IO>(path);
    hdf5io->open();
    Status writeStatus;

    // Set up test data for float
    std::string floatDataPath = "/FloatDataset";
    std::vector<float> testDataFloat = {1.1f, 2.2f, 3.3f, 4.4f, 5.5f};

    // Create HDF5RecordingData object and dataset for float
    IO::ArrayDataSetConfig floatConfig {
        BaseDataType::F32, SizeArray {5}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> floatDataset =
        hdf5io->createArrayDataSet(floatConfig, floatDataPath);

    // Write float data block
    SizeArray floatDataShape = {5};
    SizeArray floatPositionOffset = {0};
    writeStatus = floatDataset->writeDataBlock(floatDataShape,
                                               floatPositionOffset,
                                               BaseDataType::F32,
                                               testDataFloat.data());
    REQUIRE(writeStatus == Status::Success);

    // Confirm using HDF5IO readDataset that the float data is correct
    auto readFloatData = hdf5io->readDataset(floatDataPath);
    REQUIRE(readFloatData.shape[0] == 5);
    auto readFloatDataTyped = DataBlock<float>::fromGeneric(readFloatData);
    REQUIRE(readFloatDataTyped.shape[0] == 5);
    REQUIRE(readFloatDataTyped.data == testDataFloat);

    // Set up test data for double
    std::string doubleDataPath = "/DoubleDataset";
    std::vector<double> testDataDouble = {1.1, 2.2, 3.3, 4.4, 5.5};

    // Create HDF5RecordingData object and dataset for double
    IO::ArrayDataSetConfig doubleConfig {
        BaseDataType::F64, SizeArray {5}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> doubleDataset =
        hdf5io->createArrayDataSet(doubleConfig, doubleDataPath);

    // Write double data block
    SizeArray doubleDataShape = {5};
    SizeArray doublePositionOffset = {0};
    writeStatus = doubleDataset->writeDataBlock(doubleDataShape,
                                                doublePositionOffset,
                                                BaseDataType::F64,
                                                testDataDouble.data());
    REQUIRE(writeStatus == Status::Success);

    // Confirm using HDF5IO readDataset that the double data is correct
    auto readDoubleData = hdf5io->readDataset(doubleDataPath);
    REQUIRE(readDoubleData.shape[0] == 5);
    auto readDoubleDataTyped = DataBlock<double>::fromGeneric(readDoubleData);
    REQUIRE(readDoubleDataTyped.shape[0] == 5);
    REQUIRE(readDoubleDataTyped.data == testDataDouble);

    // Set up test data for unsigned 8-bit integer
    std::string u8DataPath = "/U8Dataset";
    std::vector<uint8_t> testDataU8 = {1, 2, 3, 4, 5};

    // Create HDF5RecordingData object and dataset for unsigned 8-bit integer
    IO::ArrayDataSetConfig u8Config {
        BaseDataType::T_U8, SizeArray {5}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> u8Dataset =
        hdf5io->createArrayDataSet(u8Config, u8DataPath);

    // Write unsigned 8-bit integer data block
    SizeArray u8DataShape = {5};
    SizeArray u8PositionOffset = {0};
    writeStatus = u8Dataset->writeDataBlock(
        u8DataShape, u8PositionOffset, BaseDataType::T_U8, testDataU8.data());
    REQUIRE(writeStatus == Status::Success);

    // Confirm using HDF5IO readDataset that the unsigned 8-bit integer data is
    // correct
    auto readU8Data = hdf5io->readDataset(u8DataPath);
    REQUIRE(readU8Data.shape[0] == 5);
    auto readU8DataTyped = DataBlock<uint8_t>::fromGeneric(readU8Data);
    REQUIRE(readU8DataTyped.shape[0] == 5);
    REQUIRE(readU8DataTyped.data == testDataU8);

    // Set up test data for unsigned 16-bit integer
    std::string u16DataPath = "/U16Dataset";
    std::vector<uint16_t> testDataU16 = {1, 2, 3, 4, 5};

    // Create HDF5RecordingData object and dataset for unsigned 16-bit integer
    IO::ArrayDataSetConfig u16Config {
        BaseDataType::T_U16, SizeArray {5}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> u16Dataset =
        hdf5io->createArrayDataSet(u16Config, u16DataPath);

    // Write unsigned 16-bit integer data block
    SizeArray u16DataShape = {5};
    SizeArray u16PositionOffset = {0};
    writeStatus = u16Dataset->writeDataBlock(u16DataShape,
                                             u16PositionOffset,
                                             BaseDataType::T_U16,
                                             testDataU16.data());
    REQUIRE(writeStatus == Status::Success);

    // Confirm using HDF5IO readDataset that the unsigned 16-bit integer data is
    // correct
    auto readU16Data = hdf5io->readDataset(u16DataPath);
    REQUIRE(readU16Data.shape[0] == 5);
    auto readU16DataTyped = DataBlock<uint16_t>::fromGeneric(readU16Data);
    REQUIRE(readU16DataTyped.shape[0] == 5);
    REQUIRE(readU16DataTyped.data == testDataU16);

    // Set up test data for signed 8-bit integer
    std::string i8DataPath = "/I8Dataset";
    std::vector<int8_t> testDataI8 = {1, 2, 3, 4, 5};

    // Create HDF5RecordingData object and dataset for signed 8-bit integer
    IO::ArrayDataSetConfig i8Config {
        BaseDataType::T_I8, SizeArray {5}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> i8Dataset =
        hdf5io->createArrayDataSet(i8Config, i8DataPath);

    // Write signed 8-bit integer data block
    SizeArray i8DataShape = {5};
    SizeArray i8PositionOffset = {0};
    writeStatus = i8Dataset->writeDataBlock(
        i8DataShape, i8PositionOffset, BaseDataType::T_I8, testDataI8.data());
    REQUIRE(writeStatus == Status::Success);

    // Confirm using HDF5IO readDataset that the signed 8-bit integer data is
    // correct
    auto readI8Data = hdf5io->readDataset(i8DataPath);
    REQUIRE(readI8Data.shape[0] == 5);
    auto readI8DataTyped = DataBlock<int8_t>::fromGeneric(readI8Data);
    REQUIRE(readI8DataTyped.shape[0] == 5);
    REQUIRE(readI8DataTyped.data == testDataI8);

    // Set up test data for signed 16-bit integer
    std::string i16DataPath = "/I16Dataset";
    std::vector<int16_t> testDataI16 = {1, 2, 3, 4, 5};

    // Create HDF5RecordingData object and dataset for signed 16-bit integer
    IO::ArrayDataSetConfig i16Config {
        BaseDataType::T_I16, SizeArray {5}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> i16Dataset =
        hdf5io->createArrayDataSet(i16Config, i16DataPath);

    // Write signed 16-bit integer data block
    SizeArray i16DataShape = {5};
    SizeArray i16PositionOffset = {0};
    writeStatus = i16Dataset->writeDataBlock(i16DataShape,
                                             i16PositionOffset,
                                             BaseDataType::T_I16,
                                             testDataI16.data());
    REQUIRE(writeStatus == Status::Success);

    // Confirm using HDF5IO readDataset that the signed 16-bit integer data is
    // correct
    auto readI16Data = hdf5io->readDataset(i16DataPath);
    REQUIRE(readI16Data.shape[0] == 5);
    auto readI16DataTyped = DataBlock<int16_t>::fromGeneric(readI16Data);
    REQUIRE(readI16DataTyped.shape[0] == 5);
    REQUIRE(readI16DataTyped.data == testDataI16);

    // Set up test data for fixed-length string
    std::string strDataPath = "/StrDataset";
    std::vector<std::string> testDataStr = {"abc", "def", "ghi"};

    // Create HDF5RecordingData object and dataset for fixed-length string
    BaseDataType strType(BaseDataType::Type::T_STR,
                         3);  // Specify string length
    IO::ArrayDataSetConfig strConfig {strType, SizeArray {3}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> strDataset =
        hdf5io->createArrayDataSet(strConfig, strDataPath);

    // Write fixed-length string data block
    SizeArray strDataShape = {3};
    SizeArray strPositionOffset = {0};
    writeStatus = strDataset->writeDataBlock(
        strDataShape, strPositionOffset, strType, testDataStr);
    REQUIRE(writeStatus == Status::Success);

    // Confirm reading the fixed-length string data is correct
    auto readStrData = hdf5io->readDataset(strDataPath);
    REQUIRE(readStrData.shape[0] == 3);
    auto readStrDataTyped = DataBlock<std::string>::fromGeneric(readStrData);
    REQUIRE(readStrDataTyped.shape[0] == 3);
    REQUIRE(readStrDataTyped.data == testDataStr);

    {
      H5::H5File h5file(path, H5F_ACC_RDONLY);
      H5::DataSet dataset = h5file.openDataSet(strDataPath);
      H5::StrType stringType = dataset.getStrType();
      REQUIRE(stringType.getCset() == H5T_CSET_UTF8);
    }

    // Test writing and reading of variable length strings as datasets
    std::string vstrDataPath = "/VStrDataset";
    std::vector<std::string> testDataVStr = {"jkl", "mnop", "qrstu"};

    // Initialize BaseDataType for variable-length strings
    BaseDataType vstrType(BaseDataType::Type::V_STR,
                          0);  // 0 indicates variable length

    // Create HDF5RecordingData object and dataset for variable-length string
    IO::ArrayDataSetConfig vstrConfig {vstrType, SizeArray {3}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> vstrDataset =
        hdf5io->createArrayDataSet(vstrConfig, vstrDataPath);

    // Write variable-length string data block
    SizeArray vstrDataShape = {3};
    SizeArray vstrPositionOffset = {0};
    writeStatus =
        vstrDataset->writeDataBlock(vstrDataShape,
                                    vstrPositionOffset,
                                    vstrType,  // Pass the vstrType object
                                    testDataVStr);
    REQUIRE(writeStatus == Status::Success);

    // Confirm reading the variable-length string data is correct
    auto readVStrData = hdf5io->readDataset(vstrDataPath);
    REQUIRE(readVStrData.shape[0] == 3);
    auto readVStrDataTyped = DataBlock<std::string>::fromGeneric(readVStrData);
    REQUIRE(readVStrDataTyped.shape[0] == 3);
    REQUIRE(readVStrDataTyped.data == testDataVStr);

    {
      H5::H5File h5file(path, H5F_ACC_RDONLY);
      H5::DataSet dataset = h5file.openDataSet(vstrDataPath);
      H5::StrType stringType = dataset.getStrType();
      REQUIRE(stringType.getCset() == H5T_CSET_UTF8);
    }

    hdf5io->close();
  }

  SECTION("read empty string dataset")
  {
    // open file
    std::string path = getTestFilePath("test_ReadEmptyStringDataset.h5");
    std::shared_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_shared<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Set up test data for an unsupported type (e.g., string)
    std::string dataPath = "/EmptyStringdDataset";

    // Create HDF5RecordingData object and dataset for string
    BaseDataType vstrType(BaseDataType::Type::V_STR, 0);
    IO::ArrayDataSetConfig config {vstrType, SizeArray {3}, SizeArray {0}};
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, dataPath);
    REQUIRE(dataset != nullptr);

    // Attempt to read the dataset and verify that it returns empty data
    auto readVStrData = hdf5io->readDataset(dataPath);
    REQUIRE(readVStrData.shape[0] == 3);
    auto readVStrDataTyped = DataBlock<std::string>::fromGeneric(readVStrData);
    REQUIRE(readVStrDataTyped.data.size() == 3);
    REQUIRE(readVStrDataTyped.data[0].empty());
    REQUIRE(readVStrDataTyped.data[1].empty());
    REQUIRE(readVStrDataTyped.data[2].empty());

    hdf5io->close();
  }

  SECTION("read unsupported data type")
  {
    // open file
    std::string path = getTestFilePath("test_ReadUnsupportedDataType.h5");
    std::shared_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_shared<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Create a compound datatype
    H5::CompType compoundType(sizeof(double) * 2);
    compoundType.insertMember("real", 0, H5::PredType::NATIVE_DOUBLE);
    compoundType.insertMember(
        "imag", sizeof(double), H5::PredType::NATIVE_DOUBLE);

    // Create dataset with compound type directly using HDF5 C++ API
    H5::H5File file(path, H5F_ACC_RDWR);
    hsize_t dims[1] = {5};
    H5::DataSpace dataspace(1, dims);
    H5::DataSet dataset =
        file.createDataSet("ComplexData", compoundType, dataspace);

    // Compound data types are read as raw bytes with the members described
    // by the baseDataType
    auto block = hdf5io->readDataset("/ComplexData");
    REQUIRE(block.baseDataType.isCompound());
    REQUIRE(block.baseDataType.members.size() == 2);
    REQUIRE(block.baseDataType.members[1].name == "imag");
    REQUIRE(block.baseDataType.members[1].type == IO::BaseDataType::T_F64);
    REQUIRE(std::any_cast<std::vector<uint8_t>>(block.data).size()
            == 5 * 2 * sizeof(double));

    // Opaque data types are not supported
    H5::DataType opaqueType(H5T_OPAQUE, 4);
    file.createDataSet("OpaqueData", opaqueType, dataspace);
    REQUIRE_THROWS_AS(hdf5io->readDataset("/OpaqueData"), std::runtime_error);

    hdf5io->close();
  }
}

TEST_CASE("HDF5IO; read dataset subset", "[hdf5io]")
{
  SECTION("read dataset with hyperslab selection")
  {
    // Set up test data
    std::string filePath = getTestFilePath("ReadHyperslabSelection.h5");
    std::string dataPath = "/2DDataHyperslab";
    std::vector<int32_t> testData2D;
    std::shared_ptr<IO::HDF5::HDF5IO> hdf5io =
        getHDF5IOWithInt32TestData2D(filePath, dataPath, testData2D);

    // Test case 1: Read a 2x2 hyperslab from the dataset
    {
      SizeArray start = {1, 1};
      SizeArray count = {2, 2};

      auto readData = hdf5io->readDataset(dataPath, start, count);
      auto readDataTyped = DataBlock<int32_t>::fromGeneric(readData);
      std::vector<int32_t> expectedData = {5, 6, 8, 9};

      // Check the shape of the read data
      REQUIRE(readData.shape.size() == 2);
      REQUIRE(readData.shape[0] == 2);
      REQUIRE(readData.shape[1] == 2);

      // Check the data itself
      REQUIRE(readDataTyped.data == expectedData);
    }

    // Test case 2: Read the entire dataset
    {
      SizeArray start = {};
      SizeArray count = {};

      auto readData = hdf5io->readDataset(dataPath, start, count);
      auto readDataTyped = DataBlock<int32_t>::fromGeneric(readData);
      std::vector<int32_t> expectedData = testData2D;

      // Check the shape of the read data
      REQUIRE(readData.shape.size() == 2);
      REQUIRE(readData.shape[0] == 3);
      REQUIRE(readData.shape[1] == 3);

      // Check the data itself
      REQUIRE(readDataTyped.data == expectedData);
    }

    // Test case 3: Read a single element from the dataset
    {
      SizeArray start = {2, 2};
      SizeArray count = {1, 1};

      auto readData = hdf5io->readDataset(dataPath, start, count);
      auto readDataTyped = DataBlock<int32_t>::fromGeneric(readData);
      std::vector<int32_t> expectedData = {9};

      // Check the shape of the read data
      REQUIRE(readData.shape.size() == 2);
      REQUIRE(readData.shape[0] == 1);
      REQUIRE(readData.shape[1] == 1);

      // Check the data itself
      REQUIRE(readDataTyped.data == expectedData);
    }

    // Test case 4: Read with stride
    {
      SizeArray start = {0, 0};
      SizeArray count = {2, 2};
      SizeArray stride = {2, 2};

      auto readData = hdf5io->readDataset(dataPath, start, count, stride);
      auto readDataTyped = DataBlock<int32_t>::fromGeneric(readData);
      std::vector<int32_t> expectedData = {1, 3, 7, 9};

      // Check the shape of the read data
      REQUIRE(readData.shape.size() == 2);
      REQUIRE(readData.shape[0] == 2);
      REQUIRE(readData.shape[1] == 2);

      // Check the data itself
      REQUIRE(readDataTyped.data == expectedData);
    }

    // Test case 5: Read with block
    {
      SizeArray start = {0, 0};
      SizeArray count = {1, 1};
      SizeArray block = {2, 2};

      auto readData = hdf5io->readDataset(dataPath, start, count, {}, block);
      auto readDataTyped = DataBlock<int32_t>::fromGeneric(readData);
      std::vector<int32_t> expectedData = {1, 2, 4, 5};

      // Check the shape of the read data
      REQUIRE(readData.shape.size() == 2);
      REQUIRE(readData.shape[0] == 2);
      REQUIRE(readData.shape[1] == 2);

      // Check the data itself
      REQUIRE(readDataTyped.data == expectedData);
    }

    hdf5io->close();
  }
}

TEST_CASE("Test HDF5IO createArrayDataSet with LinkArrayDataSetConfig",
          "[hdf5io]")
{
  SECTION("Create link to existing dataset")
  {
    std::string filename = getTestFilePath("test_link_creation.h5");
    auto hdf5io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    hdf5io->open(IO::FileMode::Overwrite);

    // Create original dataset
    std::string originalPath = "/original_data";
    IO::ArrayDataSetConfig originalConfig(
        IO::BaseDataType::F32, SizeArray {100}, SizeArray {10});
    auto originalDataset =
        hdf5io->createArrayDataSet(originalConfig, originalPath);
    REQUIRE(originalDataset != nullptr);

    // Write some data to original
    std::vector<float> testData(100);
    for (size_t i = 0; i < 100; ++i) {
      testData[i] = static_cast<float>(i);
    }
    originalDataset->writeDataBlock(
        {100}, {0}, IO::BaseDataType::F32, testData.data());

    // Create link to original dataset
    std::string linkPath = "/linked_data";
    IO::LinkArrayDataSetConfig linkConfig(originalPath);
    auto linkResult = hdf5io->createArrayDataSet(linkConfig, linkPath);

    // createArrayDataSet should return nullptr for links
    REQUIRE(linkResult == nullptr);

    // Verify the link was created by checking if we can access it
    REQUIRE(hdf5io->objectExists(linkPath));

    hdf5io->close();
  }

  SECTION("Verify link points to correct target")
  {
    std::string filename = getTestFilePath("test_link_target.h5");
    auto hdf5io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    hdf5io->open(IO::FileMode::Overwrite);

    // Create original dataset with specific data
    std::string originalPath = "/original";
    IO::ArrayDataSetConfig originalConfig(
        IO::BaseDataType::I32, SizeArray {50}, SizeArray {10});
    auto originalDataset =
        hdf5io->createArrayDataSet(originalConfig, originalPath);

    std::vector<int32_t> originalData(50);
    for (size_t i = 0; i < 50; ++i) {
      originalData[i] = static_cast<int32_t>(i * 2);
    }
    originalDataset->writeDataBlock(
        {50}, {0}, IO::BaseDataType::I32, originalData.data());

    // Create link
    std::string linkPath = "/link_to_original";
    IO::LinkArrayDataSetConfig linkConfig(originalPath);
    hdf5io->createArrayDataSet(linkConfig, linkPath);

    hdf5io->close();

    // Reopen and verify data can be read through link
    hdf5io->open(IO::FileMode::ReadOnly);

    // Read through the link
    auto linkedData = hdf5io->readDataset(linkPath, {}, {});
    auto linkedDataTyped = DataBlock<int32_t>::fromGeneric(linkedData);

    REQUIRE(linkedDataTyped.data.size() == 50);
    REQUIRE(linkedDataTyped.data == originalData);

    hdf5io->close();
  }

  SECTION("Create multiple links to same dataset")
  {
    std::string filename = getTestFilePath("test_multiple_links.h5");
    auto hdf5io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    hdf5io->open(IO::FileMode::Overwrite);

    // Create original dataset
    std::string originalPath = "/source_data";
    IO::ArrayDataSetConfig originalConfig(
        IO::BaseDataType::F64, SizeArray {20}, SizeArray {5});
    auto originalDataset =
        hdf5io->createArrayDataSet(originalConfig, originalPath);

    // Create multiple links to the same dataset
    IO::LinkArrayDataSetConfig linkConfig1(originalPath);
    IO::LinkArrayDataSetConfig linkConfig2(originalPath);
    IO::LinkArrayDataSetConfig linkConfig3(originalPath);

    auto link1 = hdf5io->createArrayDataSet(linkConfig1, "/link1");
    auto link2 = hdf5io->createArrayDataSet(linkConfig2, "/link2");
    auto link3 = hdf5io->createArrayDataSet(linkConfig3, "/link3");

    // All should return nullptr
    REQUIRE(link1 == nullptr);
    REQUIRE(link2 == nullptr);
    REQUIRE(link3 == nullptr);

    // All links should exist
    REQUIRE(hdf5io->objectExists("/link1"));
    REQUIRE(hdf5io->objectExists("/link2"));
    REQUIRE(hdf5io->objectExists("/link3"));

    hdf5io->close();
  }

  SECTION("LinkArrayDataSetConfig isLink() returns true")
  {
    IO::LinkArrayDataSetConfig linkConfig("/some/path");
    REQUIRE(linkConfig.isLink() == true);
  }

  SECTION("ArrayDataSetConfig isLink() returns false")
  {
    IO::ArrayDataSetConfig arrayConfig(
        IO::BaseDataType::I32, SizeArray {10}, SizeArray {5});
    REQUIRE(arrayConfig.isLink() == false);
  }

  SECTION("Test link creation with polymorphic base class pointer")
  {
    std::string filename = getTestFilePath("test_polymorphic_link.h5");
    auto hdf5io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    hdf5io->open(IO::FileMode::Overwrite);

    // Create original dataset
    std::string originalPath = "/original";
    IO::ArrayDataSetConfig originalConfig(
        IO::BaseDataType::U8, SizeArray {10}, SizeArray {5});
    hdf5io->createArrayDataSet(originalConfig, originalPath);

    // Use base class pointer to create link
    std::string linkPath = "/link";
    IO::LinkArrayDataSetConfig linkConfig(originalPath);
    const IO::BaseArrayDataSetConfig* baseConfigPtr = &linkConfig;

    REQUIRE(baseConfigPtr->isLink() == true);

    auto result = hdf5io->createArrayDataSet(*baseConfigPtr, linkPath);
    REQUIRE(result == nullptr);
    REQUIRE(hdf5io->objectExists(linkPath));

    hdf5io->close();
  }
}

TEST_CASE("getStorageObjectDataType", "[hdf5io]")
{
  // create and open file
  std::string filename = getTestFilePath("testGetStorageObjectDataType.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  hdf5io.open();

  SECTION("get data type of a dataset")
  {
    // Create datasets with different types
    std::string int32Path = "/dataset_int32";
    IO::ArrayDataSetConfig int32Config {
        BaseDataType::I32, SizeArray {5}, SizeArray {0}};
    hdf5io.createArrayDataSet(int32Config, int32Path);

    std::string floatPath = "/dataset_float";
    IO::ArrayDataSetConfig floatConfig {
        BaseDataType::F32, SizeArray {3}, SizeArray {0}};
    hdf5io.createArrayDataSet(floatConfig, floatPath);

    std::string uint8Path = "/dataset_uint8";
    IO::ArrayDataSetConfig uint8Config {
        BaseDataType::U8, SizeArray {10}, SizeArray {0}};
    hdf5io.createArrayDataSet(uint8Config, uint8Path);

    // Get and verify data types
    auto int32Type = hdf5io.getStorageObjectDataType(int32Path);
    REQUIRE(int32Type == BaseDataType::I32);

    auto floatType = hdf5io.getStorageObjectDataType(floatPath);
    REQUIRE(floatType == BaseDataType::F32);

    auto uint8Type = hdf5io.getStorageObjectDataType(uint8Path);
    REQUIRE(uint8Type == BaseDataType::U8);
  }

  SECTION("get data type of an attribute")
  {
    const std::string groupPath = "/data";
    hdf5io.createGroup(groupPath);

    // Test int32 attribute
    const std::vector<int> intData = {1, 2, 3};
    const std::string intAttrName = "int_attr";
    const std::string intAttrPath = mergePaths(groupPath, intAttrName);
    hdf5io.createAttribute(BaseDataType::I32,
                           intData.data(),
                           groupPath,
                           intAttrName,
                           intData.size());

    auto intAttrType = hdf5io.getStorageObjectDataType(intAttrPath);
    REQUIRE(intAttrType == BaseDataType::I32);

    // Test float attribute
    const std::vector<float> floatData = {1.0f, 2.0f};
    const std::string floatAttrName = "float_attr";
    const std::string floatAttrPath = mergePaths(groupPath, floatAttrName);
    hdf5io.createAttribute(BaseDataType::F32,
                           floatData.data(),
                           groupPath,
                           floatAttrName,
                           floatData.size());

    auto floatAttrType = hdf5io.getStorageObjectDataType(floatAttrPath);
    REQUIRE(floatAttrType == BaseDataType::F32);
  }

  SECTION("get data type of a group throws exception")
  {
    const std::string groupPath = "/testGroup";
    hdf5io.createGroup(groupPath);

    // Attempting to get data type of a group should throw
    REQUIRE_THROWS_AS(hdf5io.getStorageObjectDataType(groupPath),
                      std::runtime_error);
  }

  // close file
  hdf5io.close();
}

namespace
{
/// Counts the calls of the HDF5 automatic error handler (which prints the
/// HDF5-DIAG error stack by default)
herr_t countHDF5ErrorReports(hid_t, void* count)
{
  ++*static_cast<int*>(count);
  return 0;
}
}  // namespace

TEST_CASE("HDF5IO; probing missing objects doesn't report HDF5 errors",
          "[hdf5io]")
{
  const std::string filename = getTestFilePath("testProbeMissingObjects.h5");
  IO::HDF5::HDF5IO hdf5io(filename);
  REQUIRE(hdf5io.open() == Status::Success);
  REQUIRE(hdf5io.createGroup("/group") == Status::Success);

  // Count the error reports while probing the objects. CHECK (not REQUIRE)
  // doesn't end the test, so the previous handler is always restored (the
  // handler holds a pointer to the local counter).
  H5E_auto2_t oldHandler = nullptr;
  void* oldData = nullptr;
  H5Eget_auto2(H5E_DEFAULT, &oldHandler, &oldData);
  int count = 0;
  H5Eset_auto2(H5E_DEFAULT, countHDF5ErrorReports, &count);
  CHECK(hdf5io.getStorageObjectType("/missing")
        == StorageObjectType::Undefined);
  CHECK(hdf5io.getStorageObjectType("/missing/child")
        == StorageObjectType::Undefined);
  CHECK(hdf5io.getStorageObjectType("/group/missing")
        == StorageObjectType::Undefined);
  CHECK_FALSE(hdf5io.objectExists("/group/missing"));
  CHECK(hdf5io.getStorageObjectType("/group") == StorageObjectType::Group);
  H5Eset_auto2(H5E_DEFAULT, oldHandler, oldData);

  REQUIRE(count == 0);
  hdf5io.close();
}

TEST_CASE("HDF5IO; chunk cache", "[hdf5io]")
{
  // HDF5 default (e.g., 1 MiB in HDF5 1.14 and 8 MiB in HDF5 2.2)
  const SizeType defaultCacheBytes =
      IO::HDF5::HDF5IO::getDefaultChunkCacheNumBytes();
  REQUIRE(defaultCacheBytes > 0);
  const SizeType cacheBytes = 64 * 1024 * 1024;

  SECTION("default chunk cache")
  {
    IO::HDF5::HDF5IO io(getTestFilePath("testChunkCacheDefault.h5"));
    REQUIRE(io.getChunkCacheNumBytes() == 0);  // not open
    REQUIRE(io.open(IO::FileMode::Overwrite) == Status::Success);
    REQUIRE(io.getChunkCacheNumBytes() == defaultCacheBytes);
    io.close();
  }

  SECTION("configured chunk cache does not affect other files")
  {
    IO::HDF5::HDF5IO io(getTestFilePath("testChunkCache.h5"));
    REQUIRE(io.open(IO::FileMode::Overwrite,
                    IO::HDF5::ChunkCacheConfig {cacheBytes})
            == Status::Success);
    REQUIRE(io.getChunkCacheNumBytes() == cacheBytes);

    // the cache setting must not leak into files opened afterwards
    IO::HDF5::HDF5IO io2(getTestFilePath("testChunkCache2.h5"));
    REQUIRE(io2.open(IO::FileMode::Overwrite) == Status::Success);
    REQUIRE(io2.getChunkCacheNumBytes() == defaultCacheBytes);
    io2.close();
    io.close();
  }

  SECTION("custom number of slots and preemption policy")
  {
    IO::HDF5::HDF5IO io(getTestFilePath("testChunkCacheSlots.h5"));
    REQUIRE(io.open(IO::FileMode::Overwrite,
                    IO::HDF5::ChunkCacheConfig {cacheBytes, 1009, 0.5})
            == Status::Success);
    REQUIRE(io.getChunkCacheNumBytes() == cacheBytes);
    io.close();
  }

  SECTION("invalid preemption policy")
  {
    IO::HDF5::HDF5IO io(getTestFilePath("testChunkCacheInvalid.h5"));
    REQUIRE(io.open(IO::FileMode::Overwrite,
                    IO::HDF5::ChunkCacheConfig {cacheBytes, 0, 1.5})
            == Status::Failure);
    REQUIRE(io.isOpen() == false);
    REQUIRE(io.open(IO::FileMode::Overwrite,
                    IO::HDF5::ChunkCacheConfig {cacheBytes, 0, -0.5})
            == Status::Failure);
    REQUIRE(io.isOpen() == false);
    REQUIRE(
        io.open(IO::FileMode::Overwrite,
                IO::HDF5::ChunkCacheConfig {
                    cacheBytes, 0, std::numeric_limits<double>::quiet_NaN()})
        == Status::Failure);
    REQUIRE(io.isOpen() == false);
  }
}

TEST_CASE("HDF5IO; append object references", "[hdf5io]")
{
  std::string path = getTestFilePath("test_append_references.h5");
  IO::HDF5::HDF5IO hdf5io(path);
  hdf5io.open();
  hdf5io.createGroup("/a");
  hdf5io.createGroup("/b");
  hdf5io.createGroup("/c");

  // A chunked dataset of references can be extended
  REQUIRE(hdf5io.createReferenceDataSet("/refs", {"/a"}, 4) == Status::Success);
  auto recorder = hdf5io.getDataSet("/refs");
  REQUIRE(recorder != nullptr);
  REQUIRE(recorder->writeReferences({2}, {1}, {"/b", "/c"}) == Status::Success);
  REQUIRE(recorder->getShape() == SizeArray {3});
  // References to objects that do not exist fail
  REQUIRE(recorder->writeReferences({1}, {3}, {"/missing"}) == Status::Failure);

  // A dataset with a fixed size cannot be extended
  REQUIRE(hdf5io.createReferenceDataSet("/fixed", {"/a"}) == Status::Success);
  REQUIRE(hdf5io.getDataSet("/fixed")->writeReferences({1}, {1}, {"/b"})
          == Status::Failure);

  // References can only be written to datasets of references
  hdf5io.createArrayDataSet(
      IO::ArrayDataSetConfig(IO::BaseDataType::I32, {0}, {4}), "/numbers");
  REQUIRE(hdf5io.getDataSet("/numbers")->writeReferences({1}, {0}, {"/a"})
          == Status::Failure);
  hdf5io.close();

  IO::HDF5::HDF5IO readio(path);
  readio.open(IO::FileMode::ReadOnly);
  REQUIRE(readio.getStorageObjectShape("/refs") == SizeArray {3});
  readio.close();
}

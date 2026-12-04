#include <numeric>

#include <H5Cpp.h>
#include <catch2/catch_approx.hpp>

#include "io/hdf5/HDF5RecordingData.hpp"
#include "testUtils.hpp"

TEST_CASE("HDF5RecordingData basic operations", "[hdf5recordingdata]")
{
  SECTION("Constructor and initialization")
  {
    // Create a file and dataset first
    std::string path = getTestFilePath("test_HDF5RecordingData.h5");
    std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
        std::make_unique<IO::HDF5::HDF5IO>(path);
    hdf5io->open();

    // Create a dataset
    IO::ArrayDataSetConfig config(
        BaseDataType::I32, SizeArray {10}, SizeArray {5});
    std::unique_ptr<BaseRecordingData> dataset =
        hdf5io->createArrayDataSet(config, "/testDataset");

    // Verify the dataset was created with correct dimensions
    REQUIRE(dataset->getNumDimensions() == 1);
    REQUIRE(dataset->getShape()[0] == 10);
    REQUIRE(dataset->getPosition()[0] == 0);

    hdf5io->close();
  }
}

namespace
{
/// Writes {1, ..., 5} with writeDataBlock and checks the values read back
template<typename T>
void writeAndReadNumeric(IO::HDF5::HDF5IO& io,
                         const BaseDataType& type,
                         const std::string& path)
{
  std::vector<T> data = {1, 2, 3, 4, 5};
  IO::ArrayDataSetConfig config(type, SizeArray {5}, SizeArray {5});
  auto dataset = io.createArrayDataSet(config, path);
  REQUIRE(dataset != nullptr);
  REQUIRE(
      dataset->writeDataBlock(SizeArray {5}, SizeArray {0}, type, data.data())
      == Status::Success);
  auto readData = IO::DataBlock<T>::fromGeneric(io.readDataset(path));
  REQUIRE(readData.data == data);
}
}  // namespace

TEST_CASE("HDF5RecordingData write operations", "[hdf5recordingdata]")
{
  std::string path = getTestFilePath("test_HDF5RecordingData_write.h5");
  std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
      std::make_unique<IO::HDF5::HDF5IO>(path);
  hdf5io->open();

  SECTION("Write numeric data types")
  {
    // Test int32
    {
      std::vector<int32_t> data = {1, 2, 3, 4, 5};
      IO::ArrayDataSetConfig config(
          BaseDataType::I32, SizeArray {5}, SizeArray {5});
      auto dataset = hdf5io->createArrayDataSet(config, "/int32Dataset");
      Status status = dataset->writeDataBlock(
          SizeArray {5}, SizeArray {0}, BaseDataType::I32, data.data());
      REQUIRE(status == Status::Success);
    }

    // Test float
    {
      std::vector<float> data = {1.1f, 2.2f, 3.3f, 4.4f, 5.5f};
      IO::ArrayDataSetConfig config(
          BaseDataType::F32, SizeArray {5}, SizeArray {5});
      auto dataset = hdf5io->createArrayDataSet(config, "/floatDataset");
      Status status = dataset->writeDataBlock(
          SizeArray {5}, SizeArray {0}, BaseDataType::F32, data.data());
      REQUIRE(status == Status::Success);
    }
  }

  SECTION("Write and read back all numeric data types")
  {
    writeAndReadNumeric<int8_t>(*hdf5io, BaseDataType::I8, "/i8");
    writeAndReadNumeric<int16_t>(*hdf5io, BaseDataType::I16, "/i16");
    writeAndReadNumeric<int32_t>(*hdf5io, BaseDataType::I32, "/i32");
    writeAndReadNumeric<int64_t>(*hdf5io, BaseDataType::I64, "/i64");
    writeAndReadNumeric<uint8_t>(*hdf5io, BaseDataType::U8, "/u8");
    writeAndReadNumeric<uint16_t>(*hdf5io, BaseDataType::U16, "/u16");
    writeAndReadNumeric<uint32_t>(*hdf5io, BaseDataType::U32, "/u32");
    writeAndReadNumeric<uint64_t>(*hdf5io, BaseDataType::U64, "/u64");
    writeAndReadNumeric<float>(*hdf5io, BaseDataType::F32, "/f32");
    writeAndReadNumeric<double>(*hdf5io, BaseDataType::F64, "/f64");
  }

  SECTION("Write string data")
  {
    // Test fixed-length strings
    {
      std::vector<std::string> data = {"abc", "def", "ghi"};
      BaseDataType strType(BaseDataType::Type::T_STR, 3);
      IO::ArrayDataSetConfig config(strType, SizeArray {3}, SizeArray {3});
      auto dataset = hdf5io->createArrayDataSet(config, "/fixedStrDataset");
      Status status =
          dataset->writeDataBlock(SizeArray {3}, SizeArray {0}, strType, data);
      REQUIRE(status == Status::Success);
    }

    // Test variable-length strings
    {
      std::vector<std::string> data = {
          "longer", "strings", "of", "varying", "length"};
      BaseDataType strType(BaseDataType::Type::V_STR, 0);
      IO::ArrayDataSetConfig config(strType, SizeArray {5}, SizeArray {5});
      auto dataset = hdf5io->createArrayDataSet(config, "/varStrDataset");
      Status status =
          dataset->writeDataBlock(SizeArray {5}, SizeArray {0}, strType, data);
      REQUIRE(status == Status::Success);
    }
  }

  SECTION("Append strings one block at a time")
  {
    // Each write reuses the HDF5 type in memory of the previous write
    // (HDF5RecordingData::getMemType)
    for (const auto& strType : {BaseDataType(BaseDataType::Type::T_STR, 8),
                                BaseDataType(BaseDataType::Type::V_STR, 0)})
    {
      const std::string dsetPath = strType.type == BaseDataType::Type::T_STR
          ? "/appendFixedStr"
          : "/appendVarStr";
      IO::ArrayDataSetConfig config(strType, SizeArray {0}, SizeArray {2});
      auto dataset = hdf5io->createArrayDataSet(config, dsetPath);
      std::vector<std::string> expected;
      for (SizeType i = 0; i < 5; ++i) {
        expected.push_back("row" + std::to_string(i));
        REQUIRE(
            dataset->writeDataBlock(SizeArray {1},
                                    SizeArray {i},
                                    strType,
                                    std::vector<std::string> {expected.back()})
            == Status::Success);
      }
      // A write with a different fixed length creates a new string type
      if (strType.type == BaseDataType::Type::T_STR) {
        REQUIRE(dataset->writeDataBlock(SizeArray {1},
                                        SizeArray {5},
                                        BaseDataType(BaseDataType::T_STR, 4),
                                        std::vector<std::string> {"abcd"})
                == Status::Success);
        expected.push_back("abcd");
      }
      auto readData = IO::DataBlock<std::string>::fromGeneric(
          hdf5io->readDataset(dsetPath));
      REQUIRE(readData.data == expected);
    }
  }

  SECTION("Append array types one block at a time")
  {
    // Each write reuses the HDF5 type in memory of the previous write
    // (HDF5RecordingData::getMemType)
    BaseDataType arrayType(BaseDataType::Type::T_I32, 3);
    IO::ArrayDataSetConfig config(arrayType, SizeArray {0}, SizeArray {2});
    auto dataset = hdf5io->createArrayDataSet(config, "/appendArray");
    std::vector<int32_t> expected;
    for (SizeType i = 0; i < 4; ++i) {
      std::vector<int32_t> row = {static_cast<int32_t>(3 * i),
                                  static_cast<int32_t>(3 * i + 1),
                                  static_cast<int32_t>(3 * i + 2)};
      REQUIRE(dataset->writeDataBlock(
                  SizeArray {1}, SizeArray {i}, arrayType, row.data())
              == Status::Success);
      expected.insert(expected.end(), row.begin(), row.end());
    }

    const auto* hdf5Dataset =
        dynamic_cast<const IO::HDF5::HDF5RecordingData*>(dataset.get());
    REQUIRE(hdf5Dataset != nullptr);
    hsize_t arraySize = 3;
    H5::ArrayType memType(H5::PredType::NATIVE_INT32, 1, &arraySize);
    std::vector<int32_t> readData(expected.size());
    hdf5Dataset->getDataSet()->read(readData.data(), memType);
    REQUIRE(readData == expected);
  }

  SECTION("Error cases")
  {
    // Test dimension mismatch
    {
      std::vector<int32_t> data = {1, 2, 3, 4, 5};
      IO::ArrayDataSetConfig config(
          BaseDataType::I32, SizeArray {5}, SizeArray {5});
      auto dataset = hdf5io->createArrayDataSet(config, "/errorDataset1");
      // Wrong number of dimensions in dataShape
      Status status =
          dataset->writeDataBlock(SizeArray {5, 1},  // 2D shape for 1D dataset
                                  SizeArray {0},
                                  BaseDataType::I32,
                                  data.data());
      REQUIRE(status == Status::Failure);
    }

    // Test wrong data type
    // TODO: This test is not possible because the data type is not checked
    //       when writing data. This is because the data type is not stored
    //       in the dataset object. It is only used when reading data.
    //       This should be fixed in the future by storing the data type
    //       in the BaseRecordingData object, which should allow us to
    //       remove the need to specify the data type when calling
    //       writeDataBlock and enforce types more strictly on write.
    /*
    {
        std::vector<int32_t> data = {1, 2, 3, 4, 5};
        auto dataset = hdf5io->createArrayDataSet(
            BaseDataType::F32,  // Float dataset
            SizeArray {5},
            SizeArray {5},
            "/errorDataset2"
        );
        // Try to write int32 data to float dataset
        Status status = dataset->writeDataBlock(
            SizeArray{5},
            SizeArray{0},
            BaseDataType::I32,  // Wrong type
            data.data()
        );
        REQUIRE(status == Status::Failure);
    }*/

    // Test writing string data with void* interface
    {
      std::vector<std::string> data = {"test"};
      IO::ArrayDataSetConfig config(
          BaseDataType::V_STR, SizeArray {1}, SizeArray {1});
      auto dataset = hdf5io->createArrayDataSet(config, "/errorDataset3");
      // Try to write string data using void* interface
      Status status = dataset->writeDataBlock(SizeArray {1},
                                              SizeArray {0},
                                              BaseDataType::V_STR,
                                              data.data()  // This should fail
      );
      REQUIRE(status == Status::Failure);
    }

    // Test position offset out of bounds
    {
      std::vector<int32_t> data = {1, 2, 3, 4, 5};
      IO::ArrayDataSetConfig config(
          BaseDataType::I32, SizeArray {5}, SizeArray {5});
      auto dataset = hdf5io->createArrayDataSet(config, "/errorDataset4");
      // Write at larger offset - should succeed by extending dataset
      Status status = dataset->writeDataBlock(
          SizeArray {5},
          SizeArray {10},  // Dataset will extend to accommodate
          BaseDataType::I32,
          data.data());
      REQUIRE(status == Status::Success);

      // Verify the dataset was extended
      REQUIRE(dataset->getShape()[0]
              == 15);  // Original offset (10) + data size (5)
    }
  }

  hdf5io->close();
}

TEST_CASE("HDF5RecordingData multi-dimensional operations",
          "[hdf5recordingdata]")
{
  std::string path = getTestFilePath("test_HDF5RecordingData_multidim.h5");
  std::unique_ptr<IO::HDF5::HDF5IO> hdf5io =
      std::make_unique<IO::HDF5::HDF5IO>(path);
  hdf5io->open();

  SECTION("2D operations")
  {
    std::vector<int32_t> data = {1, 2, 3, 4, 5, 6};
    IO::ArrayDataSetConfig config(
        BaseDataType::I32, SizeArray {2, 3}, SizeArray {2, 3});
    auto dataset = hdf5io->createArrayDataSet(config, "/2dDataset");

    // Write full 2D block
    Status status = dataset->writeDataBlock(
        SizeArray {2, 3}, SizeArray {0, 0}, BaseDataType::I32, data.data());
    REQUIRE(status == Status::Success);

    // Write partial block
    std::vector<int32_t> partial = {7, 8};
    status = dataset->writeDataBlock(
        SizeArray {1, 2}, SizeArray {1, 1}, BaseDataType::I32, partial.data());
    REQUIRE(status == Status::Success);
  }

  SECTION("3D operations")
  {
    std::vector<int32_t> data(24);  // 2x3x4 array
    std::iota(data.begin(), data.end(), 1);  // Fill with 1,2,3,...,24

    IO::ArrayDataSetConfig config(
        BaseDataType::I32, SizeArray {2, 3, 4}, SizeArray {2, 3, 4});
    auto dataset = hdf5io->createArrayDataSet(config, "/3dDataset");

    // Write full 3D block
    Status status = dataset->writeDataBlock(SizeArray {2, 3, 4},
                                            SizeArray {0, 0, 0},
                                            BaseDataType::I32,
                                            data.data());
    REQUIRE(status == Status::Success);

    // Write partial block
    std::vector<int32_t> partial = {100, 101, 102, 103};
    status = dataset->writeDataBlock(SizeArray {1, 1, 4},
                                     SizeArray {1, 1, 0},
                                     BaseDataType::I32,
                                     partial.data());
    REQUIRE(status == Status::Success);
  }

  hdf5io->close();
}

TEST_CASE("HDF5RecordingData overwrite scalar and fixed-size datasets",
          "[hdf5recordingdata]")
{
  std::string path = getTestFilePath("test_HDF5RecordingData_overwrite.h5");
  // Create a file with datasets that cannot be extended: a scalar fixed-length
  // string, a scalar variable-length string, a numeric scalar, and a
  // contiguous 1D dataset
  {
    IO::HDF5::HDF5IO hdf5io(path);
    hdf5io.open(IO::FileMode::Overwrite);
    REQUIRE(hdf5io.createStringDataSet("/fixed_str", "abcdef")
            == Status::Success);
    hdf5io.close();

    H5::H5File file(path, H5F_ACC_RDWR);
    H5::StrType vlenType(H5::PredType::C_S1, H5T_VARIABLE);
    vlenType.setCset(H5T_CSET_UTF8);  // as AqNWB writes strings
    H5::DataSet vlen =
        file.createDataSet("/vlen_str", vlenType, H5::DataSpace(H5S_SCALAR));
    const char* vlenValue = "variable";
    vlen.write(&vlenValue, vlenType);
    H5::DataSet scalarInt = file.createDataSet(
        "/scalar_int", H5::PredType::NATIVE_INT32, H5::DataSpace(H5S_SCALAR));
    const int32_t intValue = 1;
    scalarInt.write(&intValue, H5::PredType::NATIVE_INT32);
    const hsize_t dims[1] = {3};
    H5::DataSet fixed1D = file.createDataSet(
        "/fixed_1d", H5::PredType::NATIVE_INT32, H5::DataSpace(1, dims));
    const std::vector<int32_t> fixedValues = {1, 2, 3};
    fixed1D.write(fixedValues.data(), H5::PredType::NATIVE_INT32);
  }

  auto readString = [](IO::HDF5::HDF5IO& io, const std::string& dataPath)
  {
    auto data =
        IO::DataBlock<std::string>::fromGeneric(io.readDataset(dataPath));
    REQUIRE(data.data.size() == 1);
    // fixed-length strings are padded with null characters
    return std::string(data.data[0].c_str());
  };

  SECTION("overwrite datasets")
  {
    IO::HDF5::HDF5IO hdf5io(path);
    REQUIRE(hdf5io.open(IO::FileMode::ReadWrite) == Status::Success);

    // fixed-length string: same length and shorter values
    const BaseDataType strType = hdf5io.getStorageObjectDataType("/fixed_str");
    REQUIRE(strType.type == BaseDataType::Type::T_STR);
    REQUIRE(strType.typeSize == 6);
    auto fixedStr = hdf5io.getDataSet("/fixed_str");
    REQUIRE(fixedStr->getNumDimensions() == 0);
    REQUIRE(fixedStr->writeDataBlock(
                {}, {}, strType, std::vector<std::string> {"uvwxyz"})
            == Status::Success);
    REQUIRE(readString(hdf5io, "/fixed_str") == "uvwxyz");
    REQUIRE(fixedStr->writeDataBlock(
                {}, {}, strType, std::vector<std::string> {"uvw"})
            == Status::Success);
    REQUIRE(readString(hdf5io, "/fixed_str") == "uvw");

    // longer than the fixed length, or not exactly one value
    REQUIRE(fixedStr->writeDataBlock(
                {}, {}, strType, std::vector<std::string> {"abcdefg"})
            == Status::Failure);
    REQUIRE(fixedStr->writeDataBlock(
                {}, {}, strType, std::vector<std::string> {"a", "b"})
            == Status::Failure);
    REQUIRE(readString(hdf5io, "/fixed_str") == "uvw");

    // variable-length string
    auto vlenStr = hdf5io.getDataSet("/vlen_str");
    REQUIRE(vlenStr->writeDataBlock({},
                                    {},
                                    BaseDataType::V_STR,
                                    std::vector<std::string> {"a longer value"})
            == Status::Success);
    REQUIRE(readString(hdf5io, "/vlen_str") == "a longer value");

    // numeric scalar
    const int32_t newInt = 42;
    REQUIRE(hdf5io.getDataSet("/scalar_int")
                ->writeDataBlock({}, {}, BaseDataType::I32, &newInt)
            == Status::Success);
    auto intData =
        IO::DataBlock<int32_t>::fromGeneric(hdf5io.readDataset("/scalar_int"));
    REQUIRE(intData.data == std::vector<int32_t> {42});

    // fixed-size (contiguous) 1D dataset: overwriting works, extending fails
    auto fixed1D = hdf5io.getDataSet("/fixed_1d");
    const std::vector<int32_t> newValues = {7, 8};
    REQUIRE(
        fixed1D->writeDataBlock({2}, {1}, BaseDataType::I32, newValues.data())
        == Status::Success);
    auto fixedData =
        IO::DataBlock<int32_t>::fromGeneric(hdf5io.readDataset("/fixed_1d"));
    REQUIRE(fixedData.data == std::vector<int32_t> {1, 7, 8});
    REQUIRE(
        fixed1D->writeDataBlock({2}, {2}, BaseDataType::I32, newValues.data())
        == Status::Failure);
    hdf5io.close();
  }

  SECTION("overwrite in SWMR mode")
  {
    IO::HDF5::HDF5IO hdf5io(path);
    REQUIRE(hdf5io.open(IO::FileMode::ReadWrite) == Status::Success);
    REQUIRE(hdf5io.startRecording() == Status::Success);
    REQUIRE(hdf5io.canModifyObjects() == false);
    REQUIRE(
        hdf5io.getDataSet("/fixed_str")
            ->writeDataBlock(
                {}, {}, BaseDataType::STR(6), std::vector<std::string> {"swmr"})
        == Status::Success);
    REQUIRE(hdf5io.stopRecording() == Status::Success);
    hdf5io.close();

    IO::HDF5::HDF5IO readio(path);
    readio.open(IO::FileMode::ReadOnly);
    REQUIRE(readString(readio, "/fixed_str") == "swmr");
    readio.close();
  }

  SECTION("read-only file")
  {
    IO::HDF5::HDF5IO readio(path);
    readio.open(IO::FileMode::ReadOnly);
    REQUIRE(readio.getDataSet("/fixed_str")
                ->writeDataBlock({},
                                 {},
                                 BaseDataType::STR(6),
                                 std::vector<std::string> {"uvwxyz"})
            == Status::Failure);
    // numeric data in a dataset with dimensions (written with the C API)
    const std::vector<int32_t> values = {7, 8};
    REQUIRE(readio.getDataSet("/fixed_1d")
                ->writeDataBlock({2}, {0}, BaseDataType::I32, values.data())
            == Status::Failure);
    readio.close();
  }
}

TEST_CASE("HDF5RecordingData position for appends", "[hdf5recordingdata]")
{
  std::string path = getTestFilePath("test_HDF5RecordingData_position.h5");

  SECTION("appends of 2D blocks advance only the first dimension")
  {
    IO::HDF5::HDF5IO hdf5io(path);
    hdf5io.open(IO::FileMode::Overwrite);
    IO::ArrayDataSetConfig config(
        BaseDataType::I32, SizeArray {0, 3}, SizeArray {4, 3});
    auto dataset = hdf5io.createArrayDataSet(config, "/data2d");
    REQUIRE(dataset->getPosition() == SizeArray {0, 0});
    std::vector<int> block(2 * 3);
    for (int b = 0; b < 3; ++b) {
      std::iota(block.begin(), block.end(), b * 6);
      REQUIRE(dataset->writeDataBlock(
                  SizeArray {2, 3}, BaseDataType::I32, block.data())
              == Status::Success);
    }
    REQUIRE(dataset->getPosition() == SizeArray {6, 0});
    auto readData =
        IO::DataBlock<int>::fromGeneric(hdf5io.readDataset("/data2d"));
    REQUIRE(readData.shape == SizeArray {6, 3});
    std::vector<int> expected(18);
    std::iota(expected.begin(), expected.end(), 0);
    REQUIRE(readData.data == expected);
    hdf5io.close();
  }

  SECTION("setPosition sets the position in all dimensions")
  {
    IO::HDF5::HDF5IO hdf5io(path);
    hdf5io.open(IO::FileMode::Overwrite);
    IO::ArrayDataSetConfig config(
        BaseDataType::I32, SizeArray {0, 3}, SizeArray {4, 3});
    auto dataset = hdf5io.createArrayDataSet(config, "/setposition");
    // the number of indices must match the number of dimensions
    REQUIRE(dataset->setPosition(SizeArray {1}) == Status::Failure);
    REQUIRE(dataset->setPosition(SizeArray {1, 2, 3}) == Status::Failure);
    REQUIRE(dataset->getPosition() == SizeArray {0, 0});
    // append blocks of one column to the last column
    REQUIRE(dataset->setPosition(SizeArray {0, 2}) == Status::Success);
    std::vector<int> block = {1, 2};
    for (int b = 0; b < 2; ++b) {
      REQUIRE(dataset->writeDataBlock(
                  SizeArray {2, 1}, BaseDataType::I32, block.data())
              == Status::Success);
    }
    // only the first dimension moves
    REQUIRE(dataset->getPosition() == SizeArray {4, 2});
    // setting the first dimension keeps the other dimensions
    REQUIRE(dataset->setPosition(1) == Status::Success);
    REQUIRE(dataset->getPosition() == SizeArray {1, 2});
    auto readData =
        IO::DataBlock<int>::fromGeneric(hdf5io.readDataset("/setposition"));
    REQUIRE(readData.shape == SizeArray {4, 3});
    REQUIRE(readData.data
            == std::vector<int> {0, 0, 1, 0, 0, 2, 0, 0, 1, 0, 0, 2});
    hdf5io.close();
  }

  SECTION("a new dataset with an initial size starts at 0")
  {
    IO::HDF5::HDF5IO hdf5io(path);
    hdf5io.open(IO::FileMode::Overwrite);
    IO::ArrayDataSetConfig config(
        BaseDataType::I32, SizeArray {10}, SizeArray {5});
    auto dataset = hdf5io.createArrayDataSet(config, "/prealloc");
    REQUIRE(dataset->getPosition() == SizeArray {0});
    hdf5io.close();
  }

  SECTION("writes at an explicit offset keep the position consistent")
  {
    IO::HDF5::HDF5IO hdf5io(path);
    hdf5io.open(IO::FileMode::Overwrite);
    IO::ArrayDataSetConfig config(
        BaseDataType::I32, SizeArray {0}, SizeArray {4});
    auto dataset = hdf5io.createArrayDataSet(config, "/mixed");
    std::vector<int> block = {1, 2, 3, 4};
    // a write at an explicit offset beyond the position moves it
    REQUIRE(dataset->writeDataBlock(
                SizeArray {4}, SizeArray {0}, BaseDataType::I32, block.data())
            == Status::Success);
    REQUIRE(dataset->getPosition() == SizeArray {4});
    // overwriting earlier data does not move it back
    REQUIRE(dataset->writeDataBlock(
                SizeArray {2}, SizeArray {1}, BaseDataType::I32, block.data())
            == Status::Success);
    REQUIRE(dataset->getPosition() == SizeArray {4});
    REQUIRE(
        dataset->writeDataBlock(SizeArray {1}, BaseDataType::I32, block.data())
        == Status::Success);
    auto readData =
        IO::DataBlock<int>::fromGeneric(hdf5io.readDataset("/mixed"));
    REQUIRE(readData.data == std::vector<int> {1, 1, 2, 4, 1});
    hdf5io.close();
  }
}

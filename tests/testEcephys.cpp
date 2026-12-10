#include <algorithm>
#include <array>

#include <H5Cpp.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "Channel.hpp"
#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/hdf5/HDF5IO.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/ecephys/ElectricalSeries.hpp"
#include "nwb/ecephys/SpikeEventSeries.hpp"
#include "nwb/file/ElectrodeGroup.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("registered ecephys types", "[ecephys]")
{
  auto registry = AQNWB::NWB::RegisteredType::getRegistry();
  REQUIRE(registry.find("core::Device") != registry.end());
  REQUIRE(registry.find("core::ElectrodeGroup") != registry.end());
  REQUIRE(registry.find("core::ElectrodesTable") != registry.end());
  REQUIRE(registry.find("core::ElectricalSeries") != registry.end());
  REQUIRE(registry.find("core::SpikeEventSeries") != registry.end());
}

TEST_CASE("ElectricalSeries", "[ecephys]")
{
  // setup recording info
  constexpr SizeType numSamples = 100;
  constexpr SizeType numChannels = 2;
  constexpr SizeType bufferSize = numSamples / 5;
  std::vector<float> dataBuffer(bufferSize);
  std::vector<double> timestampsBuffer(bufferSize);
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays();
  std::string dataPath = "/esdata";
  BaseDataType dataType = BaseDataType::F32;
  std::vector<std::vector<float>> mockData =
      getMockData2D(numSamples, numChannels);
  std::vector<double> mockTimestamps = getMockTimestamps(numSamples, 1);
  std::string devicePath = "/device";
  std::string electrodePath =
      "/general/extracellular_ephys/" + mockArrays[0][0].getGroupName();

  // Helper: creates and initializes an IO object together with the standard
  // device / electrode-group / electrode-table / ElectricalSeries stack that
  // is common to all write-related test SECTIONs in this TEST_CASE.
  // Returns {io, es, elecTable}.
  auto createTestElectricalSeries = [&](const std::string& path)
      -> std::tuple<std::shared_ptr<BaseIO>,
                    std::shared_ptr<NWB::ElectricalSeries>,
                    std::shared_ptr<NWB::ElectrodesTable>>
  {
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();
    io->createGroup("/general");
    io->createGroup("/general/extracellular_ephys");

    auto device = NWB::Device::create(devicePath, io);
    device->initialize(NWB::Device::Spec()
                           .withDescription("description")
                           .withManufacturer("unknown"));
    auto elecGroup = NWB::ElectrodeGroup::create(electrodePath, io);
    elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                              .withDescription("description")
                              .withLocation("unknown")
                              .withDevice(device));

    auto elecTable = NWB::ElectrodesTable::create(io);
    Status elecTableStatus = elecTable->initialize(
        NWB::ElectrodesTable::Spec().withDescription("description"));
    REQUIRE(elecTableStatus == Status::Success);
    elecTable->addElectrodes(mockArrays[0]);
    elecTableStatus = elecTable->finalize();
    REQUIRE(elecTableStatus == Status::Success);

    auto es = NWB::ElectricalSeries::create(dataPath, io);
    IO::ArrayDataSetConfig config(
        dataType, SizeArray {0, mockArrays[0].size()}, SizeArray {1, 1});
    es->initialize(NWB::ElectricalSeries::Spec()
                       .withData(config)
                       .withChannelVector(mockArrays[0])
                       .withDescription("no description"));

    return {io, es, elecTable};
  };

  SECTION("test writing channels")
  {
    std::string path = getTestFilePath("ElectricalSeries.h5");
    auto [io, es, elecTable] = createTestElectricalSeries(path);

    // Confirm that the electrode table is created correctly
    auto readColNames = elecTable->readColNames()->values().data;
    std::vector<std::string> expectedColNames = {
        "location", "group_name", "group"};
    REQUIRE(readColNames == expectedColNames);

    // write channel data
    for (SizeType ch = 0; ch < numChannels; ++ch) {
      es->writeChannel(
          ch, numSamples, mockData[ch].data(), mockTimestamps.data());
    }
    io->flush();
    io->close();

    // Read data back from file
    std::unique_ptr<H5::H5File> file =
        std::make_unique<H5::H5File>(path, H5F_ACC_RDONLY);
    std::unique_ptr<H5::DataSet> dataset =
        std::make_unique<H5::DataSet>(file->openDataSet(dataPath + "/data"));
    std::vector<std::vector<float>> dataOut(numChannels,
                                            std::vector<float>(numSamples));
    float* buffer = new float[numSamples * numChannels];

    H5::DataSpace fSpace = dataset->getSpace();
    hsize_t dims[1] = {numSamples * numChannels};
    H5::DataSpace mSpace(1, dims);
    dataset->read(buffer, H5::PredType::NATIVE_FLOAT, mSpace, fSpace);

    for (SizeType i = 0; i < numChannels; ++i) {
      for (SizeType j = 0; j < numSamples; ++j) {
        dataOut[i][j] = buffer[j * numChannels + i];
      }
    }
    delete[] buffer;
    REQUIRE_THAT(dataOut[0], Catch::Matchers::Approx(mockData[0]).margin(1));
    REQUIRE_THAT(dataOut[1], Catch::Matchers::Approx(mockData[1]).margin(1));
  }

  SECTION("test samples recorded tracking")
  {
    std::string path = getTestFilePath("ElectricalSeriesSampleTracking.h5");
    auto [io, es, elecTable] = createTestElectricalSeries(path);

    // Confirm that the electrode table is created correctly
    auto readColNames = elecTable->readColNames()->values().data;
    std::vector<std::string> expectedColNames = {
        "location", "group_name", "group"};
    REQUIRE(readColNames == expectedColNames);

    // write channel data in segments
    for (SizeType ch = 0; ch < numChannels; ++ch) {
      SizeType samplesRecorded = 0;
      for (SizeType b = 0; b * bufferSize < numSamples; b += 1) {
        // copy chunk of data
        std::copy(
            mockData[ch].begin() + static_cast<std::ptrdiff_t>(samplesRecorded),
            mockData[ch].begin()
                + static_cast<std::ptrdiff_t>(samplesRecorded + bufferSize),
            dataBuffer.begin());
        std::copy(
            mockTimestamps.begin()
                + static_cast<std::ptrdiff_t>(samplesRecorded),
            mockTimestamps.begin()
                + static_cast<std::ptrdiff_t>(samplesRecorded + bufferSize),
            timestampsBuffer.begin());

        es->writeChannel(
            ch, dataBuffer.size(), dataBuffer.data(), timestampsBuffer.data());
        samplesRecorded += bufferSize;
      }
    }
    io->close();

    // Read data back from file
    std::unique_ptr<H5::H5File> file =
        std::make_unique<H5::H5File>(path, H5F_ACC_RDONLY);
    std::unique_ptr<H5::DataSet> dataset =
        std::make_unique<H5::DataSet>(file->openDataSet(dataPath + "/data"));
    std::vector<std::vector<float>> dataOut(numChannels,
                                            std::vector<float>(numSamples));
    float* buffer = new float[numSamples * numChannels];

    H5::DataSpace fSpace = dataset->getSpace();
    hsize_t dims[1] = {numSamples * numChannels};
    H5::DataSpace mSpace(1, dims);
    dataset->read(buffer, H5::PredType::NATIVE_FLOAT, mSpace, fSpace);

    for (SizeType i = 0; i < numChannels; ++i) {
      for (SizeType j = 0; j < numSamples; ++j) {
        dataOut[i][j] = buffer[j * numChannels + i];
      }
    }
    delete[] buffer;
    REQUIRE_THAT(dataOut[0], Catch::Matchers::Approx(mockData[0]).margin(1));
    REQUIRE_THAT(dataOut[1], Catch::Matchers::Approx(mockData[1]).margin(1));
  }

  SECTION("test writing interleaved multichannel data")
  {
    // setup io object and electrical series
    std::string path = getTestFilePath("ElectricalSeriesMultichannel.h5");
    auto [io, es, elecTable] = createTestElectricalSeries(path);

    // Build interleaved buffer as 2D array: interleavedData[t][ch]
    std::array<std::array<float, numChannels>, numSamples> interleavedData;
    for (SizeType t = 0; t < numSamples; ++t) {
      for (SizeType ch = 0; ch < numChannels; ++ch) {
        interleavedData[t][ch] = mockData[ch][t];
      }
    }

    // Write all channels at once using the new writeAllChannels method
    Status writeStatus = es->writeAllChannels(
        numSamples, interleavedData.data(), mockTimestamps.data());
    REQUIRE(writeStatus == Status::Success);

    io->flush();
    io->close();
    std::unique_ptr<H5::H5File> file =
        std::make_unique<H5::H5File>(path, H5F_ACC_RDONLY);
    std::unique_ptr<H5::DataSet> dataset =
        std::make_unique<H5::DataSet>(file->openDataSet(dataPath + "/data"));
    float* readBuffer = new float[numSamples * numChannels];

    H5::DataSpace fSpace = dataset->getSpace();
    hsize_t dims[1] = {numSamples * numChannels};
    H5::DataSpace mSpace(1, dims);
    dataset->read(readBuffer, H5::PredType::NATIVE_FLOAT, mSpace, fSpace);

    std::vector<std::vector<float>> dataOut(numChannels,
                                            std::vector<float>(numSamples));
    for (SizeType i = 0; i < numChannels; ++i) {
      for (SizeType j = 0; j < numSamples; ++j) {
        dataOut[i][j] = readBuffer[j * numChannels + i];
      }
    }
    delete[] readBuffer;
    REQUIRE_THAT(dataOut[0], Catch::Matchers::Approx(mockData[0]).margin(1));
    REQUIRE_THAT(dataOut[1], Catch::Matchers::Approx(mockData[1]).margin(1));
  }

  SECTION("test writing interleaved multichannel data in segments")
  {
    // setup io object and electrical series
    std::string path =
        getTestFilePath("ElectricalSeriesMultichannelSegmented.h5");
    auto [io, es, elecTable] = createTestElectricalSeries(path);

    // Build interleaved buffer as 2D array: interleavedData[t][ch]
    std::array<std::array<float, numChannels>, numSamples> interleavedData;
    for (SizeType t = 0; t < numSamples; ++t) {
      for (SizeType ch = 0; ch < numChannels; ++ch) {
        interleavedData[t][ch] = mockData[ch][t];
      }
    }

    // Write in chunks using writeData
    SizeType samplesRecorded = 0;
    while (samplesRecorded < numSamples) {
      SizeType chunkSamples =
          std::min(bufferSize, numSamples - samplesRecorded);
      Status writeStatus =
          es->writeAllChannels(chunkSamples,
                               interleavedData.data() + samplesRecorded,
                               mockTimestamps.data() + samplesRecorded);
      REQUIRE(writeStatus == Status::Success);
      samplesRecorded += chunkSamples;
    }

    io->close();

    // Read data back and verify
    std::unique_ptr<H5::H5File> file =
        std::make_unique<H5::H5File>(path, H5F_ACC_RDONLY);
    std::unique_ptr<H5::DataSet> dataset =
        std::make_unique<H5::DataSet>(file->openDataSet(dataPath + "/data"));
    float* readBuffer = new float[numSamples * numChannels];

    H5::DataSpace fSpace = dataset->getSpace();
    hsize_t dims[1] = {numSamples * numChannels};
    H5::DataSpace mSpace(1, dims);
    dataset->read(readBuffer, H5::PredType::NATIVE_FLOAT, mSpace, fSpace);

    std::vector<std::vector<float>> dataOut(numChannels,
                                            std::vector<float>(numSamples));
    for (SizeType i = 0; i < numChannels; ++i) {
      for (SizeType j = 0; j < numSamples; ++j) {
        dataOut[i][j] = readBuffer[j * numChannels + i];
      }
    }
    delete[] readBuffer;
    REQUIRE_THAT(dataOut[0], Catch::Matchers::Approx(mockData[0]).margin(1));
    REQUIRE_THAT(dataOut[1], Catch::Matchers::Approx(mockData[1]).margin(1));
  }

  SECTION("continue writing after reopening the file")
  {
    std::string path = getTestFilePath("ElectricalSeriesReopen.h5");
    {
      auto [io, es, elecTable] = createTestElectricalSeries(path);
      // Write the first 10 samples of all channels
      std::vector<float> block(10 * numChannels, 1.0f);
      REQUIRE(es->writeAllChannels(10, block.data(), mockTimestamps.data())
              == Status::Success);
      io->close();
    }

    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open(FileMode::ReadWrite);
    auto es = NWB::RegisteredType::create<NWB::ElectricalSeries>(dataPath, io);
    // The position of the data starts at 0 after reopening the file. Set it
    // to the end of the data before the first write to continue after it.
    auto dataRecorder = es->recordData();
    REQUIRE(dataRecorder->getPosition()[0] == 0);
    REQUIRE(dataRecorder->setPosition(dataRecorder->getShape()[0])
            == Status::Success);
    std::vector<float> block(5 * numChannels, 2.0f);
    REQUIRE(es->writeAllChannels(5, block.data(), mockTimestamps.data())
            == Status::Success);
    std::vector<float> channel(5, 3.0f);
    for (SizeType ch = 0; ch < numChannels; ++ch) {
      REQUIRE(es->writeChannel(ch, 5, channel.data(), mockTimestamps.data())
              == Status::Success);
    }
    // A channel index out of range fails instead of writing out of bounds
    REQUIRE(
        es->writeChannel(numChannels, 5, channel.data(), mockTimestamps.data())
        == Status::Failure);
    io->flush();

    auto data = es->readData<float>()->values();
    REQUIRE(data.shape == SizeArray {20, numChannels});
    REQUIRE(data.data[0] == Catch::Approx(1.0f));
    REQUIRE(data.data[10 * numChannels] == Catch::Approx(2.0f));
    REQUIRE(data.data[15 * numChannels] == Catch::Approx(3.0f));
    io->close();
  }

  SECTION("test channelsAtSameSampleOffset")
  {
    // setup io object and electrical series
    std::string path = getTestFilePath("ElectricalSeriesChannelOffset.h5");
    auto [io, es, elecTable] = createTestElectricalSeries(path);

    // Immediately after initialize all per-channel counters are 0 → same
    // offset, so the function should return true.
    REQUIRE(es->channelsAtSameSampleOffset() == true);

    // Write the same number of samples to every channel; offsets remain
    // equal, so the function should still return true.
    es->writeChannel(0, bufferSize, mockData[0].data(), mockTimestamps.data());
    es->writeChannel(1, bufferSize, mockData[1].data(), mockTimestamps.data());
    REQUIRE(es->channelsAtSameSampleOffset() == true);

    // Write only to channel 0 so that its offset now exceeds channel 1's.
    // The function should report false, and writeAllChannels should fail.
    es->writeChannel(0, bufferSize, mockData[0].data(), mockTimestamps.data());
    REQUIRE(es->channelsAtSameSampleOffset() == false);

    // writeAllChannels must return Failure when offsets differ.
    std::array<std::array<float, numChannels>, bufferSize> interleavedData {};
    Status writeStatus = es->writeAllChannels(
        bufferSize, interleavedData.data(), mockTimestamps.data());
    REQUIRE(writeStatus == Status::Failure);

    // Restore balance: write the same number of samples to channel 1.
    es->writeChannel(1, bufferSize, mockData[1].data(), mockTimestamps.data());
    REQUIRE(es->channelsAtSameSampleOffset() == true);

    // After rebalancing, writeAllChannels should succeed.
    writeStatus = es->writeAllChannels(
        bufferSize, interleavedData.data(), mockTimestamps.data());
    REQUIRE(writeStatus == Status::Success);

    io->close();
  }

  SECTION("test writing electrodes")
  {
    std::vector<Types::ChannelVector> mockArraysElectrodes =
        getMockChannelArrays(4);

    // setup io object
    std::string path = getTestFilePath("ElectricalSeriesElectrodes.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();
    io->createGroup("/general");
    io->createGroup("/general/extracellular_ephys");

    // setup device and electrode group
    auto device = NWB::Device::create(devicePath, io);
    device->initialize(NWB::Device::Spec()
                           .withDescription("description")
                           .withManufacturer("unknown"));
    auto elecGroup = NWB::ElectrodeGroup::create(electrodePath, io);
    elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                              .withDescription("description")
                              .withLocation("unknown")
                              .withDevice(device));

    // setup electrode table
    auto elecTable = NWB::ElectrodesTable::create(io);
    elecTable->initialize(
        NWB::ElectrodesTable::Spec().withDescription("description"));
    elecTable->addElectrodes(mockArraysElectrodes[0]);
    elecTable->finalize();

    // setup electrical series
    auto es = NWB::ElectricalSeries::create(dataPath, io);
    IO::ArrayDataSetConfig config(BaseDataType::F32,
                                  SizeArray {0, mockArrays[0].size()},
                                  SizeArray {1, 1});
    es->initialize(NWB::ElectricalSeries::Spec()
                       .withData(config)
                       .withChannelVector(mockArraysElectrodes[0])
                       .withDescription("no description"));
    io->close();

    // // read the data back in
    io = createIO("HDF5", path);
    io->open();

    // Verify electrodes dataset exists and contains correct data
    auto readElectricalSeries =
        NWB::RegisteredType::create<NWB::ElectricalSeries>(dataPath, io);
    auto readElectrodesWrapper = readElectricalSeries->readElectrodes();
    auto readElectrodesValues = readElectrodesWrapper->values();
    for (size_t i = 0; i < mockArraysElectrodes[0].size(); ++i) {
      REQUIRE(static_cast<SizeType>(readElectrodesValues.data[i])
              == mockArraysElectrodes[0][i].getGlobalIndex());
    }

    // Verify dataset attributes
    auto readElectrodesDescriptionWrapper =
        readElectricalSeries->readElectrodesDescription();
    auto readElectrodesDescriptionValues =
        readElectrodesDescriptionWrapper->values().data[0];
    REQUIRE(readElectrodesDescriptionValues
            == "the electrodes that generated this electrical series");

    // Read the references to the ElectrodesTable
    auto readElectrodesTable = readElectricalSeries->readElectrodesTable();
    REQUIRE(readElectrodesTable != nullptr);
    REQUIRE(readElectrodesTable->getPath()
            == AQNWB::NWB::ElectrodesTable::electrodesTablePath);
  }

  SECTION("test reading electrodes")
  {
    std::vector<Types::ChannelVector> mockArraysElectrodes =
        getMockChannelArrays(4);

    // setup io object
    std::string path = getTestFilePath("ElectrodesTableRead.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();
    io->createGroup("/general");
    io->createGroup("/general/extracellular_ephys");

    // setup device and electrode group
    auto device = NWB::Device::create(devicePath, io);
    device->initialize(NWB::Device::Spec()
                           .withDescription("description")
                           .withManufacturer("unknown"));
    auto elecGroup = NWB::ElectrodeGroup::create(electrodePath, io);
    elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                              .withDescription("description")
                              .withLocation("unknown")
                              .withDevice(device));

    // setup electrode table
    auto elecTable = NWB::ElectrodesTable::create(io);
    elecTable->initialize(
        NWB::ElectrodesTable::Spec().withDescription("description"));
    elecTable->addElectrodes(mockArraysElectrodes[0]);
    elecTable->finalize();

    // // read the data back in
    io = createIO("HDF5", path);
    io->open();

    // Confirm the typename in the file
    AQNWB::IO::DataBlockGeneric typeData = io->readAttribute(AQNWB::mergePaths(
        AQNWB::NWB::ElectrodesTable::electrodesTablePath, "neurodata_type"));
    auto typeBlock = AQNWB::IO::DataBlock<std::string>::fromGeneric(typeData);
    std::string typeName = typeBlock.data[0];
    REQUIRE(typeName == "ElectrodesTable");

    // Read using the RegisteredType::create where we infer the type from the
    // file This should result in a `ElectrodesTable` object
    std::string electrodesTableTypeName2 =
        io->getFullTypeName(AQNWB::NWB::ElectrodesTable::electrodesTablePath);
    REQUIRE(electrodesTableTypeName2 == "core::ElectrodesTable");
    auto readElectrodesTable2 = AQNWB::NWB::RegisteredType::create(
        AQNWB::NWB::ElectrodesTable::electrodesTablePath, io);
    REQUIRE(readElectrodesTable2->getFullTypeName() == "core::ElectrodesTable");
    auto readElectrodesTable2Cast =
        std::dynamic_pointer_cast<AQNWB::NWB::ElectrodesTable>(
            readElectrodesTable2);
    REQUIRE(readElectrodesTable2Cast != nullptr);

    // Testing backward compatibility of ElectrodesTable with NWB <=2.8
    // To test for older files, we modify the neurodata_type attribute for our
    // ElectrodesTable to be DynamicTable instead
    io->createAttribute("DynamicTable",
                        AQNWB::NWB::ElectrodesTable::electrodesTablePath,
                        "neurodata_type",
                        true);
    // read to confirm the overwrite worked
    typeData = io->readAttribute(AQNWB::mergePaths(
        AQNWB::NWB::ElectrodesTable::electrodesTablePath, "neurodata_type"));
    auto typeBlock2 = AQNWB::IO::DataBlock<std::string>::fromGeneric(typeData);
    typeName = typeBlock2.data[0];
    REQUIRE(typeName == "DynamicTable");

    // Ensure the mapping of the typename in the I/O works
    std::string electrodesTableTypeName3 =
        io->getFullTypeName(AQNWB::NWB::ElectrodesTable::electrodesTablePath);
    REQUIRE(electrodesTableTypeName3 == "core::ElectrodesTable");

    // Ensure that reading with ElectrodesTable type directly still works as
    // expected
    auto readElectrodesTable4 =
        AQNWB::NWB::RegisteredType::create<AQNWB::NWB::ElectrodesTable>(
            AQNWB::NWB::ElectrodesTable::electrodesTablePath, io);
    REQUIRE(readElectrodesTable4 != nullptr);
    REQUIRE(readElectrodesTable4->getFullTypeName() == "core::ElectrodesTable");

    // Confirm that reading with the generic approach where the type is being
    // read from the file, also still works. I.e., confirm that the remapping to
    // the ElectrodesTable type is working as expected
    auto readElectrodesTable5 = AQNWB::NWB::RegisteredType::create(
        AQNWB::NWB::ElectrodesTable::electrodesTablePath, io);
    REQUIRE(readElectrodesTable5 != nullptr);
    REQUIRE(readElectrodesTable5->getFullTypeName() == "core::ElectrodesTable");
    auto readElectrodesTable5_cast =
        std::dynamic_pointer_cast<AQNWB::NWB::ElectrodesTable>(
            readElectrodesTable5);
    REQUIRE(readElectrodesTable5_cast != nullptr);
  }
}

TEST_CASE("SpikeEventSeries", "[ecephys]")
{
  // setup recording info
  SizeType numSamples = 32;
  SizeType numEvents = 10;
  std::string dataPath = "/sesdata";
  BaseDataType dataType = BaseDataType::F32;
  std::vector<double> mockTimestamps = getMockTimestamps(numEvents, 1);
  std::string devicePath = "/device";

  SECTION("test writing events - events x channels x samples")
  {
    // setup mock data
    SizeType numChannels = 4;
    std::vector<Types::ChannelVector> mockArrays =
        getMockChannelArrays(numChannels);
    std::vector<std::vector<float>> mockData =
        getMockData2D(numSamples * numChannels, numEvents);
    std::string electrodePath =
        "/general/extracellular_ephys/" + mockArrays[0][0].getGroupName();

    // setup io object
    std::string path = getTestFilePath("SpikeEventSeries3D.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();
    io->createGroup("/general");
    io->createGroup("/general/extracellular_ephys");

    // setup device and electrode group
    auto device = NWB::Device::create(devicePath, io);
    device->initialize(NWB::Device::Spec()
                           .withDescription("description")
                           .withManufacturer("unknown"));
    auto elecGroup = NWB::ElectrodeGroup::create(electrodePath, io);
    elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                              .withDescription("description")
                              .withLocation("unknown")
                              .withDevice(device));

    // setup electrode table, device, and electrode group
    auto elecTable = NWB::ElectrodesTable::create(io);
    Status elecTableStatus = elecTable->initialize(
        NWB::ElectrodesTable::Spec().withDescription("description"));
    REQUIRE(elecTableStatus == Status::Success);
    elecTable->addElectrodes(mockArrays[0]);
    elecTableStatus = elecTable->finalize();
    REQUIRE(elecTableStatus == Status::Success);

    // setup electrical series
    auto ses = NWB::SpikeEventSeries::create(dataPath, io);
    IO::ArrayDataSetConfig config(
        dataType, SizeArray {0, numChannels, numSamples}, SizeArray {8, 1, 1});
    ses->initialize(NWB::SpikeEventSeries::Spec()
                        .withData(config)
                        .withChannelVector(mockArrays[0])
                        .withDescription("no description"));

    // write channel data
    for (SizeType e = 0; e < numEvents; ++e) {
      double timestamp = mockTimestamps[e];
      ses->writeSpike(numSamples, numChannels, mockData[e].data(), &timestamp);
    }
    io->close();

    // Read data back from file
    std::unique_ptr<H5::H5File> file =
        std::make_unique<H5::H5File>(path, H5F_ACC_RDONLY);
    std::unique_ptr<H5::DataSet> dataset =
        std::make_unique<H5::DataSet>(file->openDataSet(dataPath + "/data"));
    std::vector<std::vector<float>> dataOut(
        numEvents, std::vector<float>(numSamples * numChannels));
    float* buffer = new float[numEvents * numSamples * numChannels];

    H5::DataSpace fSpace = dataset->getSpace();
    hsize_t dims[3];
    fSpace.getSimpleExtentDims(dims, NULL);
    dataset->read(buffer, H5::PredType::NATIVE_FLOAT, fSpace, fSpace);

    for (SizeType i = 0; i < numEvents; ++i) {
      for (SizeType j = 0; j < (numSamples * numChannels); ++j) {
        dataOut[i][j] = buffer[i * (numSamples * numChannels) + j];
      }
    }
    delete[] buffer;
    REQUIRE_THAT(dataOut[0], Catch::Matchers::Approx(mockData[0]).margin(1));
    REQUIRE_THAT(dataOut[1], Catch::Matchers::Approx(mockData[1]).margin(1));
  }

  SECTION("continue writing events after reopening the file")
  {
    SizeType numChannels = 1;
    std::vector<Types::ChannelVector> mockArrays =
        getMockChannelArrays(numChannels);
    std::string electrodePath =
        "/general/extracellular_ephys/" + mockArrays[0][0].getGroupName();
    std::string path = getTestFilePath("SpikeEventSeriesReopen.h5");
    std::vector<float> spike(numSamples, 1.0f);
    double timestamp = 1.0;
    {
      std::shared_ptr<BaseIO> io = createIO("HDF5", path);
      io->open();
      io->createGroup("/general");
      io->createGroup("/general/extracellular_ephys");
      auto device = NWB::Device::create(devicePath, io);
      REQUIRE(device->initialize(NWB::Device::Spec().withDescription("d"))
              == Status::Success);
      auto elecGroup = NWB::ElectrodeGroup::create(electrodePath, io);
      REQUIRE(elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                                        .withDescription("d")
                                        .withLocation("unknown")
                                        .withDevice(device))
              == Status::Success);
      auto elecTable = NWB::ElectrodesTable::create(io);
      REQUIRE(elecTable->initialize(
                  NWB::ElectrodesTable::Spec().withDescription("description"))
              == Status::Success);
      elecTable->addElectrodes(mockArrays[0]);
      REQUIRE(elecTable->finalize() == Status::Success);
      auto ses = NWB::SpikeEventSeries::create(dataPath, io);
      REQUIRE(ses->initialize(NWB::SpikeEventSeries::Spec()
                                  .withData(IO::ArrayDataSetConfig(
                                      dataType,
                                      SizeArray {0, numSamples},
                                      SizeArray {8, numSamples}))
                                  .withChannelVector(mockArrays[0])
                                  .withDescription("no description"))
              == Status::Success);
      for (int e = 0; e < 3; ++e) {
        REQUIRE(ses->writeSpike(numSamples, 1, spike.data(), &timestamp)
                == Status::Success);
      }
      io->close();
    }

    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open(FileMode::ReadWrite);
    auto ses = NWB::RegisteredType::create<NWB::SpikeEventSeries>(dataPath, io);
    // Set the position of the data to the end of the events in the file to
    // continue after them
    REQUIRE(ses->recordData()->setPosition(3) == Status::Success);
    REQUIRE(ses->writeSpike(numSamples, 1, spike.data(), &timestamp)
            == Status::Success);
    io->flush();
    REQUIRE(ses->readData<float>()->values().shape
            == SizeArray {4, numSamples});
    io->close();
  }

  SECTION("test writing events - events x samples")
  {
    // setup mock data
    std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(1);
    std::vector<std::vector<float>> mockData =
        getMockData2D(numSamples, numEvents);
    std::string electrodePath =
        "/general/extracellular_ephys/" + mockArrays[0][0].getGroupName();

    // setup io object
    std::string path = getTestFilePath("SpikeEventSeries2D.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();
    io->createGroup("/general");
    io->createGroup("/general/extracellular_ephys");

    // setup device and electrode group
    auto device = NWB::Device::create(devicePath, io);
    device->initialize(NWB::Device::Spec()
                           .withDescription("description")
                           .withManufacturer("unknown"));
    auto elecGroup = NWB::ElectrodeGroup::create(electrodePath, io);
    elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                              .withDescription("description")
                              .withLocation("unknown")
                              .withDevice(device));

    // setup electrode table, device, and electrode group
    auto elecTable = NWB::ElectrodesTable::create(io);
    Status elecTableStatus = elecTable->initialize(
        NWB::ElectrodesTable::Spec().withDescription("description"));
    REQUIRE(elecTableStatus == Status::Success);
    elecTable->addElectrodes(mockArrays[0]);
    elecTableStatus = elecTable->finalize();
    REQUIRE(elecTableStatus == Status::Success);

    // setup electrical series
    auto ses = NWB::SpikeEventSeries::create(dataPath, io);
    IO::ArrayDataSetConfig config(
        dataType, SizeArray {0, numSamples}, SizeArray {8, 1});
    ses->initialize(NWB::SpikeEventSeries::Spec()
                        .withData(config)
                        .withChannelVector(mockArrays[0])
                        .withDescription("no description"));

    // write channel data
    for (SizeType e = 0; e < numEvents; ++e) {
      double timestamp = mockTimestamps[e];
      ses->writeSpike(numSamples, 1, mockData[e].data(), &timestamp);
    }
    io->close();

    // Read data back from file
    std::unique_ptr<H5::H5File> file =
        std::make_unique<H5::H5File>(path, H5F_ACC_RDONLY);
    std::unique_ptr<H5::DataSet> dataset =
        std::make_unique<H5::DataSet>(file->openDataSet(dataPath + "/data"));
    std::vector<std::vector<float>> dataOut(numEvents,
                                            std::vector<float>(numSamples));
    float* buffer = new float[numEvents * numSamples];

    H5::DataSpace fSpace = dataset->getSpace();
    hsize_t dims[3];
    fSpace.getSimpleExtentDims(dims, NULL);
    dataset->read(buffer, H5::PredType::NATIVE_FLOAT, fSpace, fSpace);

    for (SizeType i = 0; i < numEvents; ++i) {
      for (SizeType j = 0; j < (numSamples); ++j) {
        dataOut[i][j] = buffer[i * (numSamples) + j];
      }
    }
    delete[] buffer;
    REQUIRE_THAT(dataOut[0], Catch::Matchers::Approx(mockData[0]).margin(1));
    REQUIRE_THAT(dataOut[1], Catch::Matchers::Approx(mockData[1]).margin(1));
  }
}

TEST_CASE("appendSamples keeps the writers of the ecephys series consistent",
          "[ecephys]")
{
  std::string path = getTestFilePath("testAppendSamplesEcephysWriters.h5");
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

  io->close();
}

TEST_CASE("ElectricalSeries::Spec", "[ecephys]")
{
  IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0}, {10});
  Types::ChannelVector channels = getMockChannelArrays(2, 1)[0];

  SECTION("default values")
  {
    REQUIRE(NWB::ElectricalSeries::Spec().unit == "volts");
    REQUIRE(NWB::ElectricalSeries::Spec().useChannelConversion);
  }

  SECTION("validation")
  {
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

  SECTION("a missing electrodes table writes nothing")
  {
    std::string path = getTestFilePath("testElectricalSeriesSpecNoTable.h5");
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();
    auto es = NWB::ElectricalSeries::create("/es", io);
    REQUIRE(es->initialize(NWB::ElectricalSeries::Spec()
                               .withData(IO::ArrayDataSetConfig(
                                   IO::BaseDataType::F32, {0, 2}, {10, 2}))
                               .withChannelVector(channels))
            == Status::Failure);
    REQUIRE_FALSE(io->objectExists("/es"));
    io->close();
  }
}

// Disable deprecation warnings to test the deprecated positional initialize
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)
#endif

TEST_CASE("Deprecated positional initialize of the ecephys series", "[ecephys]")
{
  std::string path = getTestFilePath("testEcephysDeprecatedInitialize.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(2, 1);
  std::string groupName = mockArrays[0][0].getGroupName();
  io->createGroup("/general");
  io->createGroup("/general/devices");
  io->createGroup("/general/extracellular_ephys");
  auto device = NWB::Device::create("/general/devices/" + groupName, io);
  REQUIRE(device->initialize(NWB::Device::Spec()) == Status::Success);
  auto elecGroup = NWB::ElectrodeGroup::create(
      "/general/extracellular_ephys/" + groupName, io);
  REQUIRE(elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                                    .withDescription("description")
                                    .withLocation("unknown")
                                    .withDevice(device))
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
  io->close();

  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readEs =
      NWB::RegisteredType::create<NWB::ElectricalSeries>("/es", readIO);
  // the comments of the deprecated method are taken from the first channel
  REQUIRE(readEs->readComments()->values().data[0]
          == mockArrays[0][0].getComments());
  readIO->close();
}

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

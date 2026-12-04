
#include <algorithm>
#include <numeric>  // for std::iota

#include <catch2/catch_test_macros.hpp>

#include "Channel.hpp"
#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/RecordingObjects.hpp"
#include "io/hdf5/HDF5IO.hpp"
#include "io/nwbio_utils.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/ecephys/ElectricalSeries.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "nwb/file/Subject.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("workflowExamples")
{
  SECTION("write workflow")
  {
    // 0. setup mock data
    SizeType numChannels = 4;
    SizeType numSamples = 300;
    SizeType samplesRecorded = 0;
    SizeType bufferSize = numSamples / 10;
    std::vector<float> dataBuffer(bufferSize);
    std::vector<double> timestampsBuffer(bufferSize);

    std::vector<Types::ChannelVector> mockRecordingArrays =
        getMockChannelArrays();
    std::vector<std::string> mockChannelNames =
        getMockChannelArrayNames("esdata");
    std::vector<std::vector<float>> mockData =
        getMockData2D(numSamples, numChannels);
    std::vector<double> mockTimestamps = getMockTimestamps(numSamples);

    std::string path = getTestFilePath("exampleRecording.nwb");
    // [example_workflow_io_snippet]
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();
    // [example_workflow_io_snippet]
    REQUIRE(io->isOpen());

    // [example_workflow_nwbfile_snippet]
    auto nwbfile = NWB::NWBFile::create(io);
    auto subjectSpec =
        AQNWB::NWB::Subject::Spec()
            .withSubjectId("mouse001")
            .withSpecies("Mus musculus")
            .withSex("M")
            .withAge("P90D")
            .withDescription(
                "Wild type mouse used for electrophysiology study");
    std::string currentTime = getCurrentTime();
    auto generalMetadataSpec =
        NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
            "data collection info");
    Status initStatus =
        nwbfile->initialize(NWB::NWBFile::Spec()
                                .withIdentifier(generateUuid())
                                .withSessionDescription("a recording session")
                                .withSessionStartTime(currentTime)
                                .withTimestampsReferenceTime(currentTime)
                                .withSubject(subjectSpec)
                                .withGeneralMetadata(generalMetadataSpec));
    AQNWB::checkStatus(initStatus, "NWBFile initialization");
    // [example_workflow_nwbfile_snippet]
    REQUIRE(initStatus == Status::Success);

    // [example_workflow_electrodes_table_snippet]
    auto elecTable = nwbfile->createElectrodesTable(mockRecordingArrays);
    Status elecTableStatus = intToStatus(elecTable != nullptr);
    AQNWB::checkStatus(elecTableStatus, "ElectrodesTable creation");
    // [example_workflow_electrodes_table_snippet]
    REQUIRE(elecTableStatus == Status::Success);

    // [example_workflow_datasets_snippet]
    std::vector<SizeType> containerIndexes = {};
    Status elecSeriesStatus =
        nwbfile->createElectricalSeries(mockRecordingArrays,
                                        mockChannelNames,
                                        BaseDataType::I16,
                                        containerIndexes);
    AQNWB::checkStatus(elecSeriesStatus, "ElectricalSeries creation");
    // [example_workflow_datasets_snippet]
    REQUIRE(elecSeriesStatus == Status::Success);

    // [example_workflow_recording_containers_snippet]
    // RecordingObjects are now automatically managed by the IO object
    auto recordingObjects = io->getRecordingObjects();
    std::cout << recordingObjects->toString() << std::endl;
    // [example_workflow_recording_containers_snippet]

    // [example_workflow_start_snippet]
    Status startRecordingStatus = io->startRecording();
    AQNWB::checkStatus(startRecordingStatus, "Start recording");
    // [example_workflow_start_snippet]
    REQUIRE(startRecordingStatus == Status::Success);

    // write data during the recording
    bool isRecording = true;
    while (isRecording) {
      // write data to the file for each channel
      for (SizeType i = 0; i < containerIndexes.size(); ++i) {
        const auto& channelVector = mockRecordingArrays[i];
        for (const auto& channel : channelVector) {
          // copy data into buffer
          std::copy(
              mockData[channel.getGlobalIndex()].begin()
                  + static_cast<std::ptrdiff_t>(samplesRecorded),
              mockData[channel.getGlobalIndex()].begin()
                  + static_cast<std::ptrdiff_t>(samplesRecorded + bufferSize),
              dataBuffer.begin());
          std::copy(
              mockTimestamps.begin()
                  + static_cast<std::ptrdiff_t>(samplesRecorded),
              mockTimestamps.begin()
                  + static_cast<std::ptrdiff_t>(samplesRecorded + bufferSize),
              timestampsBuffer.begin());

          // Convert float buffer to int16 using channel's bitVolts
          std::unique_ptr<int16_t[]> intBuffer = transformToInt16(
              dataBuffer.size(), channel.getBitVolts(), dataBuffer.data());

          // [example_workflow_write_snippet]
          IO::writeElectricalSeriesData(recordingObjects,
                                        containerIndexes[i],
                                        channel,
                                        dataBuffer.size(),
                                        intBuffer.get(),
                                        timestampsBuffer.data());
          io->flush();
          // [example_workflow_write_snippet]
        }
      }
      // check if recording is done
      samplesRecorded += dataBuffer.size();
      if (samplesRecorded >= numSamples) {
        isRecording = false;
      }
    }

    // Build a row-major interleaved int16_t buffer [bufferSize × numChInArray0]
    // for the first ElectricalSeries (channels 0..1 of mockRecordingArrays[0])
    // and write all channels in a single call. Reuse the first bufferSize
    // samples. All mock channels share the same bitVolts conversion factor.
    SizeType numChInArray0 = mockRecordingArrays[0].size();
    float bitVolts = mockRecordingArrays[0][0].getBitVolts();
    std::vector<float> floatBuf(bufferSize * numChInArray0);
    std::vector<double> allChTimestamps(bufferSize);
    for (SizeType t = 0; t < bufferSize; ++t) {
      for (SizeType c = 0; c < numChInArray0; ++c) {
        floatBuf[t * numChInArray0 + c] =
            mockData[mockRecordingArrays[0][c].getGlobalIndex()][t];
      }
      allChTimestamps[t] = mockTimestamps[t];
    }
    std::unique_ptr<int16_t[]> allChBuf =
        transformToInt16(bufferSize * numChInArray0, bitVolts, floatBuf.data());

    // [example_workflow_write_allchannels_snippet]
    // Pass the row-major interleaved int16_t buffer [bufferSize x numChannels]
    // directly. Pass nullptr for controlInput when no per-sample control data
    // is needed.
    IO::writeElectricalSeriesData(recordingObjects,
                                  containerIndexes[0],
                                  bufferSize,
                                  allChBuf.get(),
                                  allChTimestamps.data(),
                                  nullptr);
    io->flush();
    // [example_workflow_write_allchannels_snippet]

    // [example_workflow_advanced_snippet]
    // Get the ElectricalSeries container
    auto container0 = recordingObjects->getRecordingObject(containerIndexes[0]);
    auto electricalSeries0 =
        std::dynamic_pointer_cast<NWB::ElectricalSeries>(container0);
    // Get the BaseRecordingData object for updating the data and timestamps
    auto recordingData0 = electricalSeries0->recordData();
    auto timestampsData0 = electricalSeries0->recordTimestamps();
    // Manually write timestamps and data to the file
    Status writeDataStatus =
        recordingData0->writeDataBlock({bufferSize, 1},
                                       {samplesRecorded, 0},
                                       BaseDataType::I16,
                                       dataBuffer.data());
    Status writeTimestampsStatus =
        timestampsData0->writeDataBlock({bufferSize},
                                        {samplesRecorded},
                                        BaseDataType::F64,
                                        timestampsBuffer.data());
    AQNWB::checkStatus(writeDataStatus, "Write data");
    AQNWB::checkStatus(writeTimestampsStatus, "Write timestamps");
    // [example_workflow_advanced_snippet]
    REQUIRE(writeDataStatus == Status::Success);
    REQUIRE(writeTimestampsStatus == Status::Success);

    // [example_workflow_stop_snippet]
    io->stopRecording();
    io->close();
    // [example_workflow_stop_snippet]

    // [example_workflow_continue_snippet]
    // Reopen the file and get the ElectricalSeries from the file
    std::shared_ptr<BaseIO> reopenedIO = createIO("HDF5", path);
    reopenedIO->open(FileMode::ReadWrite);
    auto reopenedSeries = NWB::RegisteredType::create<NWB::ElectricalSeries>(
        "/acquisition/esdata0", reopenedIO);
    // Writing starts at position 0 of the data. Set the position to the end
    // of the data in the file to append the new samples after it.
    auto reopenedData = reopenedSeries->recordData();
    SizeType samplesInFile = reopenedData->getShape()[0];
    reopenedData->setPosition(samplesInFile);
    Status appendStatus = reopenedSeries->writeAllChannels(
        bufferSize, allChBuf.get(), allChTimestamps.data());
    AQNWB::checkStatus(appendStatus, "Append data");
    reopenedIO->close();
    // [example_workflow_continue_snippet]
    REQUIRE(appendStatus == Status::Success);

    // The new samples are appended after the data in the file
    std::shared_ptr<BaseIO> readIO = createIO("HDF5", path);
    readIO->open(FileMode::ReadOnly);
    auto readSeries = NWB::RegisteredType::create<NWB::ElectricalSeries>(
        "/acquisition/esdata0", readIO);
    auto appendedData = readSeries->readData<int16_t>()->values();
    REQUIRE(appendedData.shape[0] == samplesInFile + bufferSize);
    REQUIRE(appendedData.data[samplesInFile * numChInArray0] == allChBuf[0]);
    // The timestamps are appended at the same position as the data
    auto appendedTimestamps = readSeries->readTimestamps()->values();
    REQUIRE(appendedTimestamps.shape[0] == samplesInFile + bufferSize);
    REQUIRE(std::equal(allChTimestamps.begin(),
                       allChTimestamps.end(),
                       appendedTimestamps.data.begin()
                           + static_cast<std::ptrdiff_t>(samplesInFile)));
    readIO->close();
  }
}

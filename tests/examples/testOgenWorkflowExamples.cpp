#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/nwbio_utils.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/ogen/OgenUtils.hpp"
#include "nwb/ogen/OptogeneticSeries.hpp"
#include "nwb/ogen/OptogeneticStimulusSite.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("ogenWorkflowExamples", "[ogen]")
{
  std::string path = getTestFilePath("exampleOgenRecording.nwb");

  // [example_ogen_nwbfile_snippet]
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  std::string currentTime = getCurrentTime();
  REQUIRE(
      nwbfile->initialize(NWB::NWBFile::Spec()
                              .withIdentifier(generateUuid())
                              .withSessionDescription("an optogenetics session")
                              .withSessionStartTime(currentTime)
                              .withTimestampsReferenceTime(currentTime)
                              .withSubject(getTestSubjectSpec()))
      == Status::Success);
  // [example_ogen_nwbfile_snippet]

  // [example_ogen_site_snippet]
  // Create the device and the stimulation site
  auto laser = NWB::Device::create("/general/devices/laser", io);
  REQUIRE(laser->initialize(NWB::Device::Spec().withDescription("473 nm laser"))
          == Status::Success);
  auto site = NWB::Ogen::createOptogeneticStimulusSite(
      *nwbfile,
      "site",
      NWB::OptogeneticStimulusSite::Spec()
          .withDescription("Fiber above VISp")
          .withExcitationLambda(473.0f)
          .withLocation("VISp")
          .withDevice(laser));
  // [example_ogen_site_snippet]
  REQUIRE(site != nullptr);

  // [example_ogen_series_snippet]
  // Create the OptogeneticSeries with the applied power sampled at 1 kHz
  auto series = NWB::Ogen::createOptogeneticSeries(
      *nwbfile,
      "OptogeneticSeries",
      NWB::OptogeneticSeries::Spec()
          .withData(IO::ArrayDataSetConfig(IO::BaseDataType::F32, {0}, {1000}))
          .withDescription("Laser power")
          .withStartingTime(0.0)
          .withStartingTimeRate(1000.0f)
          .withSite(site));
  // [example_ogen_series_snippet]
  REQUIRE(series != nullptr);

  // [example_ogen_record_snippet]
  // Record the applied power (in watts) during the stimulation
  io->startRecording();
  std::vector<float> power(1000);
  for (SizeType i = 0; i < power.size(); ++i) {
    power[i] = (i % 100 < 10) ? 0.01f : 0.0f;  // 10 ms pulses at 10 Hz
  }
  for (int block = 0; block < 3; ++block) {
    Status status = IO::appendTimeSeriesData(io->getRecordingObjects(),
                                             series->getRecordingObjectIndex(),
                                             power.size(),
                                             power.data());
    REQUIRE(status == Status::Success);
  }
  io->stopRecording();
  io->close();
  // [example_ogen_record_snippet]

  // [example_ogen_read_snippet]
  // Open the file for reading and read the applied power
  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readSeries = NWB::RegisteredType::create<NWB::OptogeneticSeries>(
      "/acquisition/OptogeneticSeries", readIO);
  auto readPower = readSeries->readData<float>()->values();

  // Follow the link to the stimulation site and its device
  auto readSite = readSeries->readSite();
  std::string location = readSite->readLocation()->values().data[0];
  std::string laserDescription =
      readSite->readDevice()->readDescription()->values().data[0];
  // [example_ogen_read_snippet]

  REQUIRE(readPower.shape == SizeArray {3000});
  REQUIRE(readSeries->readDataUnit()->values().data[0] == "watts");
  REQUIRE(location == "VISp");
  REQUIRE(laserDescription == "473 nm laser");
  REQUIRE(readSite->readDescription()->values().data[0] == "Fiber above VISp");
  REQUIRE(std::abs(readSite->readExcitationLambda()->values().data[0] - 473.0f)
          < 1e-6f);

  // Writing without recording objects fails
  Status nullStatus =
      IO::appendTimeSeriesData(nullptr, 0, power.size(), power.data());
  // cppcheck-suppress knownConditionTrueFalse
  REQUIRE(nullStatus == Status::Failure);
  readIO->close();
}

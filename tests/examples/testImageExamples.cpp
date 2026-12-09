#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/image/ImageSeries.hpp"
#include "testUtils.hpp"

using namespace AQNWB;
using namespace AQNWB::NWB;

TEST_CASE("ImageSeries examples", "[image]")
{
  std::string path = getTestFilePath("ExampleImageSeries.nwb");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto nwbfile = NWBFile::create(io);
  REQUIRE(nwbfile->initialize(NWBFile::Spec()
                                  .withIdentifier(generateUuid())
                                  .withSessionDescription("behavior video")
                                  .withSubject(getTestSubjectSpec()))
          == Status::Success);
  auto camera = Device::create("/general/devices/camera", io);
  REQUIRE(camera->initialize(Device::Spec().withDescription("a camera"))
          == Status::Success);

  auto imageSeries = ImageSeries::create("/acquisition/camera_frames", io);
  // [example_image_series_spec]
  IO::ArrayDataSetConfig config(
      IO::BaseDataType::U16, {0, 32, 24}, {1, 32, 24});
  auto spec = ImageSeries::Spec()
                  .withData(config)
                  .withUnit("n.a.")
                  .withDescription("Raw camera frames")
                  .withStartingTime(0.0)
                  .withStartingTimeRate(30.0f)
                  .withDevice(camera);
  // [example_image_series_spec]
  REQUIRE(imageSeries->initialize(spec) == Status::Success);
  REQUIRE(io->objectExists("/acquisition/camera_frames/device"));

  // Write 40 frames, recorded at the rate of the series
  const SizeType numFrames = 40;
  std::vector<uint16_t> frames(numFrames * 32 * 24, 1);
  REQUIRE(imageSeries->writeFrames(numFrames, frames.data())
          == Status::Success);
  io->close();
}

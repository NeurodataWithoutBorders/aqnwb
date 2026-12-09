#include <cmath>
#include <limits>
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

TEST_CASE("registered ogen types", "[ogen]")
{
  auto registry = NWB::RegisteredType::getRegistry();
  REQUIRE(registry.count("core::OptogeneticSeries") == 1);
  REQUIRE(registry.count("core::OptogeneticStimulusSite") == 1);
}

TEST_CASE("ogen spec validation", "[ogen]")
{
  std::string path = getTestFilePath("testOgenSpecValidation.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto device = NWB::Device::create("/device", io);
  REQUIRE(device->initialize(NWB::Device::Spec()) == Status::Success);
  REQUIRE(device != nullptr);

  auto siteSpec = NWB::OptogeneticStimulusSite::Spec()
                      .withDescription("site")
                      .withExcitationLambda(473.0f)
                      .withLocation("VISp")
                      .withDevice(device);
  REQUIRE(siteSpec.validate() == Status::Success);
  REQUIRE(NWB::OptogeneticStimulusSite::Spec(siteSpec)
              .withDevice(nullptr)
              .validate()
          == Status::Failure);
  REQUIRE(NWB::OptogeneticStimulusSite::Spec(siteSpec)
              .withExcitationLambda(0.0f)
              .validate()
          == Status::Failure);
  REQUIRE(NWB::OptogeneticStimulusSite::Spec(siteSpec)
              .withExcitationLambda(std::numeric_limits<float>::quiet_NaN())
              .validate()
          == Status::Success);  // unknown wavelength
  REQUIRE(
      NWB::OptogeneticStimulusSite::Spec(siteSpec).withLocation("").validate()
      == Status::Failure);

  auto site = NWB::OptogeneticStimulusSite::create("/site", io);
  REQUIRE(site->initialize(siteSpec) == Status::Success);
  IO::ArrayDataSetConfig config(IO::BaseDataType::F32, {0}, {100});
  auto seriesSpec =
      NWB::OptogeneticSeries::Spec().withData(config).withSite(site);
  REQUIRE(seriesSpec.unit == "watts");
  REQUIRE(seriesSpec.validate() == Status::Success);
  REQUIRE(NWB::OptogeneticSeries::Spec(seriesSpec).withSite(nullptr).validate()
          == Status::Failure);
  REQUIRE(NWB::OptogeneticSeries::Spec(seriesSpec).withUnit("mW").validate()
          == Status::Failure);
  REQUIRE(NWB::OptogeneticSeries::Spec(seriesSpec)
              .withData(IO::ArrayDataSetConfig(
                  IO::BaseDataType::F32, {0, 2, 2}, {10, 2, 2}))
              .validate()
          == Status::Failure);  // 3D data
  io->close();
}

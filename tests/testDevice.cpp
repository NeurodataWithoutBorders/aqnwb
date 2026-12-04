#include <memory>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "io/BaseIO.hpp"
#include "nwb/device/Device.hpp"
#include "testUtils.hpp"

using namespace AQNWB::NWB;

TEST_CASE("Device", "[device]")
{
  SECTION("test Device is registered as a subclass of RegisteredType")
  {
    auto registry = AQNWB::NWB::RegisteredType::getRegistry();
    REQUIRE(registry.find("core::Device") != registry.end());
  }

  SECTION("test Device constructor")
  {
    // create the device without writing data
    std::string path = "test_path";
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    auto device = Device::create(path, io);

    REQUIRE(device->getPath() == path);
    REQUIRE(device->getIO() == io);
  }

  SECTION("test Device write/read")
  {
    // Create the device file
    std::string path = "test_path";
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();
    auto device = Device::create(path, io);

    std::string description = "Test Device Description";
    std::string manufacturer = "Test Manufacturer";
    device->initialize(Device::Spec()
                           .withDescription(description)
                           .withManufacturer(manufacturer));
    io->flush();
    io->close();

    // Read data back from file
    std::shared_ptr<BaseIO> readio = createIO("HDF5", path);
    readio->open(FileMode::ReadOnly);

    // Read all fields using the standard read methods
    auto readRegisteredType = NWB::RegisteredType::create(path, readio);
    auto readDevice =
        std::dynamic_pointer_cast<NWB::Device>(readRegisteredType);

    // Read the description via the readDescription field
    auto descriptionData = readDevice->readDescription();
    std::string descriptionStr = descriptionData->values().data[0];
    REQUIRE(descriptionStr == description);

    // Read the manufacturer via the readManufacturer field
    auto manufacturerData = readDevice->readManufacturer();
    std::string manufacturerStr = manufacturerData->values().data[0];
    REQUIRE(manufacturerStr == manufacturer);

    readio->close();
  }
}

TEST_CASE("Device::Spec", "[device]")
{
  std::string path = getTestFilePath("testDeviceSpec.h5");
  std::shared_ptr<AQNWB::IO::BaseIO> io = AQNWB::createIO("HDF5", path);
  io->open();
  // manufacturer is optional
  REQUIRE_FALSE(Device::Spec().manufacturer.has_value());
  auto device = Device::create("/device", io);
  REQUIRE(device->initialize(Device::Spec().withDescription("a device"))
          == Status::Success);
  io->close();

  std::shared_ptr<AQNWB::IO::BaseIO> readIO = AQNWB::createIO("HDF5", path);
  readIO->open(AQNWB::IO::FileMode::ReadOnly);
  auto readDevice = RegisteredType::create<Device>("/device", readIO);
  REQUIRE(readDevice->readDescription()->values().data[0] == "a device");
  // manufacturer is not written if not set
  REQUIRE_FALSE(readDevice->readManufacturer()->exists());
  readIO->close();
}

// Disable deprecation warnings to test the deprecated positional initialize
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)
#endif

TEST_CASE("Device deprecated positional initialize", "[device]")
{
  std::string path = getTestFilePath("testDeviceDeprecatedInitialize.h5");
  std::shared_ptr<AQNWB::IO::BaseIO> io = AQNWB::createIO("HDF5", path);
  io->open();
  auto device = Device::create("/device", io);
  REQUIRE(device->initialize("description", "unknown") == Status::Success);
  io->close();

  std::shared_ptr<AQNWB::IO::BaseIO> readIO = AQNWB::createIO("HDF5", path);
  readIO->open(AQNWB::IO::FileMode::ReadOnly);
  auto readDevice = RegisteredType::create<Device>("/device", readIO);
  REQUIRE(readDevice->readManufacturer()->values().data[0] == "unknown");
  readIO->close();
}

#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

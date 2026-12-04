#include <H5Cpp.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "nwb/misc/AnnotationSeries.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("AnnotationSeries", "[misc]")
{
  // setup recording info
  SizeType numSamples = 3;
  std::string dataPath = "/annotations";
  std::vector<std::string> mockAnnotations = {
      "Subject moved",
      "Break started",
      "Break ended",
  };
  std::vector<double> mockTimestamps = getMockTimestamps(numSamples, 1);
  std::vector<double> mockTimestamps2 = mockTimestamps;
  for (double& value : mockTimestamps2) {
    // cppcheck-suppress useStlAlgorithm
    value += 5;
  }

  SECTION("test writing annotations")
  {
    // setup io object
    std::string path = getTestFilePath("AnnotationSeries.h5");
    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open();

    // setup annotation series
    auto as = NWB::AnnotationSeries::create(dataPath, io);
    IO::ArrayDataSetConfig config(
        IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {1});
    as->initialize(NWB::AnnotationSeries::Spec()
                       .withData(config)
                       .withDescription("Test annotations")
                       .withComments("Test comments"));

    // write annotations multiple times to test adding to same dataset
    Status writeStatus =
        as->writeAnnotation(numSamples, mockAnnotations, mockTimestamps.data());
    REQUIRE(writeStatus == Status::Success);
    Status writeStatus2 = as->writeAnnotation(
        numSamples, mockAnnotations, mockTimestamps2.data());
    REQUIRE(writeStatus2 == Status::Success);
    io->flush();

    // Read annotations back from file
    std::vector<std::string> expectedAnnotations = mockAnnotations;
    expectedAnnotations.insert(expectedAnnotations.end(),
                               mockAnnotations.begin(),
                               mockAnnotations.end());
    std::vector<std::string> dataOut(expectedAnnotations.size());

    auto readDataWrapper = as->readData();
    auto readAnnotationsDataTyped = readDataWrapper->values();
    REQUIRE(readAnnotationsDataTyped.data == expectedAnnotations);

    // Read timestamps
    std::vector<double> expectedTimestamps = mockTimestamps;
    expectedTimestamps.insert(expectedTimestamps.end(),
                              mockTimestamps2.begin(),
                              mockTimestamps2.end());
    std::vector<double> timestampsOut(expectedTimestamps.size());

    auto readTimestampsWrapper = as->readTimestamps();
    auto readTimestampsDataTyped = readTimestampsWrapper->values();
    REQUIRE_THAT(readTimestampsDataTyped.data,
                 Catch::Matchers::Approx(expectedTimestamps));
  }

  SECTION("continue writing after reopening a file")
  {
    std::string path = getTestFilePath("AnnotationSeriesReopen.h5");
    {
      std::shared_ptr<BaseIO> io = createIO("HDF5", path);
      io->open();
      IO::ArrayDataSetConfig config(
          IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {10});
      auto stamped = NWB::AnnotationSeries::create("/stamped", io);
      REQUIRE(
          stamped->initialize(NWB::AnnotationSeries::Spec().withData(config))
          == Status::Success);
      auto regular = NWB::AnnotationSeries::create("/regular", io);
      REQUIRE(regular->initialize(NWB::AnnotationSeries::Spec()
                                      .withData(config)
                                      .withStartingTime(0.0)
                                      .withStartingTimeRate(1.0f))
              == Status::Success);
      REQUIRE(regular->writeAnnotation(numSamples, mockAnnotations, nullptr)
              == Status::Success);
      io->close();
    }

    std::shared_ptr<BaseIO> io = createIO("HDF5", path);
    io->open(FileMode::ReadWrite);
    auto stamped =
        NWB::RegisteredType::create<NWB::AnnotationSeries>("/stamped", io);
    auto regular =
        NWB::RegisteredType::create<NWB::AnnotationSeries>("/regular", io);
    // A series with timestamps requires them, a series with a rate rejects
    // them, also when the series was not initialized in this session
    REQUIRE(stamped->writeAnnotation(numSamples, mockAnnotations, nullptr)
            == Status::Failure);
    REQUIRE(stamped->writeAnnotation(
                numSamples, mockAnnotations, mockTimestamps.data())
            == Status::Success);
    REQUIRE(regular->writeAnnotation(
                numSamples, mockAnnotations, mockTimestamps.data())
            == Status::Failure);
    // Set the position of the data to the end of the annotations in the file
    // to continue after them
    REQUIRE(regular->recordData()->setPosition(numSamples) == Status::Success);
    REQUIRE(regular->writeAnnotation(numSamples, mockAnnotations, nullptr)
            == Status::Success);
    // The annotations are appended after the annotations in the file
    std::vector<std::string> expected = mockAnnotations;
    expected.insert(
        expected.end(), mockAnnotations.begin(), mockAnnotations.end());
    REQUIRE(regular->readData()->values().data == expected);
    io->close();
  }
}

TEST_CASE("AnnotationSeries writers respect the timing mode of the series",
          "[misc]")
{
  std::string path = getTestFilePath("testAnnotationSeriesTimingMode.h5");
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  IO::ArrayDataSetConfig strConfig(IO::BaseDataType::V_STR, {0}, {10});
  auto stamped = NWB::AnnotationSeries::create("/stamped", io);
  REQUIRE(stamped->initialize(NWB::AnnotationSeries::Spec().withData(strConfig))
          == Status::Success);
  std::vector<std::string> annotations = {"a", "b"};
  std::vector<double> timestamps = {0.0, 1.0};
  // String data cannot be appended via appendSamples, and nothing is written
  REQUIRE(stamped->appendSamples(2, annotations.data(), timestamps.data())
          == Status::Failure);
  REQUIRE(stamped->readTimestamps()->values().data.empty());
  // writeAnnotation respects the timing mode of the series
  REQUIRE(stamped->writeAnnotation(2, annotations, nullptr) == Status::Failure);
  REQUIRE(stamped->writeAnnotation(2, annotations, timestamps.data())
          == Status::Success);

  auto rate = NWB::AnnotationSeries::create("/rate", io);
  REQUIRE(rate->initialize(NWB::AnnotationSeries::Spec()
                               .withData(strConfig)
                               .withStartingTime(0.0)
                               .withStartingTimeRate(1.0f))
          == Status::Success);
  REQUIRE(rate->writeAnnotation(2, annotations, timestamps.data())
          == Status::Failure);
  REQUIRE(rate->writeAnnotation(2, annotations, nullptr) == Status::Success);
  REQUIRE(rate->readData<std::string>()->values().data == annotations);

  io->close();
}

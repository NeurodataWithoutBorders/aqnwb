#include <cmath>
#include <numeric>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/nwbio_utils.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/ophys/OphysUtils.hpp"
#include "nwb/ophys/PlaneSegmentation.hpp"
#include "nwb/ophys/RoiResponseSeries.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("ophysWorkflowExamples", "[ophys]")
{
  SECTION("two-photon imaging workflow")
  {
    std::string path = getTestFilePath("exampleOphysRecording.nwb");

    // [example_ophys_nwbfile_snippet]
    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open();
    auto nwbfile = NWB::NWBFile::create(io);
    std::string currentTime = getCurrentTime();
    Status status = nwbfile->initialize(
        NWB::NWBFile::Spec()
            .withIdentifier(generateUuid())
            .withSessionDescription("a two-photon imaging session")
            .withSessionStartTime(currentTime)
            .withTimestampsReferenceTime(currentTime)
            .withSubject(getTestSubjectSpec()));
    // [example_ophys_nwbfile_snippet]
    REQUIRE(status == Status::Success);

    // [example_ophys_device_snippet]
    // Create the microscope used for imaging
    auto microscope = NWB::Device::create("/general/devices/microscope", io);
    REQUIRE(microscope->initialize(NWB::Device::Spec()
                                       .withDescription("Two-photon microscope")
                                       .withManufacturer("Example Inc."))
            == Status::Success);
    // [example_ophys_device_snippet]
    REQUIRE(microscope != nullptr);

    // [example_ophys_imaging_plane_snippet]
    // Create the imaging plane with one optical channel
    auto imagingPlane = NWB::Ophys::createImagingPlane(
        *nwbfile,
        "imaging_plane",
        NWB::ImagingPlane::Spec()
            .withDescription("Imaging plane in layer 2/3 of V1")
            .withExcitationLambda(920.0f)
            .withIndicator("GCaMP6s")
            .withLocation("VISp")
            .withImagingRate(30.0f)
            .withGridSpacing(std::vector<float> {2.0e-6f, 2.0e-6f})
            .withDevice(microscope)
            .withOpticalChannel("green",
                                NWB::OpticalChannel::Spec()
                                    .withDescription("Green channel")
                                    .withEmissionLambda(510.0f)));
    // [example_ophys_imaging_plane_snippet]
    REQUIRE(imagingPlane != nullptr);

    // [example_ophys_two_photon_series_snippet]
    // Create the TwoPhotonSeries for frames of 32 x 24 pixels acquired at
    // 30 Hz
    const SizeArray frameShape = {32, 24};
    auto series = NWB::Ophys::createTwoPhotonSeries(
        *nwbfile,
        "TwoPhotonSeries",
        NWB::TwoPhotonSeries::Spec()
            .withData(NWB::Ophys::getDefaultImageSeriesDataConfig(
                IO::BaseDataType::U16, frameShape))
            .withUnit("n.a.")
            .withDescription("Raw two-photon imaging data")
            .withStartingTime(0.0)
            .withStartingTimeRate(30.0f)
            .withImagingPlane(imagingPlane)
            .withDevice(microscope)
            .withFieldOfView(std::vector<float> {1.28e-4f, 0.96e-4f}));
    // [example_ophys_two_photon_series_snippet]
    REQUIRE(series != nullptr);

    // [example_ophys_record_snippet]
    // Start the recording (e.g., to enable SWMR mode for HDF5)
    io->startRecording();

    // Write frames as they are acquired
    const SizeType containerIndex = series->getRecordingObjectIndex();
    const SizeType numFramesPerBlock = 10;
    std::vector<uint16_t> frames(numFramesPerBlock * 32 * 24);
    for (SizeType block = 0; block < 4; ++block) {
      std::iota(frames.begin(), frames.end(), static_cast<uint16_t>(block));
      // No timestamps are needed since the series uses a starting time and
      // rate. Pass the timestamps of the frames as last argument otherwise.
      status = IO::appendTimeSeriesData(io->getRecordingObjects(),
                                        containerIndex,
                                        numFramesPerBlock,
                                        frames.data());
      REQUIRE(status == Status::Success);
    }

    io->stopRecording();
    io->close();
    // [example_ophys_record_snippet]

    // [example_ophys_read_snippet]
    // Open the file for reading and create the series from its path
    std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
    readIO->open(IO::FileMode::ReadOnly);
    auto readSeries = NWB::RegisteredType::create<NWB::TwoPhotonSeries>(
        "/acquisition/TwoPhotonSeries", readIO);

    // Read the frames. The data is loaded only when values() is called.
    auto data = readSeries->readData<uint16_t>()->values();
    // data.shape is {number of frames, 32, 24}

    // Follow the link to the imaging plane to read its metadata
    auto readPlane = readSeries->readImagingPlane();
    std::string indicator = readPlane->readIndicator()->values().data[0];
    readIO->close();
    // [example_ophys_read_snippet]

    REQUIRE(data.shape == SizeArray {40, 32, 24});
    REQUIRE(data.data[1] == 1);
    REQUIRE(indicator == "GCaMP6s");
  }
}

TEST_CASE("ophysRoiWorkflowExamples", "[ophys]")
{
  std::string path = getTestFilePath("exampleOphysRois.nwb");

  // Create the NWBFile, the Device, and the ImagingPlane as in the two-photon
  // imaging workflow
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                  .withIdentifier(generateUuid())
                                  .withSessionDescription("an ROI session")
                                  .withSubject(getTestSubjectSpec()))
          == Status::Success);
  auto microscope = NWB::Device::create("/general/devices/microscope", io);
  REQUIRE(microscope->initialize(
              NWB::Device::Spec().withDescription("Two-photon microscope"))
          == Status::Success);
  auto imagingPlane = NWB::Ophys::createImagingPlane(
      *nwbfile,
      "imaging_plane",
      NWB::ImagingPlane::Spec()
          .withExcitationLambda(920.0f)
          .withIndicator("GCaMP6s")
          .withLocation("VISp")
          .withDevice(microscope)
          .withOpticalChannel("green",
                              NWB::OpticalChannel::Spec()
                                  .withDescription("Green channel")
                                  .withEmissionLambda(510.0f)));
  REQUIRE(imagingPlane != nullptr);

  // [example_ophys_roi_plane_segmentation_snippet]
  // Create the PlaneSegmentation with an image_mask column for masks of
  // 8 x 6 pixels (in /processing/ophys/ImageSegmentation)
  const SizeArray maskShape = {8, 6};
  auto columns = NWB::PlaneSegmentation::createDefaultColumnSpecs();
  columns.push_back(
      NWB::PlaneSegmentation::createImageMaskColumnSpec(maskShape));
  auto planeSegmentation = NWB::Ophys::createPlaneSegmentation(
      *nwbfile,
      "PlaneSegmentation",
      NWB::PlaneSegmentation::Spec()
          .withDescription("ROIs detected during the acquisition")
          .withColumns(columns)
          .withImagingPlane(imagingPlane));
  // [example_ophys_roi_plane_segmentation_snippet]
  REQUIRE(planeSegmentation != nullptr);

  // [example_ophys_roi_add_snippet]
  // Add three ROIs, each defined by a mask with the weight of each pixel
  const SizeType numRois = 3;
  std::vector<float> masks(numRois * 8 * 6, 0.0f);
  for (SizeType roi = 0; roi < numRois; ++roi) {
    masks[roi * 48 + roi * 7] = 1.0f;  // one pixel per ROI
  }
  Status status = planeSegmentation->addImageMasks(numRois, masks.data());
  // [example_ophys_roi_add_snippet]
  REQUIRE(status == Status::Success);

  // [example_ophys_roi_response_series_snippet]
  // Create a RoiResponseSeries with the fluorescence of the three ROIs (in
  // /processing/ophys/Fluorescence) sampled at 30 Hz. The ROI indices are
  // the rows of the PlaneSegmentation.
  auto fluorescence = NWB::Ophys::createRoiResponseSeries(
      *nwbfile,
      NWB::Ophys::RoiResponseContainer::Fluorescence,
      "RoiResponseSeries",
      NWB::RoiResponseSeries::Spec()
          .withData(IO::ArrayDataSetConfig(
              IO::BaseDataType::F32, {0, numRois}, {300, numRois}))
          .withUnit("n.a.")
          .withDescription("Fluorescence of the ROIs")
          .withStartingTime(0.0)
          .withStartingTimeRate(30.0f)
          .withPlaneSegmentation(planeSegmentation)
          .withRoiIndices({0, 1, 2}));
  // [example_ophys_roi_response_series_snippet]
  REQUIRE(fluorescence != nullptr);

  // [example_ophys_roi_record_snippet]
  io->startRecording();

  // Write the responses of all ROIs as they are computed, e.g., 100 samples
  // per block (one row per sample, one column per ROI)
  const SizeType numSamplesPerBlock = 100;
  std::vector<float> samples(numSamplesPerBlock * numRois);
  for (SizeType block = 0; block < 2; ++block) {
    for (SizeType i = 0; i < samples.size(); ++i) {
      samples[i] = static_cast<float>((i + block) % 17);
    }
    status = IO::appendTimeSeriesData(io->getRecordingObjects(),
                                      fluorescence->getRecordingObjectIndex(),
                                      numSamplesPerBlock,
                                      samples.data());
    REQUIRE(status == Status::Success);
  }

  io->stopRecording();
  io->close();
  // [example_ophys_roi_record_snippet]

  // [example_ophys_roi_read_snippet]
  // Read the masks of the ROIs
  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readPlane = NWB::RegisteredType::create<NWB::PlaneSegmentation>(
      "/processing/ophys/ImageSegmentation/PlaneSegmentation", readIO);
  auto readMasks = readPlane->readImageMask()->readData<float>()->values();
  // readMasks.shape is {number of ROIs, 8, 6}

  // Read the responses and the rows of the PlaneSegmentation they refer to
  auto readSeries = NWB::RegisteredType::create<NWB::RoiResponseSeries>(
      "/processing/ophys/Fluorescence/RoiResponseSeries", readIO);
  auto responses = readSeries->readData<float>()->values();
  auto roiIndices = readSeries->readRois()->readData<int32_t>()->values();
  readIO->close();
  // [example_ophys_roi_read_snippet]

  REQUIRE(readMasks.shape == SizeArray {3, 8, 6});
  REQUIRE(std::abs(readMasks.data[48 + 7] - 1.0f) < 1e-6f);
  REQUIRE(responses.shape == SizeArray {200, 3});
  REQUIRE(roiIndices.data == std::vector<int32_t> {0, 1, 2});
}

TEST_CASE("ophysPixelMaskWorkflowExamples", "[ophys]")
{
  std::string path = getTestFilePath("exampleOphysPixelMasks.nwb");

  // Create the NWBFile, the Device, and the ImagingPlane as in the two-photon
  // imaging workflow
  std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(
      nwbfile->initialize(NWB::NWBFile::Spec()
                              .withIdentifier(generateUuid())
                              .withSessionDescription("a pixel mask session")
                              .withSubject(getTestSubjectSpec()))
      == Status::Success);
  auto microscope = NWB::Device::create("/general/devices/microscope", io);
  REQUIRE(microscope->initialize(
              NWB::Device::Spec().withDescription("Two-photon microscope"))
          == Status::Success);
  auto imagingPlane = NWB::Ophys::createImagingPlane(
      *nwbfile,
      "imaging_plane",
      NWB::ImagingPlane::Spec()
          .withExcitationLambda(920.0f)
          .withIndicator("GCaMP6s")
          .withLocation("VISp")
          .withDevice(microscope)
          .withOpticalChannel("green",
                              NWB::OpticalChannel::Spec()
                                  .withDescription("Green channel")
                                  .withEmissionLambda(510.0f)));
  REQUIRE(imagingPlane != nullptr);

  // [example_ophys_pixel_masks_snippet]
  // Create a PlaneSegmentation with a pixel_mask column instead of an
  // image_mask column (use withVoxelMask(true) for voxel masks)
  auto planeSegmentation = NWB::Ophys::createPlaneSegmentation(
      *nwbfile,
      "PlaneSegmentation",
      NWB::PlaneSegmentation::Spec()
          .withDescription("ROIs defined by pixel masks")
          .withImagingPlane(imagingPlane)
          .withPixelMask(true));

  // Add two ROIs, each defined by a list of (x, y, weight) entries
  Status status = planeSegmentation->addPixelMasks(
      {{{0, 0, 1.0f}, {0, 1, 0.5f}},
       {{5, 5, 1.0f}, {5, 6, 1.0f}, {6, 5, 1.0f}}});
  // [example_ophys_pixel_masks_snippet]
  REQUIRE(planeSegmentation != nullptr);
  REQUIRE(status == Status::Success);
  REQUIRE(nwbfile->finalize() == Status::Success);
  io->close();

  std::shared_ptr<IO::BaseIO> readIO = createIO("HDF5", path);
  readIO->open(IO::FileMode::ReadOnly);
  auto readPlane = NWB::RegisteredType::create<NWB::PlaneSegmentation>(
      "/processing/ophys/ImageSegmentation/PlaneSegmentation", readIO);
  REQUIRE(readPlane->getNumberOfRows() == 2);
  REQUIRE(readPlane->readPixelMaskIndex()->readData<uint32_t>()->values().data
          == std::vector<uint32_t> {2, 5});
  readIO->close();
}

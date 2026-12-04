#include <algorithm>
#include <functional>

#include "nwb/ecephys/ElectricalSeries.hpp"

#include "Utils.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "nwb/hdmf/table/DynamicTableRegion.hpp"

using namespace AQNWB::NWB;

// ElectricalSeries
// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(ElectricalSeries)

/** Constructor */
ElectricalSeries::ElectricalSeries(const std::string& path,
                                   std::shared_ptr<IO::BaseIO> io)
    : TimeSeries(path, io)
{
}

/** Destructor */
ElectricalSeries::~ElectricalSeries() {}

Status ElectricalSeries::Spec::validate() const
{
  Status status = TimeSeries::Spec::validate();
  if (channelVector.empty()) {
    std::cerr << "ElectricalSeries::Spec::validate: channelVector cannot be "
                 "empty."
              << std::endl;
    status = Status::Failure;
  }
  if (unit != "volts") {
    std::cerr << "ElectricalSeries::Spec::validate: unit must be 'volts' but "
                 "is '"
              << unit << "'." << std::endl;
    status = Status::Failure;
  }
  return status;
}

/** Initialization function*/
Status ElectricalSeries::initialize(
    const IO::BaseArrayDataSetConfig& dataConfig,
    const Types::ChannelVector& channelVector,
    const std::string& description,
    const float& conversion,
    const float& resolution,
    const float& offset,
    const bool useChannelConversion)
{
  Spec spec;
  // Non-owning pointer to the dataConfig, which outlives the call to
  // initialize
  spec.data = Spec::DataConfigPtr(std::shared_ptr<void>(), &dataConfig);
  spec.channelVector = channelVector;
  spec.description = description;
  if (!channelVector.empty()) {
    spec.comments = channelVector[0].getComments();
  }
  spec.conversion = conversion;
  spec.resolution = resolution;
  spec.offset = offset;
  spec.useChannelConversion = useChannelConversion;
  return initialize(spec);
}

Status ElectricalSeries::initialize(const Spec& spec)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "ElectricalSeries::initialize: IO object is not valid."
              << std::endl;
    return Status::Failure;
  }

  // Check the electrodes table before anything is written. The spec itself is
  // validated by TimeSeries::initialize.
  std::string idPath =
      AQNWB::mergePaths(ElectrodesTable::electrodesTablePath, "id");
  if (!ioPtr->objectExists(idPath)) {
    std::cerr << "ElectricalSeries::initialize: The electrodes table must be "
                 "created before the ElectricalSeries."
              << std::endl;
    return Status::Failure;
  }
  SizeArray elecTableDsetSize = ioPtr->getStorageObjectShape(idPath);
  SizeType numElectrodes = elecTableDsetSize.empty() ? 0 : elecTableDsetSize[0];
  auto outOfRange =
      std::find_if(spec.channelVector.begin(),
                   spec.channelVector.end(),
                   [numElectrodes](const Channel& channel)
                   { return channel.getGlobalIndex() >= numElectrodes; });
  if (outOfRange != spec.channelVector.end()) {
    std::cerr << "ElectricalSeries::initialize electrode index "
              << outOfRange->getGlobalIndex()
              << " is out of range. Number of electrodes: " << numElectrodes
              << std::endl;
    return Status::Failure;
  }

  // Initialize the TimeSeries
  auto tsInitStatus = TimeSeries::initialize(spec);
  if (tsInitStatus != Status::Success) {
    return Status::Failure;
  }

  const Types::ChannelVector& channelVector = spec.channelVector;
  const bool useChannelConversion = spec.useChannelConversion;
  this->m_channelVector = channelVector;

  // setup variables based on number of channels
  std::vector<int> electrodeInds(channelVector.size());
  std::vector<float> channelConversions(channelVector.size());
  for (size_t i = 0; i < channelVector.size(); ++i) {
    electrodeInds[i] = static_cast<int>(channelVector[i].getGlobalIndex());
    channelConversions[i] = channelVector[i].getConversion();
  }
  // The writers set the sample counters from the position of the data on the
  // first write (see initializeSamplesRecorded)
  m_samplesRecorded.clear();

  // use default chunk size of 8192 or use the num_channels if less than 2
  // chunks would be created with the default chunk size
  SizeType channelChunkSize =
      channelVector.size() < 16385 ? channelVector.size() : 8192;

  // make channel conversion dataset (1D array with num_channels elements)
  if (useChannelConversion) {
    IO::ArrayDataSetConfig channelConversionConfig(
        IO::BaseDataType::F32,
        SizeArray {channelVector.size()},
        SizeArray {channelChunkSize});
    try {
      ioPtr->createArrayDataSet(
          channelConversionConfig,
          AQNWB::mergePaths(getPath(), "/channel_conversion"));
      auto channelConversionRecorder = recordChannelConversion();
      channelConversionRecorder->writeDataBlock(
          SizeArray(1, channelVector.size()),
          IO::BaseDataType::F32,
          &channelConversions[0]);
      // add axis attribute for channel conversion
      const signed int axis_value = 1;
      ioPtr->createAttribute(IO::BaseDataType::I32,
                             &axis_value,
                             AQNWB::mergePaths(getPath(), "channel_conversion"),
                             "axis",
                             1);
    } catch (const std::runtime_error& e) {
      std::cerr << "Failed to create or write channel conversion dataset: "
                << e.what() << std::endl;
      return Status::Failure;
    }
  }

  // make electrodes dataset (1D array with num_channels elements)
  IO::ArrayDataSetConfig electrodesConfig(IO::BaseDataType::I32,
                                          SizeArray {channelVector.size()},
                                          SizeArray {channelChunkSize});
  try {
    auto electrodes = DynamicTableRegion::create(
        AQNWB::mergePaths(getPath(), "electrodes"), ioPtr);
    if (electrodes == nullptr
        || electrodes->initialize(
               DynamicTableRegion::Spec()
                   .withData(electrodesConfig)
                   .withDescription(
                       "the electrodes that generated this electrical series")
                   .withTablePath(ElectrodesTable::electrodesTablePath))
            != Status::Success)
    {
      std::cerr << "Failed to create the electrodes dataset" << std::endl;
      return Status::Failure;
    }

    auto electrodesRecorder = recordElectrodes();
    electrodesRecorder->writeDataBlock(SizeArray {channelVector.size()},
                                       IO::BaseDataType::I32,
                                       &electrodeInds[0]);
  } catch (const std::runtime_error& e) {
    std::cerr << "Failed to create or write electrodes dataset: " << e.what()
              << std::endl;
    return Status::Failure;
  }

  return tsInitStatus;
}

Status ElectricalSeries::writeChannel(SizeType channelInd,
                                      const SizeType& numSamples,
                                      const void* dataInput,
                                      const void* timestampsInput,
                                      const void* controlInput)
{
  if (initializeSamplesRecorded() != Status::Success) {
    return Status::Failure;
  }
  if (channelInd >= m_samplesRecorded.size()) {
    std::cerr << "ElectricalSeries::writeChannel: channel index " << channelInd
              << " is out of range for " << m_samplesRecorded.size()
              << " channels." << std::endl;
    return Status::Failure;
  }

  // get offsets and datashape
  SizeArray dataShape = {
      numSamples, 1};  // Note: schema has 1D and 3D but planning to deprecate
  SizeArray positionOffset = {m_samplesRecorded[channelInd], channelInd};

  // write channel data
  Status status = (channelInd == 0)
      ? TimeSeries::writeData(
            dataShape, positionOffset, dataInput, timestampsInput, controlInput)
      : TimeSeries::writeData(dataShape, positionOffset, dataInput);

  // track samples recorded per channel
  if (status == Status::Success) {
    m_samplesRecorded[channelInd] += numSamples;
  }
  return status;
}

Status ElectricalSeries::writeAllChannels(const SizeType& numSamples,
                                          const void* dataInput,
                                          const void* timestampsInput,
                                          const void* controlInput)
{
  // All channels must be at the same sample offset before calling this
  // function (i.e. m_samplesRecorded must be uniform across all channels).
  // This is always satisfied when writeAllChannels is called exclusively for
  // every write, but would be violated if writeChannel had previously been
  // called for only a subset of channels.
  if (initializeSamplesRecorded() != Status::Success) {
    return Status::Failure;
  }
  if (!channelsAtSameSampleOffset()) {
    std::cerr << "ElectricalSeries::writeAllChannels: channels are at "
                 "different sample offsets. All channels must have the same "
                 "number of samples recorded before calling writeAllChannels."
              << std::endl;
    return Status::Failure;
  }

  // Write all channels at once using a [numSamples, numChannels] block.
  // The caller provides data in interleaved (row-major) order:
  //   [t0_ch0, t0_ch1, ..., t0_chK, t1_ch0, ..., tJ_chK]
  SizeType numChannels = m_samplesRecorded.size();
  SizeArray dataShape = {numSamples, numChannels};
  SizeArray positionOffset = {m_samplesRecorded[0], 0};

  // Perform the write operation first.
  Status status = TimeSeries::writeData(
      dataShape, positionOffset, dataInput, timestampsInput, controlInput);

  // Only advance the sample counter for every channel if the write succeeded.
  if (status == Status::Success) {
    for (auto& count : m_samplesRecorded) {
      // cppcheck-suppress useStlAlgorithm
      count += numSamples;
    }
  }

  return status;
}

Status ElectricalSeries::appendSamples(const SizeType& numSamples,
                                       const void* dataInput,
                                       const void* timestampsInput,
                                       const void* controlInput)
{
  if (!channelsAtSameSampleOffset()) {
    std::cerr << "ElectricalSeries::appendSamples: channels are at different "
                 "sample offsets. All channels must have the same number of "
                 "samples recorded before calling appendSamples."
              << std::endl;
    return Status::Failure;
  }
  Status status = TimeSeries::appendSamples(
      numSamples, dataInput, timestampsInput, controlInput);
  // Keep the sample counters of writeChannel and writeAllChannels in sync
  // with the position of the data, where appendSamples writes
  if (status == Status::Success && !m_samplesRecorded.empty()) {
    const SizeType position = this->recordData()->getPosition()[0];
    std::fill(m_samplesRecorded.begin(), m_samplesRecorded.end(), position);
  }
  return status;
}

bool ElectricalSeries::channelsAtSameSampleOffset() const
{
  return m_samplesRecorded.empty()
      || std::adjacent_find(m_samplesRecorded.begin(),
                            m_samplesRecorded.end(),
                            std::not_equal_to<SizeType>())
      == m_samplesRecorded.end();
}

Status ElectricalSeries::initializeSamplesRecorded()
{
  if (!m_samplesRecorded.empty()) {
    return Status::Success;
  }
  // One counter per channel, each starting at the position of the data (see
  // IO::BaseRecordingData::getPosition). The second dimension of the shape
  // gives the number of channels, since the channel vector is not available
  // for a series that was not initialized in this session (e.g., after
  // reopening a file). The first dimension of the shape (the samples already
  // in the file) is not used: writing starts at the position, which is 0
  // unless it was set via IO::BaseRecordingData::setPosition.
  auto dataRecorder = this->recordData();
  const SizeArray shape =
      dataRecorder != nullptr ? dataRecorder->getShape() : SizeArray {};
  if (shape.empty() || dataRecorder->getPosition().empty()) {
    std::cerr << "ElectricalSeries: Cannot determine the samples recorded for "
              << m_path << "." << std::endl;
    return Status::Failure;
  }
  const SizeType numChannels = shape.size() > 1 ? shape[1] : 1;
  m_samplesRecorded = SizeArray(numChannels, dataRecorder->getPosition()[0]);
  return Status::Success;
}

#include "nwb/ecephys/SpikeEventSeries.hpp"

using namespace AQNWB::NWB;

// SpikeEventSeries
// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(SpikeEventSeries)

/** Constructor */
SpikeEventSeries::SpikeEventSeries(const std::string& path,
                                   std::shared_ptr<IO::BaseIO> io)
    : ElectricalSeries(path, io)
{
}

/** Destructor */
SpikeEventSeries::~SpikeEventSeries() {}

Status SpikeEventSeries::initialize(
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

Status SpikeEventSeries::initialize(const Spec& spec)
{
  return ElectricalSeries::initialize(spec);
}

Status SpikeEventSeries::writeSpike(const SizeType& numSamples,
                                    const SizeType& numChannels,
                                    const void* dataInput,
                                    const void* timestampsInput,
                                    const void* controlInput)
{
  // Write the event at the position of the data (see
  // IO::BaseRecordingData::getPosition)
  auto dataRecorder = this->recordData();
  if (dataRecorder == nullptr || dataRecorder->getPosition().empty()) {
    std::cerr << "SpikeEventSeries::writeSpike: " << m_path
              << " has no data dataset." << std::endl;
    return Status::Failure;
  }
  const SizeType eventIndex = dataRecorder->getPosition()[0];

  // get offsets and datashape
  SizeArray dataShape;
  SizeArray positionOffset;
  if (numChannels == 1) {
    dataShape = {1, numSamples};
    positionOffset = {eventIndex, 0};
  } else {
    dataShape = {1, numChannels, numSamples};
    positionOffset = {eventIndex, 0, 0};
  }

  // write channel data
  return writeData(
      dataShape, positionOffset, dataInput, timestampsInput, controlInput);
}

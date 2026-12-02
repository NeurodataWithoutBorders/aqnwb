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
  auto esInitStatus = ElectricalSeries::initialize(spec);
  this->m_eventsRecorded = 0;
  return esInitStatus;
}

Status SpikeEventSeries::writeSpike(const SizeType& numSamples,
                                    const SizeType& numChannels,
                                    const void* dataInput,
                                    const void* timestampsInput,
                                    const void* controlInput)
{
  // The series was not initialized in this session, i.e., continue after the
  // events in the file
  if (!m_eventsRecorded.has_value()) {
    auto dataRecorder = this->recordData();
    if (dataRecorder == nullptr || dataRecorder->getShape().empty()) {
      std::cerr << "SpikeEventSeries::writeSpike: Cannot determine the events "
                   "recorded for "
                << m_path << "." << std::endl;
      return Status::Failure;
    }
    m_eventsRecorded = dataRecorder->getShape()[0];
  }

  // get offsets and datashape
  SizeArray dataShape;
  SizeArray positionOffset;
  if (numChannels == 1) {
    dataShape = {1, numSamples};
    positionOffset = {m_eventsRecorded.value(), 0};
  } else {
    dataShape = {1, numChannels, numSamples};
    positionOffset = {m_eventsRecorded.value(), 0, 0};
  }

  // write channel data
  Status status = writeData(
      dataShape, positionOffset, dataInput, timestampsInput, controlInput);
  if (status == Status::Success) {
    m_eventsRecorded = m_eventsRecorded.value() + 1;
  }
  return status;
}

Status SpikeEventSeries::appendSamples(const SizeType& numSamples,
                                       const void* dataInput,
                                       const void* timestampsInput,
                                       const void* controlInput)
{
  Status status = TimeSeries::appendSamples(
      numSamples, dataInput, timestampsInput, controlInput);
  // Keep the event counter of writeSpike in sync
  if (status == Status::Success) {
    m_eventsRecorded = this->recordData()->getShape()[0];
  }
  return status;
}

#include <iostream>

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
  auto esInitStatus = ElectricalSeries::initialize(dataConfig,
                                                   channelVector,
                                                   description,
                                                   conversion,
                                                   resolution,
                                                   offset,
                                                   useChannelConversion);
  this->m_eventsRecorded = 0;
  return esInitStatus;
}

Status SpikeEventSeries::writeSpike(const SizeType& numSamples,
                                    const SizeType& numChannels,
                                    const void* dataInput,
                                    const void* timestampsInput,
                                    const void* controlInput)
{
  // An event without samples or channels has no data. Writing it would write
  // a timestamp without data and count an event that is not in the data.
  if (numSamples == 0 || numChannels == 0) {
    std::cerr << "SpikeEventSeries::writeSpike: an event must have at least "
                 "one sample and one channel."
              << std::endl;
    return Status::Failure;
  }

  // The data is events x samples for one channel and events x channels x
  // samples for several. Fewer channels would leave the others at the fill
  // value. More channels would extend the dataset, or fail after the timestamp
  // is written if the dataset cannot be extended.
  auto dataRecorder = this->recordData();
  const SizeArray& recordedShape = dataRecorder->getShape();
  const SizeType expectedChannels =
      recordedShape.size() == 3 ? recordedShape[1] : 1;
  if (numChannels != expectedChannels) {
    std::cerr << "SpikeEventSeries::writeSpike: numChannels (" << numChannels
              << ") does not match the number of channels of the data ("
              << expectedChannels << ")." << std::endl;
    return Status::Failure;
  }

  // get offsets and datashape
  SizeArray dataShape;
  SizeArray positionOffset;
  if (numChannels == 1) {
    dataShape = {1, numSamples};
    positionOffset = {this->m_eventsRecorded, 0};
  } else {
    dataShape = {1, numChannels, numSamples};
    positionOffset = {this->m_eventsRecorded, 0, 0};
  }
  this->m_eventsRecorded += 1;

  // write channel data
  return writeData(
      dataShape, positionOffset, dataInput, timestampsInput, controlInput);
}

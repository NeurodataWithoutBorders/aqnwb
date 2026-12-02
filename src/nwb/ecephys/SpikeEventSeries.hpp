#pragma once

#include <optional>
#include <string>

#include "Channel.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/ReadIO.hpp"
#include "nwb/ecephys/ElectricalSeries.hpp"
#include "spec/core.hpp"

namespace AQNWB::NWB
{
/**
 * @brief Stores snapshots/snippets of recorded spike events (i.e., threshold
 * crossings).
 */
class SpikeEventSeries : public ElectricalSeries
{
public:
  // Register the TimeSeries as a subclass of Container
  REGISTER_SUBCLASS(SpikeEventSeries,
                    ElectricalSeries,
                    AQNWB::SPEC::CORE::namespaceName)

  /**
   * @brief Specification for initializing a SpikeEventSeries.
   *
   * SpikeEventSeries does not define additional fields compared to
   * ElectricalSeries::Spec. The data must be 2D [num_events, num_samples] for
   * a single channel or 3D [num_events, num_channels, num_samples].
   */
  struct Spec : public ElectricalSeries::Spec
  {
    INHERIT_SPEC_SETTER(Spec, ElectricalSeries::Spec, data, withData)
    INHERIT_SPEC_SETTER(Spec, ElectricalSeries::Spec, unit, withUnit)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        description,
                        withDescription)
    INHERIT_SPEC_SETTER(Spec, ElectricalSeries::Spec, comments, withComments)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        conversion,
                        withConversion)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        resolution,
                        withResolution)
    INHERIT_SPEC_SETTER(Spec, ElectricalSeries::Spec, offset, withOffset)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        continuity,
                        withContinuity)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        startingTime,
                        withStartingTime)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        startingTimeRate,
                        withStartingTimeRate)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        controlDescription,
                        withControlDescription)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        channelVector,
                        withChannelVector)
    INHERIT_SPEC_SETTER(Spec,
                        ElectricalSeries::Spec,
                        useChannelConversion,
                        withUseChannelConversion)
  };

protected:
  /**
   * @brief Constructor.
   * @param path The location of the SpikeEventSeries in the file.
   * @param io A shared pointer to the IO object.
   */
  SpikeEventSeries(const std::string& path, std::shared_ptr<IO::BaseIO> io);

public:
  /**
   * @brief Destructor
   */
  ~SpikeEventSeries() override;

  /**
   * @brief Initializes the SpikeEventSeries
   *
   * @param dataConfig Configuration for the dataset including data type, shape
   * and chunking. The shape must be a vector with two elements. The first
   * element specifies the length in time and the second element must be equal
   * to the length of channelVector. The chunking must also be a vector with two
   * elements to specify the size of a chunk in the time and electrode
   * dimension.
   * @param channelVector The electrodes to use for recording
   * @param description The description of the SpikeEventSeries, should describe
   *                   how events were detected.
   * @param conversion Scalar to multiply each element in data to convert it to
   *                   the specified 'unit'
   * @param resolution Smallest meaningful difference between values in data,
   *                   stored in the specified unit
   * @param offset Scalar to add to the data after scaling by 'conversion' to
   *               finalize its coercion to the specified 'unit'
   * @param useChannelConversion If true (default), store the per-channel
   *               conversion factors in the optional `channel_conversion`
   *               dataset. See ElectricalSeries::initialize() for details.
   * @return The status of the initialization operation.
   */
  [[deprecated(
      "Use SpikeEventSeries::initialize(const SpikeEventSeries::Spec&) "
      "instead")]]
  Status initialize(const IO::BaseArrayDataSetConfig& dataConfig,
                    const Types::ChannelVector& channelVector,
                    const std::string& description,
                    const float& conversion = 1.0f,
                    const float& resolution = -1.0f,
                    const float& offset = 0.0f,
                    const bool useChannelConversion = true);

  /**
   * @brief Initializes the SpikeEventSeries from a spec.
   *
   * See ElectricalSeries::initialize(const ElectricalSeries::Spec&) for
   * details.
   *
   * @param spec The specification of the SpikeEventSeries.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  /**
   * @brief Write a single spike series event
   *
   * The event is written after the events already written. For a series that
   * was not initialized in this session (e.g., after reopening a file), it is
   * written after the events in the file.
   *
   * Timestamp and controlInput values are only written if the channel index is
   * 0.
   *
   * @param numSamples The number of samples in the event
   * @param numChannels The number of channels in the event
   * @param dataInput The data of the event
   * @param timestampsInput The timestamps of the event
   * @param controlInput A pointer to the control block data (optional)
   */
  Status writeSpike(const SizeType& numSamples,
                    const SizeType& numChannels,
                    const void* dataInput,
                    const void* timestampsInput,
                    const void* controlInput = nullptr);

  /**
   * @brief Append events to the series.
   *
   * Same as TimeSeries::appendSamples, and also advances the event counter of
   * writeSpike, such that both writers can be mixed.
   *
   * Prefer writeSpike to write a SpikeEventSeries. This override exists so
   * that generic code (e.g., IO::appendTimeSeriesData) can also append to a
   * SpikeEventSeries.
   *
   * @param numSamples The number of events to append.
   * @param dataInput Pointer to the waveforms of the events.
   * @param timestampsInput Pointer to the timestamps of the events.
   * @param controlInput Pointer to the control values (optional).
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status appendSamples(const SizeType& numSamples,
                       const void* dataInput,
                       const void* timestampsInput = nullptr,
                       const void* controlInput = nullptr) override;

  DEFINE_DATASET_FIELD(readData, recordData, std::any, "data", Spike waveforms)

  DEFINE_ATTRIBUTE_FIELD(readDataUnit,
                        std::string,
                        "data/unit",
                        Unit of measurement for waveforms.
                        This is fixed to volts)

private:
  /**
   * @brief The number of events already written. Unset if the series was not
   * initialized in this session, in which case writeSpike reads it from the
   * data in the file once.
   */
  std::optional<SizeType> m_eventsRecorded;
};
}  // namespace AQNWB::NWB

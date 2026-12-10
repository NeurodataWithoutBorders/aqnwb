#pragma once

#include <string>

#include "Channel.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/ReadIO.hpp"
#include "nwb/base/TimeSeries.hpp"
#include "nwb/file/ElectrodesTable.hpp"
#include "spec/core.hpp"

namespace AQNWB::NWB
{
/**
 * @brief General purpose time series.
 */
class ElectricalSeries : public TimeSeries
{
public:
  // Register the TimeSeries as a subclass of Container
  REGISTER_SUBCLASS(ElectricalSeries,
                    TimeSeries,
                    AQNWB::SPEC::CORE::namespaceName)

  /**
   * @brief Specification for initializing an ElectricalSeries.
   *
   * The unit is fixed to "volts" by the schema and set by default.
   *
   * Example:
   * \snippet examples/test_RegisteredTypeSpec_example.cpp example_spec_es
   */
  struct Spec : public TimeSeries::Spec
  {
    /**
     * @brief Constructor. Sets the unit to "volts" as required by the schema.
     */
    Spec() { unit = "volts"; }

    /**
     * @brief The channels (electrodes) recorded by this series. Must not be
     * empty. The length must match the second dimension of the data.
     */
    DEFINE_SPEC_FIELD(
        Spec, Types::ChannelVector, channelVector, withChannelVector, {})
    /**
     * @brief If true then store the per-channel conversion factors given by
     * Channel::getConversion() in the optional channel_conversion dataset. If
     * false then no channel_conversion dataset is created and the scaling must
     * be fully described by conversion.
     */
    DEFINE_SPEC_FIELD(
        Spec, bool, useChannelConversion, withUseChannelConversion, true)

    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, data, withData)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, unit, withUnit)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, description, withDescription)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, comments, withComments)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, conversion, withConversion)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, resolution, withResolution)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, offset, withOffset)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, continuity, withContinuity)
    INHERIT_SPEC_SETTER(Spec, TimeSeries::Spec, startingTime, withStartingTime)
    INHERIT_SPEC_SETTER(Spec,
                        TimeSeries::Spec,
                        startingTimeRate,
                        withStartingTimeRate)
    INHERIT_SPEC_SETTER(Spec,
                        TimeSeries::Spec,
                        controlDescription,
                        withControlDescription)

    /**
     * @brief Validate the spec.
     *
     * In addition to the checks of TimeSeries::Spec::validate(), checks that
     * the channelVector is not empty and that the unit is "volts".
     *
     * @return Status::Success if the spec is valid, otherwise Status::Failure.
     */
    Status validate() const override;
  };

protected:
  /**
   * @brief Constructor.
   * @param path The location of the ElectricalSeries in the file.
   * @param io A shared pointer to the IO object.
   */
  ElectricalSeries(const std::string& path, std::shared_ptr<IO::BaseIO> io);

public:
  /**
   * @brief Destructor
   */
  ~ElectricalSeries() override;

  /**
   * @brief Initializes the Electrical Series
   *
   * @param dataConfig Configuration for the dataset including data type, shape
   * and chunking. The shape must be a vector with two elements. The first
   * element specifies the length in time and the second element must be equal
   * to the length of channelVector. The chunking must also be a vector with two
   * elements to specify the size of a chunk in the time and electrode
   * dimension.
   * @param channelVector The electrodes to use for recording
   * @param description The description of the TimeSeries.
   * @param conversion Scalar to multiply each element in data to convert it to
   *                   the specified 'unit'
   * @param resolution Smallest meaningful difference between values in data,
   *                   stored in the specified unit
   * @param offset Scalar to add to the data after scaling by 'conversion' to
   *               finalize its coercion to the specified 'unit'
   * @param useChannelConversion If true (default), store the per-channel
   *               conversion factors given by Channel::getConversion() of the
   *               channels in channelVector in the optional
   *               `channel_conversion` dataset. If false, no
   *               `channel_conversion` dataset is created and the scaling must
   *               be fully described by `conversion` (e.g., when all channels
   *               share the same conversion factor).
   * @return The status of the initialization operation.
   */
  [[deprecated(
      "Use ElectricalSeries::initialize(const ElectricalSeries::Spec&) "
      "instead")]]
  Status initialize(const IO::BaseArrayDataSetConfig& dataConfig,
                    const Types::ChannelVector& channelVector,
                    const std::string& description,
                    const float& conversion = 1.0f,
                    const float& resolution = -1.0f,
                    const float& offset = 0.0f,
                    const bool useChannelConversion = true);

  /**
   * @brief Initializes the ElectricalSeries from a spec.
   *
   * In addition to the TimeSeries datasets and attributes, creates the
   * electrodes dataset (a DynamicTableRegion referencing the electrodes table)
   * and, if spec.useChannelConversion is true, the channel_conversion dataset.
   * The electrodes table must have been created before.
   *
   * @param spec The specification of the ElectricalSeries.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  /**
   * @brief Writes a channel to an ElectricalSeries dataset.
   *
   * Timestamp and controlInput values are only written if the channel index is
   * 0.
   *
   * The samples are written after the samples already written by this
   * object, starting at the position of the data on the first write (see
   * initializeSamplesRecorded). The position starts at 0, also after
   * reopening a file; to continue after the data in the file, set it before
   * the first write via `recordData()->setPosition(...)`.
   *
   * @param channelInd The channel index within the ElectricalSeries
   * @param numSamples The number of samples to write (length in time).
   * @param dataInput A pointer to the data block.
   * @param timestampsInput A pointer to the timestamps block.
   * @param controlInput A pointer to the control block data (optional)
   * @return The status of the write operation.
   */
  Status writeChannel(SizeType channelInd,
                      const SizeType& numSamples,
                      const void* dataInput,
                      const void* timestampsInput,
                      const void* controlInput = nullptr);

  /**
   * @brief Writes a block of multichannel samples to an ElectricalSeries
   * dataset in a single operation.
   *
   * The samples are written after the samples already written by this
   * object, starting at the position of the data on the first write (see
   * initializeSamplesRecorded). The position starts at 0, also after
   * reopening a file; to continue after the data in the file, set it before
   * the first write via `recordData()->setPosition(...)`.
   *
   * This method accepts interleaved multichannel data laid out in row-major
   * (C) order: `[t0_ch0, t0_ch1, ..., t0_chK, t1_ch0, ..., tJ_chK]`,
   * i.e. a contiguous 2D array of shape `[numSamples, numChannels]`.
   *
   * @note All channels must be at the same sample offset when this method is
   * called, i.e. every channel must have the same number of samples already
   * recorded. This condition is automatically satisfied when only
   * `writeAllChannels` (and not `writeChannel`) is used for writing. Mixing
   * `writeChannel` calls for a subset of channels with `writeAllChannels` will
   * violate this requirement and result in a failure status.
   *
   * @param numSamples The number of time samples (rows) to write.
   * @param dataInput Pointer to the interleaved data buffer with shape
   *                  `[numSamples, numChannels]`.
   * @param timestampsInput A pointer to the timestamps array of length
   *                        `numSamples`. This pointer must be non-null when
   *                        this ElectricalSeries is configured to use explicit
   *                        timestamps. When the series instead uses implicit
   *                        time via `starting_time` together with a
   *                        `rate`/`sampling_rate`, this parameter should be
   *                        `nullptr` (or omitted) and no timestamps are
   *                        written.
   * @param controlInput A pointer to the control array of length `numSamples`
   *                     (optional). Required when control data is used in the
   *                     TimeSeries configuration.
   * @return The status of the write operation. Returns `Status::Failure` if
   *         the channels are at different sample offsets.
   */
  Status writeAllChannels(const SizeType& numSamples,
                          const void* dataInput,
                          const void* timestampsInput = nullptr,
                          const void* controlInput = nullptr);

  /**
   * @brief Checks if all channels are at the same sample offset, i.e. if every
   * channel has the same number of samples recorded.
   * @return True if all channels are at the same sample offset, false
   * otherwise.
   */
  bool channelsAtSameSampleOffset() const;

  /**
   * @brief Set the number of samples recorded per channel to the position of
   * the data (IO::BaseRecordingData::getPosition), if the counters are not
   * set yet.
   *
   * Creates one counter per channel, with the number of channels taken from
   * the second dimension of the shape of the data, and starts each counter at
   * the position of the data. The writers call this method on the first
   * write. The position is 0 unless it was set via
   * IO::BaseRecordingData::setPosition, e.g., to continue after the data in
   * the file after reopening a file. Set the position before the first write.
   *
   * @return Status::Success if the counters are set, otherwise
   * Status::Failure.
   */
  Status initializeSamplesRecorded();

  /**
   * @brief Append samples of all channels to the series.
   *
   * Same as TimeSeries::appendSamples, and also sets the sample counters of
   * writeChannel and writeAllChannels to the new position of the data, such
   * that the writers can be mixed.
   * Fails if the channels are at different sample offsets (see
   * channelsAtSameSampleOffset).
   *
   * Prefer writeChannel or writeAllChannels to write an ElectricalSeries.
   * This override exists so that generic code (e.g.,
   * IO::appendTimeSeriesData) can also append to an ElectricalSeries.
   *
   * @param numSamples The number of samples to append.
   * @param dataInput Pointer to the samples, of shape [numSamples,
   * numChannels].
   * @param timestampsInput Pointer to the timestamps (see
   * TimeSeries::appendSamples).
   * @param controlInput Pointer to the control values (optional).
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status appendSamples(const SizeType& numSamples,
                       const void* dataInput,
                       const void* timestampsInput = nullptr,
                       const void* controlInput = nullptr) override;

  /**
   * @brief Channel group that this time series is associated with.
   */
  Types::ChannelVector m_channelVector;

  DEFINE_DATASET_FIELD(readChannelConversion,
                       recordChannelConversion,
                       float,
                       "channel_conversion",
                       Channel - specific conversion factor)

  DEFINE_DATASET_FIELD(
      readData, recordData, float, "data", Recorded voltage data)

  DEFINE_ATTRIBUTE_FIELD(readDataUnit,
                        std::string,
                        "data/unit",
                        Base unit of measurement for working with the data. 
                        This value is fixed to volts)

  DEFINE_DATASET_FIELD(
      readElectrodes,
      recordElectrodes,
      int,
      "electrodes",
      The indices of the electrodes that generated this electrical series.)

  DEFINE_ATTRIBUTE_FIELD(readElectrodesDescription,
                         std::string,
                         "electrodes/description",
                         The electrodes that generated this electrical series.)

  DEFINE_REFERENCED_REGISTERED_FIELD(
      readElectrodesTable,
      ElectrodesTable,
      "electrodes/table",
      The electrodes table retrieved from the object referenced in the 
      `electrodes / table` attribute.)

private:
  /**
   * @brief The number of samples already written per channel. Empty until
   * the first write (see initializeSamplesRecorded).
   */
  SizeArray m_samplesRecorded;
};
}  // namespace AQNWB::NWB

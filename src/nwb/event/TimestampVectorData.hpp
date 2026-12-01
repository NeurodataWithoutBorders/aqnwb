#pragma once

// Common STL includes
#include <memory>
#include <optional>
#include <string>
#include <vector>
// Base AqNWB includes for IO and RegisteredType
#include "io/BaseIO.hpp"
#include "io/ReadIO.hpp"
#include "nwb/RegisteredType.hpp"
// Include for parent type
#include "nwb/hdmf/table/VectorData.hpp"
// Include for the namespace schema header
#include "spec/core.hpp"

namespace AQNWB::NWB
{

/**
 * @brief A 1-D VectorData that stores timestamps in seconds from the session
 * start time. Timestamps are not required to be sorted in time.
 */
class TimestampVectorData : public AQNWB::NWB::VectorData
{
public:
  /**
   * @brief Specification for initializing a TimestampVectorData.
   *
   * The unit attribute is fixed to "seconds" and is not part of the spec.
   */
  struct Spec : public VectorData::Spec
  {
    /**
     * @brief The temporal resolution of the timestamps in seconds, e.g., the
     * sampling period (1 / sampling_rate) of the acquisition system.
     * Optional.
     */
    DEFINE_SPEC_FIELD(
        Spec, std::optional<float>, resolution, withResolution, std::nullopt)

    // Setters inherited from VectorData::Spec
    INHERIT_SPEC_SETTER(Spec, VectorData::Spec, data, withData)
    INHERIT_SPEC_SETTER(Spec, VectorData::Spec, description, withDescription)
  };

  /// @brief Deprecated name of the spec of a TimestampVectorData column.
  using DataSpec [[deprecated("use ColumnSpec<TimestampVectorData>")]] =
      ColumnSpec<TimestampVectorData>;

  /**
   * @brief Virtual destructor.
   */
  virtual ~TimestampVectorData() override {}

  /**
   * @brief Initialize the TimestampVectorData from a spec.
   *
   * Creates the dataset, the description, the unit ("seconds"), and the
   * resolution if it is set. Nothing is written if the spec is invalid.
   *
   * @param spec The specification of the TimestampVectorData.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  /**
   * @brief Initialize the object
   *
   * @deprecated Use initialize(const Spec&) instead.
   *
   * @param data The configuration for the dataset
   * @param description Description of the dataset
   * @param resolution The temporal resolution of the timestamps - in seconds.
   * This is typically the sampling period (1 / sampling_rate), also known as
   * the clock period, of the data acquisition system from which the timestamps
   * were recorded or derived.
   */
  [[deprecated("use initialize(const TimestampVectorData::Spec&)")]]
  Status initialize(const AQNWB::IO::ArrayDataSetConfig& data,
                    const std::string& description,
                    std::optional<float> resolution = std::nullopt);

  /**
   * @brief Create the spec of a TimestampVectorData column.
   *
   * @deprecated Use ColumnSpec<TimestampVectorData>::create instead.
   *
   * @param name The column name.
   * @param dataConfig Dataset configuration for the column.
   * @param description The column description attribute.
   * @param resolution The temporal resolution in seconds (optional).
   * @return The spec of the column.
   */
  [[deprecated("use ColumnSpec<TimestampVectorData>::create")]]
  static std::shared_ptr<ColumnSpec<TimestampVectorData>> createDataSpec(
      const std::string& name,
      const AQNWB::IO::ArrayDataSetConfig& dataConfig,
      const std::string& description,
      std::optional<float> resolution = std::nullopt);

  // Define read methods
  DEFINE_ATTRIBUTE_FIELD(
      readUnit,
      std::string,
      "unit",
      "The unit of measurement for the timestamps - fixed to seconds.")

  DEFINE_ATTRIBUTE_FIELD(
      readResolution,
      float,
      "resolution",
      "The temporal resolution of the timestamps - in seconds. This is "
      "typically the sampling period (1 / sampling_rate) - also known as the "
      "clock period - of the data acquisition system from which the timestamps "
      "were recorded or derived.")

  DEFINE_DATASET_FIELD(
      readData,
      recordData,
      float,
      "",
      "A 1-D VectorData that stores timestamps in seconds from the session "
      "start time. Timestamps are not required to be sorted in time.")

  REGISTER_SUBCLASS(TimestampVectorData,
                    VectorData,
                    AQNWB::SPEC::CORE::namespaceName)

protected:
  /**
   * @brief Constructor
   * @param path Path to the object in the file
   * @param io IO object for reading/writing
   */
  TimestampVectorData(const std::string& path,
                      std::shared_ptr<AQNWB::IO::BaseIO> io);
};

}  // namespace AQNWB::NWB

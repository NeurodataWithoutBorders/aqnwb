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
 * @brief A 1-D VectorData that stores durations in seconds.
 */
class DurationVectorData : public AQNWB::NWB::VectorData
{
public:
  /**
   * @brief Specification for initializing a DurationVectorData.
   *
   * The unit attribute is fixed to "seconds" and is not part of the spec.
   */
  struct Spec : public VectorData::Spec
  {
    /**
     * @brief The temporal resolution of the durations in seconds, e.g., the
     * sampling period (1 / sampling_rate) of the acquisition system.
     * Optional.
     */
    DEFINE_SPEC_FIELD(
        Spec, std::optional<float>, resolution, withResolution, std::nullopt)

    // Setters inherited from VectorData::Spec
    INHERIT_SPEC_SETTER(Spec, VectorData::Spec, data, withData)
    INHERIT_SPEC_SETTER(Spec, VectorData::Spec, description, withDescription)
  };

  /// @brief Deprecated name of the spec of a DurationVectorData column.
  using DataSpec [[deprecated("use ColumnSpec<DurationVectorData>")]] =
      ColumnSpec<DurationVectorData>;

  /**
   * @brief Virtual destructor.
   */
  virtual ~DurationVectorData() override {}

  /**
   * @brief Initialize the DurationVectorData from a spec.
   *
   * Creates the dataset, the description, the unit ("seconds"), and the
   * resolution if it is set. Nothing is written if the spec is invalid.
   *
   * @param spec The specification of the DurationVectorData.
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
   * @param resolution The temporal resolution of the durations - in seconds.
   * This is typically the sampling period (1 / sampling_rate), also known as
   * the clock period, of the data acquisition system from which the durations
   * were recorded or derived.
   */
  [[deprecated("use initialize(const DurationVectorData::Spec&)")]]
  Status initialize(const AQNWB::IO::ArrayDataSetConfig& data,
                    const std::string& description,
                    std::optional<float> resolution = std::nullopt);

  /**
   * @brief Create the spec of a DurationVectorData column.
   *
   * @deprecated Use ColumnSpec<DurationVectorData>::create instead.
   *
   * @param name The column name.
   * @param dataConfig Dataset configuration for the column.
   * @param description The column description attribute.
   * @param resolution The temporal resolution in seconds (optional).
   * @return The spec of the column.
   */
  [[deprecated("use ColumnSpec<DurationVectorData>::create")]]
  static std::shared_ptr<ColumnSpec<DurationVectorData>> createDataSpec(
      const std::string& name,
      const AQNWB::IO::ArrayDataSetConfig& dataConfig,
      const std::string& description,
      std::optional<float> resolution = std::nullopt);

  // Define read methods
  DEFINE_ATTRIBUTE_FIELD(
      readUnit,
      std::string,
      "unit",
      "The unit of measurement for the durations - fixed to seconds.")

  DEFINE_ATTRIBUTE_FIELD(
      readResolution,
      float,
      "resolution",
      "The temporal resolution of the durations - in seconds. This is "
      "typically the sampling period (1 / sampling_rate) - also known as the "
      "clock period - of the data acquisition system from which the durations "
      "were recorded or derived.")

  DEFINE_DATASET_FIELD(readData,
                       recordData,
                       float,
                       "",
                       "A 1-D VectorData that stores durations in seconds.")

  REGISTER_SUBCLASS(DurationVectorData,
                    VectorData,
                    AQNWB::SPEC::CORE::namespaceName)

protected:
  /**
   * @brief Constructor
   * @param path Path to the object in the file
   * @param io IO object for reading/writing
   */
  DurationVectorData(const std::string& path,
                     std::shared_ptr<AQNWB::IO::BaseIO> io);
};

}  // namespace AQNWB::NWB

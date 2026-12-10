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
#include "nwb/hdmf/table/DynamicTable.hpp"
// Includes for types that are referenced and used
#include "nwb/hdmf/table/ElementIdentifiers.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "nwb/hdmf/table/VectorIndex.hpp"
// #include "core/base/TimeSeriesReferenceVectorData.hpp"

#include "spec/core.hpp"

namespace AQNWB::NWB
{

/**
 * @brief A container for aggregating epoch data and the TimeSeries that each
 * epoch applies to.
 */
class TimeIntervals : public AQNWB::NWB::DynamicTable
{
protected:
  /**
   * @brief Constructor
   * @param path Path to the object in the file
   * @param io IO object for reading/writing
   */
  TimeIntervals(const std::string& path, std::shared_ptr<AQNWB::IO::BaseIO> io);

public:
  /**
   * @brief Specification for initializing a TimeIntervals table.
   *
   * TimeIntervals adds no fields to DynamicTable::Spec. If `columns` is empty,
   * the default columns (createDefaultColumnSpecs) are created.
   */
  using Spec = DynamicTable::Spec;

  /**
   * @brief Virtual destructor.
   */
  virtual ~TimeIntervals() override {}

  /**
   * @brief Validates the provided data specifications for the TimeIntervals
   * table.
   * @param columnSpecs The column specs to validate.
   * @param isSubset Whether the column specs are only a subset of the columns
   * of the table (see DynamicTable::validateColumnSpecs).
   * @return Status::Success if the specifications are valid, otherwise
   * Status::Failure.
   */
  Status validateColumnSpecs(const std::vector<ColumnSpecPtr>& columnSpecs,
                             bool isSubset = false) const override;

  /**
   * @brief Creates the default column specs for the TimeIntervals table.
   * @param timeIntervalsPath Path of the TimeIntervals table, used as the
   * target of the tags_index column. The specs are for the table at this path
   * only: used for another table, its tags_index refers to the tags column of
   * this table.
   * @param rowChunkSize The chunk size for the rows of the table.
   * @param addTagsColumn Add the tags column to the spec
   * @return A vector of ColumnSpecPtr containing the default specs.
   */
  static std::vector<ColumnSpecPtr> createDefaultColumnSpecs(
      const std::string& timeIntervalsPath,
      const SizeType rowChunkSize = 100,
      const bool addTagsColumn = false);

  /**
   * @brief Creates the default column specs.
   * @deprecated Use createDefaultColumnSpecs instead.
   * @return A vector of ColumnSpecPtr containing the default specs.
   */
  [[deprecated("use createDefaultColumnSpecs")]]
  static std::vector<ColumnSpecPtr> createDefaultDataSpecs(
      const std::string& timeIntervalsPath,
      const SizeType rowChunkSize = 100,
      const bool addTagsColumn = false);

  /**
   * @brief Initializes the TimeIntervals table
   *
   * @deprecated Use initialize(const Spec&) instead.
   *
   * @param description The description of the table
   * @param columnSpecs The column specifications to use for initialization.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  [[deprecated("Use TimeIntervals::initialize(const TimeIntervals::Spec&)")]]
  Status initialize(const std::string& description,
                    const std::vector<ColumnSpecPtr>& columnSpecs = {});

  /**
   * @brief Initializes the TimeIntervals table from a spec.
   *
   * Initializes the TimeIntervals table by creating NWB related attributes and
   * adding required columns.
   *
   * \note
   * **Handling of Optional Paths:**
   * If the TimeIntervals table is being created in the `/intervals` group
   * (e.g.,
   * `/intervals/epochs`), this method will automatically create the
   * `/intervals` group if it does not already exist using the
   * `NWBFile::requireIntervalsGroup()` helper method. This is because the
   * `/intervals` group is optional in the NWB file structure and as such needs
   * to be created on-demand. If the TimeIntervals table is being created in a
   * different path, this method will not create any parent groups, and it is
   * the caller's responsibility to ensure that the parent group exists.
   *
   * @param spec The specification of the table. If `spec.columns` is empty,
   * the default columns (createDefaultColumnSpecs) are created.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  // Define read methods
  DEFINE_REGISTERED_FIELD(readStartTime,
                          VectorDataTyped<float>,
                          "start_time",
                          "Start time of epoch - in seconds.")

  DEFINE_REGISTERED_FIELD(readStopTime,
                          VectorDataTyped<float>,
                          "stop_time",
                          "Stop time of epoch - in seconds.")

  DEFINE_REGISTERED_FIELD(
      readTags,
      VectorDataTyped<std::string>,
      "tags",
      "User-defined tags that identify or categorize events.")

  DEFINE_REGISTERED_FIELD(readTagsIndex,
                          VectorIndex,
                          "tags_index",
                          "Index for tags.")

  /*
  // TODO Add support for the timeseries columns requires support for
  TimeSeriesReferenceVectorData DEFINE_REGISTERED_FIELD( readTimeseries,
      CORE::TimeSeriesReferenceVectorData,
      "timeseries",
      "An index into a TimeSeries object.")
  */
  /*
  // TODO Add support for timeseries_index requires support for VectorIndex
  DEFINE_REGISTERED_FIELD(
      readTimeseriesIndex,
      HDMF_COMMON::VectorIndex,
      "timeseries_index",
      "Index for timeseries.")
  */

  REGISTER_SUBCLASS(TimeIntervals,
                    DynamicTable,
                    AQNWB::SPEC::CORE::namespaceName)
};

}  // namespace AQNWB::NWB

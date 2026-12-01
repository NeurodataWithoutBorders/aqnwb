#pragma once

#include <memory>
#include <string>

#include "io/BaseIO.hpp"
#include "io/ReadIO.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/hdmf/base/Data.hpp"
#include "nwb/hdmf/table/DynamicTable.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "spec/hdmf_common.hpp"

namespace AQNWB::NWB
{
/**
 * @brief DynamicTableRegion provides a link from one table to an index or
 * region of another.
 *
 * The data are the (zero-based) indices of the referenced rows of the target
 * table, which is referenced by the `table` attribute. DynamicTableRegion can
 * be used as a column of a DynamicTable (via ColumnSpec) or as a dataset of
 * another type, e.g., the `electrodes` of an ElectricalSeries or the `rois` of
 * a RoiResponseSeries.
 */
class DynamicTableRegion : public VectorData
{
public:
  /**
   * @brief Specification for initializing a DynamicTableRegion.
   *
   * The data must be a 1D array of integers. To use a DynamicTableRegion as a
   * column of a DynamicTable, use ColumnSpec<DynamicTableRegion>.
   */
  struct Spec : public VectorData::Spec
  {
    /// @brief The path of the referenced DynamicTable. Required.
    DEFINE_SPEC_FIELD(Spec, std::string, tablePath, withTablePath, "")

    // Setters inherited from VectorData::Spec
    INHERIT_SPEC_SETTER(Spec, VectorData::Spec, data, withData)
    INHERIT_SPEC_SETTER(Spec, VectorData::Spec, description, withDescription)

    /**
     * @brief Validate the spec.
     * @return Status::Success if the spec is valid, otherwise Status::Failure.
     */
    Status validate() const override;

    /**
     * @brief Get the path of the referenced table.
     * @return The table path.
     */
    std::vector<std::string> getReferencedPaths() const override
    {
      return {tablePath};
    }
  };

  // Register the DynamicTableRegion as a subclass of VectorData
  REGISTER_SUBCLASS(DynamicTableRegion,
                    VectorData,
                    AQNWB::SPEC::HDMF_COMMON::namespaceName)

  /**
   * @brief Destructor
   */
  ~DynamicTableRegion() override;

  /**
   * @brief Initialize the DynamicTableRegion from a spec.
   *
   * Checks the data type and shape of the data (also of linked data) and that
   * the referenced table exists, then creates the dataset with the description
   * attribute and the reference to the table. Nothing is written if a check
   * fails.
   *
   * @param spec The specification of the DynamicTableRegion.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  DEFINE_REFERENCED_REGISTERED_FIELD(
      readTable,
      DynamicTable,
      "table",
      Reference to the DynamicTable object that this region applies to.)

protected:
  /**
   * @brief Constructor.
   * @param path The location of the DynamicTableRegion in the file.
   * @param io A shared pointer to the IO object.
   */
  DynamicTableRegion(const std::string& path, std::shared_ptr<IO::BaseIO> io);
};
}  // namespace AQNWB::NWB

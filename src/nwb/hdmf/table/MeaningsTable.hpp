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
// Forward declarations for referenced types
namespace AQNWB::NWB
{
class ElementIdentifiers;
class VectorData;
}  // namespace AQNWB::NWB
// Include for the namespace schema header
#include "spec/hdmf_common.hpp"

namespace AQNWB::NWB
{

/**
 * @brief A table to store information about the meanings of values in a
 * referenced VectorData object. All possible values of the referenced
 * VectorData object should be present in the 'value' column of this table, even
 * if the value is not observed in the data. Additional columns may be added to
 * store additional metadata about each value. The name of the MeaningsTable
 * should correspond to the name of the referenced VectorData object with a
 * "_meanings" suffix. e.g., if the referenced VectorData object is named
 * "stimulus_type", the corresponding MeaningsTable should be named
 * "stimulus_type_meanings".
 */
class MeaningsTable : public AQNWB::NWB::DynamicTable
{
public:
  /**
   * @brief Specification for initializing a MeaningsTable.
   */
  struct Spec : public DynamicTable::Spec
  {
    /// @brief Constructor. Sets the default description.
    Spec()
    {
      description =
          "A table to store information about the meanings of values in a "
          "referenced VectorData object.";
    }

    /**
     * @brief Path of the VectorData column whose values this table describes.
     * Required; written as the `target` reference attribute.
     */
    DEFINE_SPEC_FIELD(Spec, std::string, targetPath, withTargetPath, "")

    /**
     * @brief Data type of the `value` column. Required if `columns` is empty,
     * to create the default columns (createDefaultColumnSpecs). If `columns`
     * is set, it is optional and, if set, must match the data type of the
     * `value` column.
     */
    DEFINE_SPEC_FIELD(Spec,
                      std::optional<AQNWB::IO::BaseDataType>,
                      valueType,
                      withValueType,
                      std::nullopt)
    INHERIT_SPEC_SETTER(Spec, DynamicTable::Spec, description, withDescription)
    INHERIT_SPEC_SETTER(Spec, DynamicTable::Spec, columns, withColumns)

    /**
     * @brief Validate the spec.
     *
     * Checks that `targetPath` is set, that either `columns` or `valueType`
     * is set, and that a `valueType` set together with `columns` matches the
     * data type of the `value` column.
     *
     * @return Status::Success if the spec is valid, otherwise
     * Status::Failure.
     */
    Status validate() const override;
  };

  /**
   * @brief Virtual destructor.
   */
  virtual ~MeaningsTable() override {}

  /**
   * @brief Validates the provided data specifications for the MeaningsTable.
   * @param columnSpecs The column specs to validate.
   * @param isSubset Whether the column specs are only a subset of the columns
   * of the table (see DynamicTable::validateColumnSpecs).
   * @return Status::Success if the specifications are valid, otherwise
   * Status::Failure.
   */
  Status validateColumnSpecs(const std::vector<ColumnSpecPtr>& columnSpecs,
                             bool isSubset = false) const override;

  /**
   * @brief Creates the default column specs for the MeaningsTable.
   * @param valueDataType The data type of the 'value' column in the
   * MeaningsTable.
   * @param rowChunkSize The chunk size for the rows of the table.
   * @return A vector of ColumnSpecPtr containing the default specs.
   */
  static std::vector<ColumnSpecPtr> createDefaultColumnSpecs(
      const AQNWB::IO::BaseDataType& valueDataType,
      const SizeType rowChunkSize = 100);

  /**
   * @brief Creates the default column specs.
   * @deprecated Use createDefaultColumnSpecs instead.
   * @return A vector of ColumnSpecPtr containing the default specs.
   */
  [[deprecated("use createDefaultColumnSpecs")]]
  static std::vector<ColumnSpecPtr> createDefaultDataSpecs(
      const AQNWB::IO::BaseDataType& valueDataType,
      const SizeType rowChunkSize = 100);

  /**
   * @brief Initialize the object
   * @deprecated Use initialize(const Spec&) instead.
   * @param targetVectorData The VectorData object that this MeaningsTable is
   * associated with.
   * @param valueDataType The data type of the 'value' column in the
   * MeaningsTable.
   * @param description Description of the table (optional)
   * @param columnSpecs The column specifications to use for initialization.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  [[deprecated("Use MeaningsTable::initialize(const MeaningsTable::Spec&)")]]
  Status initialize(const VectorData& targetVectorData,
                    const AQNWB::IO::BaseDataType& valueDataType,
                    const std::string& description =
                        "A table to store information about the meanings of "
                        "values in a referenced VectorData object.",
                    const std::vector<ColumnSpecPtr>& columnSpecs = {});

  /**
   * @brief Initialize the object from a spec.
   * @param spec The specification of the table. If `spec.columns` is empty,
   * the default columns (createDefaultColumnSpecs) are created from
   * `spec.valueType`.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  DEFINE_REGISTERED_FIELD(
      readValueColumn,
      AQNWB::NWB::VectorData,
      "value",
      "The value of a row in the referenced VectorData object.")

  DEFINE_REGISTERED_FIELD(
      readMeaningColumn,
      AQNWB::NWB::VectorDataTyped<std::string>,
      "meaning",
      "The meaning of the value in the referenced VectorData object.")

  DEFINE_REFERENCED_REGISTERED_FIELD(readTarget,
                                     AQNWB::NWB::VectorData,
                                     "target",
                                     "Reference to the VectorData object for "
                                     "which this table provides meanings.")

  REGISTER_SUBCLASS(MeaningsTable,
                    DynamicTable,
                    AQNWB::SPEC::HDMF_COMMON::namespaceName)

protected:
  /**
   * @brief Constructor
   * @param path Path to the object in the file
   * @param io IO object for reading/writing
   */
  MeaningsTable(const std::string& path, std::shared_ptr<AQNWB::IO::BaseIO> io);
};

}  // namespace AQNWB::NWB

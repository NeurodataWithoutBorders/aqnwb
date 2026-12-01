#pragma once

#include <algorithm>
#include <any>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/ReadIO.hpp"
#include "io/RecordingObjects.hpp"
#include "nwb/hdmf/base/Container.hpp"
#include "nwb/hdmf/table/ColumnSpec.hpp"
#include "nwb/hdmf/table/ElementIdentifiers.hpp"
#include "nwb/hdmf/table/VectorData.hpp"
#include "spec/hdmf_common.hpp"

namespace AQNWB::NWB
{
class MeaningsTable;
}  // namespace AQNWB::NWB

namespace AQNWB::NWB
{
/**
 * @brief Represents a group containing multiple datasets that are aligned on
 * the first dimension
 *
 * This class inherits from the `Container` class and provides methods to add
 * columns of different types of data to the table.
 */
class DynamicTable : public Container
{
public:
  /// @brief Shared pointer to the spec of a column (see ColumnSpec).
  using ColumnSpecPtr = AQNWB::NWB::ColumnSpecPtr;

  /// @brief Deprecated name of ColumnSpecBase.
  using DataSpec [[deprecated("use ColumnSpecBase")]] = ColumnSpecBase;

  /// @brief Deprecated name of ColumnSpecPtr.
  using DataSpecPtr [[deprecated("use ColumnSpecPtr")]] = ColumnSpecPtr;

public:
  using CellValue = AQNWB::NWB::CellValue;
  using RowData = std::unordered_map<std::string, CellValue>;

  // Register the TimeSeries as a subclass of Container
  REGISTER_SUBCLASS(DynamicTable,
                    Container,
                    AQNWB::SPEC::HDMF_COMMON::namespaceName)

  /**
   * @brief Specification for initializing a DynamicTable.
   *
   * Table types extend this spec with their additional fields, or use it
   * directly (`using Spec = DynamicTable::Spec;`) if they have none. They
   * also provide a `createDefaultColumnSpecs` method to create their default
   * columns.
   */
  struct Spec : public Container::Spec
  {
    /**
     * @brief Description of what is in this dynamic table. The description
     * attribute is not written if empty.
     */
    DEFINE_SPEC_FIELD(Spec, std::string, description, withDescription, "")

    /**
     * @brief Ordered specs of the columns to create (see ColumnSpec). If
     * empty, the default columns of the table type are created.
     */
    DEFINE_SPEC_FIELD(
        Spec, std::vector<ColumnSpecPtr>, columns, withColumns, {})
  };

protected:
  /**
   * @brief Constructor.
   * @param path The location of the table in the file.
   * @param io A shared pointer to the IO object.
   */
  DynamicTable(const std::string& path, std::shared_ptr<IO::BaseIO> io);

public:
  /**
   * @brief Destructor
   */
  ~DynamicTable() override;

  /**
   * @brief Initializes the `DynamicTable` object by creating NWB attributes and
   * optional configured data columns.
   *
   * @deprecated Use initialize(const Spec&) instead.
   *
   * @param description The description of the table (optional).
   * @param columnSpecs Optional ordered specs of the columns to create. If
   *        empty, the default columns (createDefaultColumnSpecs) are created.
   * @return Status::Success if successful, otherwise Status::Failure.
   * @throw std::invalid_argument if the provided column specs are invalid.
   */
  [[deprecated("Use DynamicTable::initialize(const DynamicTable::Spec&)")]]
  Status initialize(const std::string& description,
                    const std::vector<ColumnSpecPtr>& columnSpecs = {});

  /**
   * @brief Initializes the `DynamicTable` object from a spec.
   *
   * Checks the spec and the column specs (see validateColumnSpecs) before
   * anything is written, and then creates the group, the description
   * attribute, and the columns.
   *
   * @param spec The specification of the table. If `spec.columns` is empty,
   *        the default columns (createDefaultColumnSpecs) are created.
   * @return Status::Success if successful, otherwise Status::Failure (also if
   *         the column specs are invalid).
   */
  Status initialize(const Spec& spec);

  /**
   * @brief Validates the provided column specs for the table.
   *
   * Checks that each spec is valid (ColumnSpecBase::validate) and that the
   * columns required by the table type exist. It can be called during
   * initialization or separately by the user to validate a proposed schema.
   * Table types override it to check their required columns, and call the
   * implementation of their base class first.
   *
   * @param columnSpecs The column specs to validate.
   * @return Status::Success if the specs are valid, otherwise
   * Status::Failure.
   */
  virtual Status validateColumnSpecs(
      const std::vector<ColumnSpecPtr>& columnSpecs) const;

  /**
   * @brief Create the default column specs for a DynamicTable.
   *
   * The default DynamicTable schema consists only of the built-in
   * ElementIdentifiers `id` dataset. Callers may use this as a starting point,
   * modify the returned vector, and pass the result to initialize().
   *
   * @param rowChunkSize Chunk size to use for the default id dataset.
   * @return Ordered default column specs for the table.
   */
  static std::vector<ColumnSpecPtr> createDefaultColumnSpecs(
      const SizeType rowChunkSize = 100);

  /**
   * @brief Create the default column specs for a DynamicTable.
   * @deprecated Use createDefaultColumnSpecs instead.
   * @param rowChunkSize Chunk size to use for the default id dataset.
   * @return Ordered default column specs for the table.
   */
  [[deprecated("use createDefaultColumnSpecs")]]
  static std::vector<ColumnSpecPtr> createDefaultDataSpecs(
      const SizeType rowChunkSize = 100)
  {
    return createDefaultColumnSpecs(rowChunkSize);
  }

  /**
   * @brief Finalizes writing the DynamicTable.
   *
   * Finalizes the DynamicTable once the table has been set up.
   *
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status finalize() override;

  /**
   * @brief Adds a column of vector string data to the table.
   *
   * If the VectorData has already been added to the table, it will not be
   * added again, but the values will still be appended to the existing dataset.
   *
   * @param vectorData A unique pointer to the `VectorData` dataset.
   * @param values The vector of string values.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status addColumn(const std::shared_ptr<VectorData>& vectorData,
                   const std::vector<std::string>& values);

  /**
   * @brief Adds a column to the table from a column spec.
   *
   * This is the preferred overload for adding columns after table creation
   * (i.e. after initialize() has been called but before startRecording()).
   * It is consistent with the column specs used by initialize(): the spec
   * holds the column name and the spec of the column object, and the table
   * creates and initializes the column internally. It works for any
   * VectorData subtype (see ColumnSpec). The spec is validated before anything
   * is written.
   *
   * @param columnSpec The spec of the column to add.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status addColumn(const ColumnSpecPtr& columnSpec);

  /**
   * @brief Adds an already-initialized column to the table without writing
   * data.
   *
   * Kept for backward compatibility. Prefer addColumn(ColumnSpecPtr) for new
   * code, which is consistent with the column specs used by initialize().
   *
   * @param vectorData A shared pointer to the already-initialized `VectorData`.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status addColumn(const std::shared_ptr<VectorData>& vectorData);

  /**
   * @brief Adds a column of references to the table.
   * @param name The name of the column.
   * @param colDescription The description of the column.
   * @param dataset The vector of string values representing the references.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status addReferenceColumn(const std::string& name,
                            const std::string& colDescription,
                            const std::vector<std::string>& dataset);

  /**
   * @brief Adds a single row to the table.
   * @param row The row data to add.
   * @param rowId The ID of the row (optional).
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status addRow(const AQNWB::Types::RowData& row,
                const std::optional<int>& rowId = std::nullopt);

  /**
   * @brief Adds multiple rows to the table.
   * @param rows The vector of row data to add.
   * @param rowIds The vector of row IDs (optional).
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status addRows(const std::vector<AQNWB::Types::RowData>& rows,
                 const std::vector<int>& rowIds = {});

  /**
   * @brief Get the number of rows in the table.
   * @return The number of rows.
   */
  SizeType getNumberOfRows() const;

  /**
   * @brief Read rows from the table.
   *
   * @param start The starting row index.
   * @param count The number of rows to read. If SizeTypeNotSet, reads to the
   * end of the table. May be adjusted if start + count exceeds the number of
   * rows.
   * @param colNames The names of the columns to read. If empty, reads all
   * columns.
   * @param includeId Whether to include the 'id' column in the result.
   * @return A vector of RowData objects.
   * @throws std::invalid_argument if start index is out of bounds.
   */
  std::vector<AQNWB::Types::RowData> readRows(
      SizeType start = 0,
      SizeType count = Types::SizeTypeNotSet,
      const std::vector<std::string>& colNames = {},
      bool includeId = true);

  /**
   * @brief Convert the table to a string representation.
   *
   * @param start The starting row index.
   * @param count The number of rows to read.
   * @param colNames The names of the columns to read. If empty, reads all
   * columns.
   * @param includeId Whether to include the 'id' column in the result.
   * @return A string representation of the table.
   */
  std::string toString(SizeType start = 0,
                       SizeType count = Types::SizeTypeNotSet,
                       const std::vector<std::string>& colNames = {},
                       bool includeId = true);

  /**
   * @brief Sets the values of the element identifiers on the table.
   * @param values The vector of id values.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status setRowIDs(const std::vector<int>& values);

  /**
   * @brief Sets the column names of the DynamicTable
   *
   * All changes to the column names will be flushed to the file.
   * If the newColNames is identical to the existing column names,
   * then no changes will be made.
   *
   * @exception Throws std::invalid_argument if the newColNames vector does not
   * contain all columns of the table. I.e., the newColNames vector
   * must be a permutation of the existing column names.
   * @param newColNames The vector of new column names.
   */
  virtual void setColNames(const std::vector<std::string>& newColNames);

  /**
   * @brief Create a MeaningsTable for a specific VectorData column in this
   * DynamicTable.
   *
   * The function creates and fully initializes a MeaningsTable for the
   * specified VectorData column in this DynamicTable. The MeaningsTable will
   * be created at the path "meanings_tables/<columnName>_meanings" within this
   * DynamicTable.
   *
   * @param columnName The name of the VectorData column for which to create the
   * MeaningsTable.
   * @param rowChunkSize The chunk size for the rows in the MeaningsTable
   * (optional, default: 100).
   * @return A shared pointer to the created MeaningsTable, or nullptr if
   * creation failed.
   */
  std::shared_ptr<MeaningsTable> createMeaningsTable(
      const std::string& columnName, const SizeType rowChunkSize = 100);

  /**
   * @brief Type trait to determine the return type of readColumn.
   *
   * If T is a subclass of VectorData, the return type is T.
   * Otherwise, the return type is VectorDataTyped<T>.
   */
  template<typename T>
  struct ColumnReturnType
  {
    using type =
        typename std::conditional<std::is_base_of<VectorData, T>::value,
                                  T,
                                  VectorDataTyped<T>>::type;
  };

  /**
   * @brief Type trait identifying non-registered typed VectorData facades.
   *
   * VectorDataTyped instances provide compile-time value typing without
   * becoming the single canonical RegisteredType cached for a dataset path.
   */
  template<typename T>
  struct IsVectorDataTyped : std::false_type
  {
  };

  template<typename DTYPE>
  struct IsVectorDataTyped<VectorDataTyped<DTYPE>> : std::true_type
  {
  };

  /**
   * @brief Read an arbitrary column of the DynamicTable
   *
   * For columns defined in the schema the corresponding DEFINE_REGISTERED_FIELD
   * read functions are preferred because they help avoid the need for
   * specifying the specific name of the column and data type to use.
   *
   * If the template parameter T is a subclass of VectorData (e.g.,
   * TimestampVectorData), the function returns a shared pointer to T.
   * Otherwise, it returns a shared pointer to VectorDataTyped<T>.
   *
   * @tparam T The data type of the column or the specific VectorData subclass.
   * @param colName The name of the column to read.
   * @return The VectorData object representing the column or a nullptr if the
   * column doesn't exist.
   */
  template<typename T = std::any>
  std::shared_ptr<typename ColumnReturnType<T>::type> readColumn(
      const std::string& colName)
  {
    using ReturnType = typename ColumnReturnType<T>::type;
    std::string columnPath = AQNWB::mergePaths(m_path, colName);
    auto ioPtr = getIO();
    if (ioPtr != nullptr) {
      if (ioPtr->objectExists(columnPath)) {
        if (ioPtr->getStorageObjectType(columnPath)
            == StorageObjectType::Dataset)
        {
          if constexpr (std::is_base_of<VectorData, T>::value
                        && !IsVectorDataTyped<ReturnType>::value)
          {
            // Resolve the concrete on-disk registered type before caching it.
            auto column = RegisteredType::create(columnPath, ioPtr);
            return std::dynamic_pointer_cast<ReturnType>(column);
          } else {
            return ReturnType::create(columnPath, ioPtr);
          }
        }
      }
    } else {
      std::cerr << "IO object has been deleted. Can't read column: " << colName
                << " in DynamicTable: " << m_path << std::endl;
    }
    return nullptr;
  }

  DEFINE_ATTRIBUTE_FIELD(readColNames,
                         std::string,
                         "colnames",
                         The names of the columns in the table)

  DEFINE_ATTRIBUTE_FIELD(readDescription,
                         std::string,
                         "description",
                         Description of what is in this dynamic table)

  DEFINE_REGISTERED_FIELD(
      readIdColumn,
      ElementIdentifiers,
      "id",
      "unique identifiers for the rows of this dynamic table")

  /**
   * @brief Returns the instance of the class representing the named
   * MeaningsTable field.
   *
   * This overload is declared here and defined in DynamicTable.cpp so callers
   * that include only DynamicTable.hpp do not need MeaningsTable.hpp to use the
   * default MeaningsTable accessor.
   *
   * @param objectName The name of the object to retrieve.
   * @return A shared pointer to a MeaningsTable representing the object. May
   * return nullptr if the path does not exist.
   */
  std::shared_ptr<MeaningsTable> readMeaningsTable(
      const std::string& objectName) const;

  /**
   * @brief Returns the instance of the class representing the named
   * MeaningsTable field for write.
   *
   * This overload is declared here and defined in DynamicTable.cpp so callers
   * that include only DynamicTable.hpp do not need MeaningsTable.hpp to use the
   * default MeaningsTable accessor.
   *
   * **NOTE:** Use createMeaningsTable() to create and initialize a new
   * MeaningsTable for a specific column.
   *
   * @param objectName The name of the object to retrieve.
   * @return A shared pointer to a MeaningsTable representing the object.
   */
  std::shared_ptr<MeaningsTable> createMeaningsTableInstance(
      const std::string& objectName) const;

protected:
  /**
   * @brief Adds multiple rows to the table, except for the values of the
   * skipped columns.
   *
   * Same as addRows, but the skipped columns (and the index columns of
   * skipped ragged columns) are neither required in the rows nor written.
   * Subclasses use it to write columns that RowData cannot represent (e.g.,
   * multi-dimensional or compound columns) themselves, such that all columns
   * keep the same number of rows.
   *
   * @param rows The vector of row data to add.
   * @param rowIds The vector of row IDs (optional).
   * @param skippedColumns The names of the columns written by the caller.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status addRowsExcept(const std::vector<AQNWB::Types::RowData>& rows,
                       const std::vector<int>& rowIds,
                       const std::unordered_set<std::string>& skippedColumns);

  /**
   * @brief Throws if the column specs are invalid for this table type.
   *
   * Used by the deprecated positional `initialize` methods of the table types,
   * which throw for invalid column specs, unlike initialize(const Spec&).
   *
   * @param columnSpecs The column specs to check (see validateColumnSpecs).
   * @throw std::invalid_argument if the column specs are invalid.
   */
  void throwIfInvalidColumnSpecs(
      const std::vector<ColumnSpecPtr>& columnSpecs) const;

  /**
   *  @brief Add a column name to m_colNames while preventing duplicates
   *
   *  If the column name already exists in m_colNames, it will not be added
   * again. The function returns the index of the column name in m_colNames,
   * whether it was newly added or already existed. If the column name is new,
   * it will be appended to the end of m_colNames. Any changes to m_colNames
   * will be flushed to the file.
   *  @param colName The name of the column to add
   *  @return Index of the column name in m_colNames
   */
  SizeType addColumnName(const std::string& colName);

  /**
   * @brief Flush the column names to the file.
   *
   * This function writes the current column names in m_colNames to the file as
   * an attribute.
   *
   * @return Status::Success if successful, otherwise Status::Failure.
   */

  Status flushColNames();

  /**
   * @brief Internal state structure tracking a configured table column.
   */
  struct ConfiguredColumn
  {
    std::string name;  ///< The column name
    IO::BaseDataType dataType;  ///< The underlying data type
    std::shared_ptr<VectorData>
        column;  ///< Shared pointer to the column dataset
  };

  /**
   * @brief Look up an already-configured column by name.
   *
   * Configured columns are created and registered once during initialize()
   * via the column specs. This accessor allows subclasses (and finalize()
   * logic) to write data into the existing VectorData objects rather than
   * creating new ones, which would register duplicate recording objects.
   *
   * @param name The name of the configured column to retrieve.
   * @return A shared pointer to the configured VectorData column, or nullptr if
   * no column with the given name has been configured.
   */
  std::shared_ptr<VectorData> getConfiguredColumn(
      const std::string& name) const;

  /**
   * @brief Register a column in the table's column registry.
   *
   * Adds the column to the ordered list of configured columns, records its
   * name-to-index lookup, and adds its name to the colnames attribute. If a
   * column of the same name is already registered, returns the existing index
   * and modifies no state.
   */
  SizeType registerColumn(const std::shared_ptr<VectorData>& column);

  /**
   * @brief Clear all registered columns and column names.
   *
   * Resets the internal registry of configured columns, the column names list,
   * and the row identifiers dataset. This is used by initialize() before
   * rebuilding the table's column configuration from data specs.
   */
  void clearColumns();

  /**
   * @brief Create and initialize the objects of multiple columns.
   *
   * @param columnSpecs The specs of the columns to create.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status configureDataObjects(const std::vector<ColumnSpecPtr>& columnSpecs);

  /**
   * @brief Create and initialize the object of a single column.
   *
   * @param columnSpec The spec of the column to create.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status configureDataObject(const ColumnSpecBase& columnSpec);

  /**
   * @brief Ensure that all configured columns are loaded from the file.
   *
   * This function checks whether all configured columns have been loaded into
   * memory. If any configured column is not yet loaded, it attempts to load it
   * from the file.
   *
   * @return Status::Success if all configured columns are loaded successfully,
   * otherwise Status::Failure.
   */
  Status ensureConfiguredColumnsLoaded();

  /**
   * @brief Load all configured columns and row element identifiers from the
   * file.
   *
   * Invoked automatically when rows are added to a previously initialized but
   * newly loaded table. It registers existing columns based on colnames.
   *
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status loadConfiguredColumnsFromFile();

  /**
   * @brief Validate the concrete specification, shape, and optionally data
   * type of a required column.
   *
   * @tparam RequiredDataT The class required for the column (e.g.,
   * VectorData), i.e., the column spec must be a ColumnSpec<RequiredDataT>.
   * @param requiredName Name of the required column.
   * @param columnSpecs Column specs to inspect.
   * @param expectedDataType Required data type, if the column has a fixed
   * schema data type.
   * @return Status::Success when every spec for the required column has the
   * required concrete type, is one-dimensional, and has the expected data
   * type when specified; otherwise Status::Failure.
   */
  template<typename RequiredDataT>
  Status checkRequiredColumnSpec(const std::string& requiredName,
                                 const std::vector<ColumnSpecPtr>& columnSpecs,
                                 const std::optional<IO::BaseDataType>&
                                     expectedDataType = std::nullopt) const
  {
    std::vector<IO::BaseDataType> allowedDataTypes;
    if (expectedDataType.has_value()) {
      allowedDataTypes.push_back(expectedDataType.value());
    }
    return checkRequiredColumnSpec<RequiredDataT>(
        requiredName, columnSpecs, allowedDataTypes);
  }

  /**
   * @brief Check that a required column spec exists and has one of the
   * allowed data types.
   *
   * Same as checkRequiredColumnSpec() with a single expected data type, but
   * accepts any of the given data types (e.g., float32 or float64 for columns
   * with dtype `float` in the schema).
   *
   * @tparam RequiredDataT The class required for the column (e.g.,
   * VectorData).
   * @param requiredName The name of the required column.
   * @param columnSpecs The column specs to check.
   * @param allowedDataTypes The allowed data types. If empty, the data type is
   * not checked.
   * @return Status::Success if the column exists, uses the required concrete
   * type, is one-dimensional, and has one of the allowed data types;
   * otherwise Status::Failure.
   */
  template<typename RequiredDataT>
  Status checkRequiredColumnSpec(
      const std::string& requiredName,
      const std::vector<ColumnSpecPtr>& columnSpecs,
      const std::vector<IO::BaseDataType>& allowedDataTypes) const
  {
    bool found = false;
    for (const auto& spec : columnSpecs) {
      if (!spec || spec->name != requiredName) {
        continue;
      }

      found = true;
      if (!std::dynamic_pointer_cast<ColumnSpec<RequiredDataT>>(spec)) {
        std::cerr << "DynamicTable::checkRequiredColumnSpec: required column '"
                  << requiredName << "' does not have the required type."
                  << std::endl;
        return Status::Failure;
      }
      const IO::ArrayDataSetConfig* dataConfig = spec->getDataConfig();
      if (dataConfig == nullptr) {
        std::cerr << "DynamicTable::checkRequiredColumnSpec: required column '"
                  << requiredName << "' has no dataset configuration."
                  << std::endl;
        return Status::Failure;
      }
      if (dataConfig->getShape().size() != 1) {
        std::cerr << "DynamicTable::checkRequiredColumnSpec: required column '"
                  << requiredName << "' must be one-dimensional." << std::endl;
        return Status::Failure;
      }
      if (!allowedDataTypes.empty()
          && std::none_of(allowedDataTypes.begin(),
                          allowedDataTypes.end(),
                          [dataConfig](const IO::BaseDataType& dataType)
                          { return dataConfig->getType() == dataType; }))
      {
        std::cerr << "DynamicTable::checkRequiredColumnSpec: required column '"
                  << requiredName << "' has an invalid data type." << std::endl;
        return Status::Failure;
      }
    }

    if (!found) {
      std::cerr << "DynamicTable::checkRequiredColumnSpec: required column '"
                << requiredName << "' not found." << std::endl;
      return Status::Failure;
    }
    return Status::Success;
  }

  /**
   * @brief Write a buffer of data to a configured column.
   *
   * This function writes the provided buffer of data to the specified
   * configured column. The column must have been previously configured via
   * the column specs during initialize().
   *
   * @param configuredColumn The configured column to which to write data.
   * @param buffer The buffer of data to write.
   * @param rowCount The number of rows in the buffer.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status writeColumnBuffer(
      const ConfiguredColumn& configuredColumn,
      const IO::BaseDataType::BaseDataVectorVariant& buffer,
      SizeType rowCount);

  /**
   * @brief Generate row IDs for the table.
   *
   * @param rowCount The number of rows for which to generate IDs.
   * @return A vector of generated row IDs.
   */
  std::vector<int> generateRowIDs(SizeType rowCount);

  /**
   * @brief Names of the columns in the table.
   */
  std::vector<std::string> m_colNames;

  /**
   * @brief The row ids data object for write
   */
  std::shared_ptr<ElementIdentifiers> m_rowElementIdentifiers;

  /**
   * @brief Ordered list of configured columns managed by the table.
   */
  std::vector<ConfiguredColumn> m_configuredColumns;

  /**
   * @brief Lookup map from column name to its index in m_configuredColumns.
   */
  std::unordered_map<std::string, SizeType> m_configuredColumnIndices;
};
}  // namespace AQNWB::NWB

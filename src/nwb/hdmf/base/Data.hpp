#pragma once

#include <any>
#include <iostream>
#include <memory>

#include "Types.hpp"
#include "io/BaseIO.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/RegisteredTypeSpec.hpp"
#include "spec/hdmf_common.hpp"

namespace AQNWB::NWB
{

using CellValue = AQNWB::Types::CellValue;

class ColumnSpecBase;
template<typename DataT>
class ColumnSpec;

/**
 * @brief An abstract data type for a dataset.
 * @tparam DTYPE The data type of the data managed by Data
 */
class Data : public RegisteredType
{
public:
  /**
   * @brief Specification for initializing a Data object.
   *
   * Dataset types follow the same Spec convention as group types (see
   * RegisteredTypeSpec): each dataset type `T` has a nested `T::Spec` and
   * `initialize(const T::Spec&)`. To use a dataset type as a column of a
   * DynamicTable, see ColumnSpec.
   */
  struct Spec : public RegisteredTypeSpec
  {
    /// @brief Shared pointer to a dataset configuration (const)
    using DataConfigPtr = std::shared_ptr<const IO::BaseArrayDataSetConfig>;

    /**
     * @brief Configuration of the dataset including data type, shape, and
     * chunking. May also be a LinkArrayDataSetConfig to link to an existing
     * dataset. Required. `withData` also takes a configuration by reference and
     * stores a copy (see DEFINE_SPEC_FIELD).
     */
    DEFINE_SPEC_FIELD(Spec, DataConfigPtr, data, withData, nullptr)

    /**
     * @brief Validate the spec.
     * @return Status::Success if the dataset configuration is set, otherwise
     * Status::Failure.
     */
    Status validate() const override;

    /**
     * @brief Get the paths of the objects that the dataset references (e.g.,
     * the target of a VectorIndex).
     *
     * A DynamicTable checks that these objects exist (or are earlier columns
     * of the table) before it writes anything. Specs with reference fields
     * override it.
     *
     * @return The referenced paths (empty by default).
     */
    virtual std::vector<std::string> getReferencedPaths() const { return {}; }

    /**
     * @brief Check that the objects in the file that the dataset references
     * have the right type (e.g., that the target of a VectorIndex is a
     * VectorData).
     *
     * Called by `initialize` and, for the columns whose referenced objects are
     * not part of the table, by DynamicTable::initialize before anything is
     * written. Specs with reference fields override it.
     *
     * @param io The IO object of the file.
     * @return Status::Success if the referenced objects are valid (by default,
     * always), otherwise Status::Failure.
     */
    virtual Status validateReferencedObjects(
        const std::shared_ptr<IO::BaseIO>& io) const
    {
      (void)io;
      return Status::Success;
    }
  };

  /// @brief Deprecated name of ColumnSpecBase.
  using DataSpecBase [[deprecated("use AQNWB::NWB::ColumnSpecBase")]] =
      ColumnSpecBase;

  /// @brief Deprecated name of ColumnSpec.
  template<typename DataT>
  using DataSpec [[deprecated("use AQNWB::NWB::ColumnSpec")]] =
      ColumnSpec<DataT>;

  // Register the Data class with the type registry
  REGISTER_SUBCLASS(Data, RegisteredType, "hdmf-common")

protected:
  /**
   * @brief Constructor.
   *
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   */
  Data(const std::string& path, std::shared_ptr<IO::BaseIO> io);

public:
  /**
   * @brief Virtual destructor.
   */
  virtual ~Data() override {}

  /**
   * @brief Initialize the dataset from a spec.
   *
   * Validates the spec and then creates the dataset (or link) and the common
   * NWB attributes. Nothing is written if the spec is invalid.
   *
   * @param spec The specification of the dataset.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  /**
   *  @brief Initialize the dataset for the Data object
   *
   * @deprecated Use initialize(const Spec&) instead.
   *
   * @param dataConfig The configuration for the dataset
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  [[deprecated("use initialize(const Data::Spec&)")]]
  Status initialize(const IO::BaseArrayDataSetConfig& dataConfig);

  /**
   * @brief Check whether the dataset has been initialized
   */
  inline bool isInitialized() { return this->readData()->exists(); }

  /**
   * @brief Reads a range of cell values from the dataset.
   *
   * The function reads a slice of data from the dataset based on the provided
   * start, count, stride, and block parameters. It returns a vector of
   * CellValue objects, where each CellValue contains the data for a cell. This
   * is used for reading data from the VectorData column in a DynamicTable. For
   * regular data read of values used readData()->values() or
   * readData()->valuesGeneric() instead.
   *
   * @param start The starting indices for the slice (optional).
   * @param count The number of elements to read for each dimension (optional).
   * @param stride The stride for each dimension (optional).
   * @param block The block size for each dimension (optional).
   * @return A vector of CellValue, where each CellValue contains the data for a
   * cell.
   */
  virtual std::vector<AQNWB::Types::CellValue> readCellValues(
      const SizeArray& start = {},
      const SizeArray& count = {},
      const SizeArray& stride = {},
      const SizeArray& block = {});

  // Define the data fields to expose for lazy read access
  DEFINE_DATASET_FIELD(readData, recordData, std::any, "", The main data)

  DEFINE_ATTRIBUTE_FIELD(readNeurodataType,
                         std::string,
                         "neurodata_type",
                         The name of the type)

  DEFINE_ATTRIBUTE_FIELD(readNamespace,
                         std::string,
                         "namespace",
                         The name of the namespace)

protected:
  /**
   * @brief Check that the target of linked data has the given attributes.
   *
   * The initialize methods of the dataset types call it before anything is
   * written, with the attributes that their type requires, since the
   * attributes of linked data are not written.
   *
   * @param spec The spec of the dataset.
   * @param requiredAttributes The attributes the target must have.
   * @return Status::Success if the data is not a link or the target exists
   * and has the attributes, otherwise Status::Failure.
   */
  Status checkLinkedDataTarget(
      const Spec& spec,
      const std::vector<std::string>& requiredAttributes) const;
};

/**
 * @brief A typed data container for a dataset.
 *
 * This typed variant of Data allows for the specification of the data type
 * at compile time, enabling type-safe access to the data. This is useful for
 * data read to simplify access when the type is known. While we can use
 * the typed version also for data write, in most case the base version
 * of Data is sufficient. NOTE: Only Data is registered with the
 * RegisteredType class registry. The DataTyped class is not registered
 * since the DTYPE information is not available as part of the neurodata_type
 * attribute in the NWB file.
 *
 * @tparam DTYPE The data type of the data managed by DataTyped
 */
template<typename DTYPE = std::any>
class DataTyped : public Data
{
  friend class AQNWB::NWB::RegisteredType; /* base can call constructor */

protected:
  /**
   * @brief Constructor.
   *
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   */
  DataTyped(const std::string& path, std::shared_ptr<IO::BaseIO> io)
      : Data(path, io)
  {
  }

  using Data::Data; /* inherit from immediate base */

public:
  /** \brief Factor method to create a DataTyped object.
   *
   * This is required here since DataTyped is a template class and
   * is not being registered with the RegisteredType class registry via
   * REGISTER_SUBCLASS.
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   * @return A shared pointer to the created NWBFile object, or nullptr if
   * creation failed.
   */
  static std::shared_ptr<DataTyped> create(
      const std::string& path, std::shared_ptr<AQNWB::IO::BaseIO> io);

  /**
   * @brief Virtual destructor.
   */
  virtual ~DataTyped() override {}

  /**
   *  \brief Create a DataTyped object from a Data object
   *
   *  This function is useful when the type of the data is known and we want
   *  read data in a typed manner where the type is stored in the DTYPE template
   *  parameter. NOTE: The BaseRecordingData object used for recording to the
   *  dataset is cached in the BaseIO object and is, hence, shared between the
   *  Data and the DataTyped, such that recording to either object
   *  will be reflected in the other.
   *
   *  @param data The Data object to convert
   *  @return A DataTyped object with the same path and IO object as the input
   */
  static std::shared_ptr<DataTyped<DTYPE>> fromData(
      const std::shared_ptr<Data>& data)
  {
    return DataTyped<DTYPE>::create(data->getPath(), data->getIO());
  }

  // Define the data fields to expose for lazy read access
  DEFINE_DATASET_FIELD(readData, recordData, DTYPE, "", The main data)

  using RegisteredType::getIO;
  using RegisteredType::getPath;
};
}  // namespace AQNWB::NWB

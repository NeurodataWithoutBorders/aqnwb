#pragma once

#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/ReadIO.hpp"
#include "nwb/hdmf/base/Data.hpp"
#include "nwb/hdmf/table/ColumnSpec.hpp"
#include "spec/hdmf_common.hpp"

namespace AQNWB::NWB
{

using CellValue = AQNWB::Types::CellValue;

/**
 * @brief An n-dimensional dataset representing a column of a DynamicTable.
 */
class VectorData : public Data
{
public:
  /**
   * @brief Specification for initializing a VectorData.
   *
   * To use a VectorData as a DynamicTable column, see ColumnSpec, e.g.,
   * `ColumnSpec<VectorData>::create("name", VectorData::Spec()...)`.
   */
  struct Spec : public Data::Spec
  {
    /// @brief Description of what these vectors represent. Required, except
    /// for a link, which uses the description of its target.
    DEFINE_SPEC_FIELD(Spec, std::string, description, withDescription, "")

    // Setters inherited from Data::Spec
    INHERIT_SPEC_SETTER(Spec, Data::Spec, data, withData)

    /**
     * @brief Validate the spec.
     * @return Status::Success if the data is set and the description is not
     * empty (or the data is a link), otherwise Status::Failure.
     */
    Status validate() const override;
  };

  /// @brief Deprecated name of the spec of a VectorData column.
  using DataSpec [[deprecated("use ColumnSpec<VectorData>")]] =
      ColumnSpec<VectorData>;

  REGISTER_SUBCLASS(VectorData, Data, AQNWB::SPEC::HDMF_COMMON::namespaceName)

protected:
  /**
   * @brief Constructor.
   *
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   */
  VectorData(const std::string& path, std::shared_ptr<IO::BaseIO> io);

public:
  /**
   * @brief Virtual destructor.
   */
  virtual ~VectorData() override {}

  /**
   * @brief Create a VectorData object with a reference dataset
   *
   * @param path The path of the container
   * @param io A shared pointer to the IO object
   * @param description The description of the VectorData
   * @param references The vector of references
   * @return A shared pointer to the created VectorData object, or nullptr if
   * creation failed
   */
  static std::shared_ptr<VectorData> createReferenceVectorData(
      const std::string& path,
      std::shared_ptr<IO::BaseIO> io,
      const std::string& description,
      const std::vector<std::string>& references);

  /**
   * @brief Create the spec of a VectorData column.
   *
   * @deprecated Use ColumnSpec<VectorData>::create instead.
   *
   * @param name The column name.
   * @param dataConfig Dataset configuration for the column.
   * @param description The column description attribute.
   * @return The spec of the column.
   */
  [[deprecated("use ColumnSpec<VectorData>::create")]]
  static std::shared_ptr<ColumnSpec<VectorData>> createDataSpec(
      const std::string& name,
      const IO::ArrayDataSetConfig& dataConfig,
      const std::string& description);

  /**
   * @brief Initialize the VectorData from a spec.
   *
   * Creates the dataset (or link) and the description attribute. Nothing is
   * written if the spec is invalid.
   *
   * @param spec The specification of the VectorData.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  /**
   *  @brief Initialize the dataset for the VectorData object
   *
   * @deprecated Use initialize(const Spec&) instead.
   *
   * @param dataConfig The configuration for the dataset
   * @param description The description of the VectorData
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  [[deprecated("use initialize(const VectorData::Spec&)")]]
  Status initialize(const IO::BaseArrayDataSetConfig& dataConfig,
                    const std::string& description);

  /**
   * @brief Appends a cell value (scalar or vector) to the dataset.
   *
   * @param cellValue The value to append.
   * @param elementsAppended Output parameter that will be set to the number of
   * elements appended.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  virtual Status appendData(const AQNWB::Types::CellValue& cellValue,
                            size_t& elementsAppended);

  /**
   * @brief Appends a buffer of values to the dataset.
   *
   * @param buffer The buffer of values to append.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  virtual Status appendBuffer(
      const IO::BaseDataType::BaseDataVectorVariant& buffer);

protected:
  /**
   * @brief Get the data type of the dataset for appending data.
   *
   * The data type is read from the file on first use and cached, since the
   * data type of a dataset cannot change. Reading it for every append (which
   * opens the dataset by its path) dominated the cost of appending rows to a
   * DynamicTable one at a time.
   */
  IO::BaseDataType getAppendDataType();

  /// Cached data type of the dataset (see getAppendDataType)
  std::optional<IO::BaseDataType> m_appendDataType;

public:
  DEFINE_ATTRIBUTE_FIELD(readDescription,
                         std::string,
                         "description",
                         Description of what these vectors represent)
};

/**
 * @brief A typed n-dimensional dataset representing a column of a DynamicTable.
 *
 * This typed variant of VectorData allows for the specification of the data
 * type at compile time, enabling type-safe access to the data. This is useful
 * for data read to simplify access when the type is known. While we can use the
 * typed version also for data write, in most case the base version of
 * VectorData is sufficient. NOTE: Only VectorData is registered with the
 * RegisteredType class registry. The VectorDataTyped class is not registered
 * since the DTYPE information is not available as part of the neurodata_type
 * attribute in the NWB file.
 *
 * @tparam DTYPE The data type of the data managed by VectorDataTyped
 */
template<typename DTYPE = std::any>
class VectorDataTyped : public VectorData
{
  friend class AQNWB::NWB::RegisteredType; /* base can call constructor */

protected:
  /**
   * @brief Constructor.
   *
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   */
  VectorDataTyped(const std::string& path, std::shared_ptr<IO::BaseIO> io)
      : VectorData(path, io)
  {
  }

  using VectorData::VectorData; /* inherit from immediate base */

public:
  /** \brief Factor method to create a VectorDataTyped object.
   *
   * This is required here since VectorDataTyped is a template class and
   * is not being registered with the RegisteredType class registry via
   * REGISTER_SUBCLASS.
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   * @return A shared pointer to the created NWBFile object, or nullptr if
   * creation failed.
   */
  static std::shared_ptr<VectorDataTyped> create(
      const std::string& path, std::shared_ptr<AQNWB::IO::BaseIO> io);

  /**
   * @brief Virtual destructor.
   */
  virtual ~VectorDataTyped() override {}

  /**
   *  \brief Create a VectorDataTyped object from a Data object
   *
   *  This function is useful when the type of the data is known and we want
   *  read data in a typed manner where the type is stored in the DTYPE template
   *  parameter. NOTE: The BaseRecordingData object used for recording to the
   *  dataset is cached in the BaseIO object and is, hence, shared between the
   *  VectorData and the VectorDataTyped, such that recording to either object
   *  will be reflected in the other.
   *
   *  @param data The Data object to convert
   *  @return A shared pointer for VectorDataTyped object with the same path and
   * IO object as the input
   */
  static std::shared_ptr<VectorDataTyped<DTYPE>> fromVectorData(
      const std::shared_ptr<VectorData>& data)
  {
    return VectorDataTyped<DTYPE>::create(data->getPath(), data->getIO());
  }

  using RegisteredType::getIO;
  using RegisteredType::getPath;

  // Define the data fields to expose for lazy read access
  DEFINE_DATASET_FIELD(readData, recordData, DTYPE, "", The main data)
};
}  // namespace AQNWB::NWB

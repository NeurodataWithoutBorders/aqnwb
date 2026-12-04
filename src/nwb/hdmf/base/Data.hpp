#pragma once

#include <any>
#include <memory>
#include <stdexcept>

#include "Types.hpp"
#include "io/BaseIO.hpp"
#include "nwb/RegisteredType.hpp"
#include "nwb/RegisteredTypeSpec.hpp"
#include "spec/hdmf_common.hpp"

namespace AQNWB::NWB
{

using CellValue = AQNWB::Types::CellValue;

/**
 * @brief An abstract data type for a dataset.
 * @tparam DTYPE The data type of the data managed by Data
 */
class Data : public RegisteredType
{
public:
  /**
   * @brief Non-templated base class for runtime Data configuration.
   *
   * DynamicTable needs to store a heterogeneous list of specs for different
   * Data subclasses (e.g., ElementIdentifiers, VectorData,
   * TimestampVectorData). This non-templated base provides a common storage
   * type while still allowing derived typed specs to implement concrete object
   * creation.
   *
   * DataSpecBase is also a RegisteredTypeSpec, i.e., it provides the
   * validate() hook of all specs.
   */
  struct DataSpecBase
      : public IO::ArrayDataSetConfig
      , public RegisteredTypeSpec
  {
    /**
     * @brief Construct the DataSpecBase.
     * @param datasetName The dataset name relative to the owning
     * table/container.
     * @param dataConfig Dataset configuration for the object to create.
     */
    DataSpecBase(const std::string& datasetName,
                 const IO::ArrayDataSetConfig& dataConfig)
        : IO::ArrayDataSetConfig(dataConfig)
        , name(datasetName)
        , m_dataConfig(cloneConfig(dataConfig))
    {
    }

    /**
     * @brief Get the dataset configuration of the object to create.
     *
     * The configuration is a copy of the configuration passed to the
     * constructor, including the settings of backend-specific subclasses
     * (e.g., the filters of an IO::HDF5ArrayDataSetConfig), which the
     * IO::ArrayDataSetConfig base of the spec does not store.
     *
     * @return The dataset configuration.
     */
    const IO::ArrayDataSetConfig& getDataConfig() const
    {
      return *m_dataConfig;
    }

    virtual ~DataSpecBase() override = default;

    /**
     * @brief Create the concrete Data object represented by this spec.
     * @param path Full path of the dataset to create.
     * @param io The IO object to associate with the created instance.
     * @return The created concrete Data object.
     */
    virtual std::shared_ptr<Data> create(
        const std::string& path, std::shared_ptr<IO::BaseIO> io) const = 0;

    /**
     * @brief Initialize the created concrete Data object from this spec.
     * @param data The object to initialize.
     * @return Status::Success if successful, otherwise Status::Failure.
     */
    virtual Status initialize(Data& data) const = 0;

    /// @brief Dataset name relative to the owning table/container.
    std::string name;

  private:
    /**
     * @brief Copy a dataset configuration without slicing it.
     * @param dataConfig The configuration to copy.
     * @return The copy.
     * @throws std::invalid_argument if the configuration cannot be copied,
     * i.e., its class does not override IO::BaseArrayDataSetConfig::clone. A
     * copy as IO::ArrayDataSetConfig would lose the settings of the class.
     */
    static std::shared_ptr<const IO::ArrayDataSetConfig> cloneConfig(
        const IO::ArrayDataSetConfig& dataConfig)
    {
      auto copy = std::dynamic_pointer_cast<const IO::ArrayDataSetConfig>(
          std::shared_ptr<const IO::BaseArrayDataSetConfig>(
              dataConfig.clone()));
      if (copy == nullptr) {
        throw std::invalid_argument(
            "Data::DataSpecBase: The dataset configuration cannot be copied, "
            "since its class does not override clone().");
      }
      return copy;
    }

    /// @brief Copy of the full dataset configuration (see getDataConfig).
    std::shared_ptr<const IO::ArrayDataSetConfig> m_dataConfig;
  };

  /**
   * @brief Typed runtime configuration for a concrete Data subclass.
   *
   * The template parameter DataT supplies the `create(path, io)` factory used
   * to instantiate the correct concrete subclass from the stored runtime spec.
   *
   * @tparam DataT Concrete subclass of Data represented by this spec.
   */
  template<typename DataT>
  struct DataSpec : public DataSpecBase
  {
    /**
     * @brief Construct the typed DataSpec.
     * @param datasetName The dataset name relative to the owning
     * table/container.
     * @param dataConfig Dataset configuration for the object to create.
     */
    DataSpec(const std::string& datasetName,
             const IO::ArrayDataSetConfig& dataConfig)
        : DataSpecBase(datasetName, dataConfig)
    {
    }

    /**
     * @brief Create the concrete Data object represented by this typed spec.
     * @param path Full path of the dataset to create.
     * @param io The IO object to associate with the created instance.
     * @return The created concrete Data object.
     */
    std::shared_ptr<Data> create(const std::string& path,
                                 std::shared_ptr<IO::BaseIO> io) const override
    {
      return DataT::create(path, io);
    }
  };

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
   *  @brief Initialize the dataset for the Data object
   *
   *  This function creates a dataset using the provided configuration
   *
   * @param dataConfig The configuration for the dataset
   * @return Status::Success if successful, otherwise Status::Failure.
   */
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

#pragma once

#include <iostream>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "Types.hpp"
#include "io/BaseIO.hpp"
#include "nwb/RegisteredTypeSpec.hpp"
#include "nwb/hdmf/base/Data.hpp"

namespace AQNWB::NWB
{

/**
 * @brief Non-templated base class of the specification of a DynamicTable
 * column.
 *
 * A DynamicTable creates its columns itself, from an ordered list of column
 * specs of different types (e.g., VectorData, VectorIndex, or
 * ElementIdentifiers). This base class is the common interface of these specs
 * that does not depend on the type of the column. See ColumnSpec for the typed
 * spec.
 */
class ColumnSpecBase : public RegisteredTypeSpec
{
public:
  /**
   * @brief Constructor.
   * @param columnName The name of the column, i.e., of the dataset relative to
   * the table.
   */
  explicit ColumnSpecBase(const std::string& columnName)
      : name(columnName)
  {
  }

  /**
   * @brief Virtual destructor.
   */
  virtual ~ColumnSpecBase() override = default;

  /**
   * @brief Create the object of the column (e.g., a VectorData) without
   * initializing it.
   * @param path Full path of the dataset to create.
   * @param io The IO object to associate with the created object.
   * @return The created object.
   */
  virtual std::shared_ptr<Data> createObject(
      const std::string& path, std::shared_ptr<IO::BaseIO> io) const = 0;

  /**
   * @brief Initialize the object of the column from the stored spec.
   * @param data The object created via createObject.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  virtual Status initializeObject(Data& data) const = 0;

  /**
   * @brief Get the dataset configuration of the column.
   * @return The dataset configuration, or nullptr if it is not set or is not
   * an IO::ArrayDataSetConfig (e.g., a link).
   */
  virtual const IO::ArrayDataSetConfig* getDataConfig() const = 0;

  /**
   * @brief Get the paths of the objects that the column references (e.g.,
   * the target of a VectorIndex), see Data::Spec::getReferencedPaths.
   * @return The referenced paths.
   */
  virtual std::vector<std::string> getReferencedPaths() const = 0;

  /**
   * @brief Get the spec of the column object as a Data::Spec.
   *
   * Used by DynamicTable, e.g., to check that a column referenced by another
   * column is a VectorData, and to check the referenced objects in the file
   * (see Data::Spec::validateReferencedObjects).
   *
   * @return The spec of the column object.
   */
  virtual const Data::Spec& getBaseSpec() const = 0;

  /// @brief The name of the column, i.e., of the dataset relative to the table.
  std::string name;
};

/// @brief Shared pointer to the spec of a DynamicTable column.
using ColumnSpecPtr = std::shared_ptr<ColumnSpecBase>;

/**
 * @brief Specification of a DynamicTable column of type DataT.
 *
 * Holds the name of the column and the spec of its type (`DataT::Spec`). The
 * table creates the column object via DataT::create and initializes it via
 * `DataT::initialize(const DataT::Spec&)`, i.e., the column is checked and
 * written by its type.
 *
 * \snippet examples/test_RegisteredTypeSpec_example.cpp example_column_vd
 *
 * @tparam DataT The class of the column (e.g., VectorData), not the type of
 * its values.
 */
template<typename DataT>
class ColumnSpec : public ColumnSpecBase
{
public:
  /// @brief The spec of the type of the column.
  using SpecType = typename DataT::Spec;

  /**
   * @brief Constructor.
   * @param columnName The name of the column.
   * @param spec The spec of the column object.
   */
  ColumnSpec(const std::string& columnName, SpecType spec)
      : ColumnSpecBase(columnName)
      , m_spec(std::move(spec))
  {
  }

  /**
   * @brief Deleted constructor for the spec of a subclass of DataT.
   *
   * Prevents that, e.g., a VectorIndex::Spec passed to ColumnSpec<VectorData>
   * is silently cut down to a VectorData::Spec, which would drop its fields
   * (e.g., the targetPath) and create a column of the wrong type. Use the
   * ColumnSpec of the class of the spec instead (e.g., ColumnSpec<VectorIndex>
   * for a VectorIndex::Spec).
   */
  template<typename S,
           typename =
               std::enable_if_t<std::is_base_of_v<SpecType, std::decay_t<S>>
                                && !std::is_same_v<SpecType, std::decay_t<S>>>>
  ColumnSpec(const std::string& columnName, S&& spec) = delete;

  /**
   * @brief Constructor with the arguments of the deprecated `DataT::DataSpec`
   * constructors (e.g., `VectorData::DataSpec(name, config, description)`).
   *
   * @deprecated Use ColumnSpec<DataT>::create(name, DataT::Spec()...) instead.
   * Forwards the arguments to the deprecated `DataT::createDataSpec`, so it is
   * available for the types that had a `DataSpec` before.
   *
   * @param columnName The name of the column.
   * @param dataConfig The configuration of the dataset.
   * @param args The remaining arguments of `DataT::createDataSpec` (e.g., the
   * description).
   */
  template<typename... Args>
  [[deprecated("use ColumnSpec<DataT>::create(name, DataT::Spec()...)")]]
  ColumnSpec(const std::string& columnName,
             const IO::ArrayDataSetConfig& dataConfig,
             Args&&... args)
      : ColumnSpecBase(columnName)
      , m_spec(createDeprecatedSpec(
            columnName, dataConfig, std::forward<Args>(args)...))
  {
  }

  /**
   * @brief Create the spec of a column.
   * @param columnName The name of the column.
   * @param spec The spec of the column object.
   * @return The spec of the column.
   */
  static std::shared_ptr<ColumnSpec> create(const std::string& columnName,
                                            SpecType spec)
  {
    return std::make_shared<ColumnSpec>(columnName, std::move(spec));
  }

  /**
   * @brief Deleted create for the spec of a subclass of DataT. See the
   * deleted constructor: use the ColumnSpec of the class of the spec instead.
   */
  template<typename S,
           typename =
               std::enable_if_t<std::is_base_of_v<SpecType, std::decay_t<S>>
                                && !std::is_same_v<SpecType, std::decay_t<S>>>>
  static std::shared_ptr<ColumnSpec> create(const std::string& columnName,
                                            S&& spec) = delete;

  /**
   * @brief Get the spec of the column object.
   * @return The spec of the column object.
   */
  const SpecType& getSpec() const { return m_spec; }

  /**
   * @brief Validate the spec of the column.
   *
   * Checks that the name is set, that the spec of the column object is valid,
   * and that the dataset configuration is an IO::ArrayDataSetConfig, since
   * columns cannot be links.
   *
   * @return Status::Success if the spec is valid, otherwise Status::Failure.
   */
  Status validate() const override
  {
    Status status = m_spec.validate();
    if (name.empty()) {
      std::cerr << "ColumnSpec::validate: The column name must not be empty."
                << std::endl;
      status = Status::Failure;
    }
    if (m_spec.data != nullptr && getDataConfig() == nullptr) {
      std::cerr << "ColumnSpec::validate: The data of column '" << name
                << "' must be an ArrayDataSetConfig." << std::endl;
      status = Status::Failure;
    }
    return status;
  }

  /**
   * @brief Create the object of the column via DataT::create.
   * @param path Full path of the dataset to create.
   * @param io The IO object to associate with the created object.
   * @return The created object.
   */
  std::shared_ptr<Data> createObject(
      const std::string& path, std::shared_ptr<IO::BaseIO> io) const override
  {
    return DataT::create(path, io);
  }

  /**
   * @brief Initialize the object of the column via DataT::initialize.
   * @param data The object created via createObject.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initializeObject(Data& data) const override
  {
    auto* typedData = dynamic_cast<DataT*>(&data);
    if (typedData == nullptr) {
      std::cerr << "ColumnSpec::initializeObject: The object of column '"
                << name << "' has the wrong type." << std::endl;
      return Status::Failure;
    }
    return typedData->initialize(m_spec);
  }

  /**
   * @brief Get the dataset configuration of the column.
   * @return The dataset configuration, or nullptr if it is not set or is not
   * an IO::ArrayDataSetConfig (e.g., a link).
   */
  const IO::ArrayDataSetConfig* getDataConfig() const override
  {
    return dynamic_cast<const IO::ArrayDataSetConfig*>(m_spec.data.get());
  }

  /**
   * @brief Get the paths of the objects that the column references.
   * @return The referenced paths of the spec of the column object.
   */
  std::vector<std::string> getReferencedPaths() const override
  {
    return m_spec.getReferencedPaths();
  }

  /**
   * @brief Get the spec of the column object as a Data::Spec.
   * @return The spec of the column object.
   */
  const Data::Spec& getBaseSpec() const override { return m_spec; }

private:
  /**
   * @brief Build the spec from the arguments of a deprecated `DataSpec`
   * constructor via the deprecated `DataT::createDataSpec`.
   */
  template<typename... Args>
  static SpecType createDeprecatedSpec(const std::string& columnName,
                                       const IO::ArrayDataSetConfig& dataConfig,
                                       Args&&... args)
  {
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)
#endif
    return DataT::createDataSpec(
               columnName, dataConfig, std::forward<Args>(args)...)
        ->getSpec();
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif
  }

  /// @brief The spec of the column object.
  SpecType m_spec;
};

}  // namespace AQNWB::NWB

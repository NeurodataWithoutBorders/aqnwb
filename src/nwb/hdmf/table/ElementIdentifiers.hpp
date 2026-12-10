#pragma once

#include "nwb/hdmf/base/Data.hpp"
#include "nwb/hdmf/table/ColumnSpec.hpp"
#include "spec/hdmf_common.hpp"

namespace AQNWB::NWB
{
/**
 * @brief A list of unique identifiers for values within a dataset, e.g. rows of
 * a DynamicTable.
 */
class ElementIdentifiers : public Data
{
public:
  /**
   * @brief Specification for initializing an ElementIdentifiers.
   *
   * ElementIdentifiers has no fields beyond the data of Data::Spec.
   */
  using Spec = Data::Spec;

  /// @brief Deprecated name of the spec of an ElementIdentifiers column.
  using DataSpec [[deprecated("use ColumnSpec<ElementIdentifiers>")]] =
      ColumnSpec<ElementIdentifiers>;

  // Register ElementIdentifiers class as a registered type
  REGISTER_SUBCLASS(ElementIdentifiers,
                    Data,
                    AQNWB::SPEC::HDMF_COMMON::namespaceName)

protected:
  /**
   * @brief Constructor.
   *
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   */
  ElementIdentifiers(const std::string& path, std::shared_ptr<IO::BaseIO> io);

public:
  /**
   * @brief Virtual destructor.
   */
  virtual ~ElementIdentifiers() override {}

  using RegisteredType::m_io;
  using RegisteredType::m_path;

  /**
   * @brief Create the spec of an ElementIdentifiers column.
   *
   * @deprecated Use ColumnSpec<ElementIdentifiers>::create instead.
   *
   * @param name The column name.
   * @param dataConfig Dataset configuration for the column.
   * @return The spec of the column.
   */
  [[deprecated("use ColumnSpec<ElementIdentifiers>::create")]]
  static std::shared_ptr<ColumnSpec<ElementIdentifiers>> createDataSpec(
      const std::string& name, const IO::ArrayDataSetConfig& dataConfig)
  {
    return ColumnSpec<ElementIdentifiers>::create(name,
                                                  Spec().withData(dataConfig));
  }

  // initialize(const Spec&) and the deprecated positional method of Data
  using Data::initialize;

  DEFINE_DATASET_FIELD(readData, recordData, int, "", The main data)
};
}  // namespace AQNWB::NWB

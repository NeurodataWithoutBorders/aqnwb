#pragma once

// Common STL includes
#include <any>
#include <memory>
#include <optional>
#include <string>
#include <vector>
// Base AqNWB includes for IO and RegisteredType
#include "io/BaseIO.hpp"
#include "io/ReadIO.hpp"
#include "nwb/RegisteredType.hpp"
// Include for parent type
#include "nwb/hdmf/base/Data.hpp"
// Include for the namespace schema header
#include "spec/core.hpp"

namespace AQNWB::NWB
{

/**
 * @brief An abstract data type for a dataset.
 */
class NWBData : public AQNWB::NWB::Data
{
public:
  // Register the NWBData as a subclass of Data
  REGISTER_SUBCLASS(NWBData, Data, AQNWB::SPEC::CORE::namespaceName)

  /**
   * @brief Specification for initializing an NWBData.
   *
   * NWBData has no fields beyond the data of Data::Spec.
   */
  using Spec = Data::Spec;

  // initialize(const Spec&) and the deprecated positional method of Data
  using Data::initialize;

protected:
  /**
   * @brief Constructor
   * @param path Path to the object in the file
   * @param io IO object for reading/writing
   */
  NWBData(const std::string& path, std::shared_ptr<AQNWB::IO::BaseIO> io);
};

/**
 * @brief A typed data container for a dataset.
 *
 * This typed variant of NWBData allows for the specification of the data type
 * at compile time, enabling type-safe access to the data. This is useful for
 * data read to simplify access when the type is known. While we can use
 * the typed version also for data write, in most case the base version
 * of NWBData is sufficient. NOTE: Only NWBData is registered with the
 * RegisteredType class registry. The NWBDataTyped class is not registered
 * since the DTYPE information is not available as part of the neurodata_type
 * attribute in the NWB file.
 *
 * @tparam DTYPE The data type of the data managed by DataTyped
 */
template<typename DTYPE = std::any>
class NWBDataTyped : public NWBData
{
public:
  /**
   * @brief Constructor.
   *
   * @param path The path of the container.
   * @param io A shared pointer to the IO object.
   */
  NWBDataTyped(const std::string& path, std::shared_ptr<IO::BaseIO> io)
      : NWBData(path, io)
  {
  }

  /**
   *  \brief Create a NWBDataTyped object from a Data object
   *
   *  This function is useful when the type of the data is known and we want
   *  read data in a typed manner where the type is stored in the DTYPE template
   *  parameter. NOTE: The original Data object retains ownership of the
   *  Data.m_dataset recording dataset object if it was initialized, i.e.,
   *  the returned NWBDataTyped object will have a nullptr m_dataset.
   *
   *  @param data The Data object to convert
   *  @return A NWBDataTyped object with the same path and IO object as the
   * input
   */
  static std::shared_ptr<NWBDataTyped<DTYPE>> fromNWBData(const Data& data)
  {
    return std::make_shared<NWBDataTyped<DTYPE>>(data.getPath(), data.getIO());
  }

  // Define the data fields to expose for lazy read access
  DEFINE_DATASET_FIELD(readData, recordData, DTYPE, "", The main data)

  using RegisteredType::m_io;
  using RegisteredType::m_path;
};

}  // namespace AQNWB::NWB

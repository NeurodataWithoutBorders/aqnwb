#include "nwb/hdmf/table/DynamicTableRegion.hpp"

#include "Utils.hpp"

using namespace AQNWB::NWB;

// DynamicTableRegion
// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(DynamicTableRegion)

/** Constructor */
DynamicTableRegion::DynamicTableRegion(const std::string& path,
                                       std::shared_ptr<IO::BaseIO> io)
    : VectorData(path, io)
{
}

/** Destructor */
DynamicTableRegion::~DynamicTableRegion() {}

namespace
{
/// Check that the data of a DynamicTableRegion is a 1D array of integers.
bool isValidRegionConfig(const AQNWB::IO::BaseDataType& dataType,
                         const SizeArray& shape)
{
  using Type = AQNWB::IO::BaseDataType::Type;
  const bool isInteger = dataType.type == Type::T_I8
      || dataType.type == Type::T_I16 || dataType.type == Type::T_I32
      || dataType.type == Type::T_I64 || dataType.type == Type::T_U8
      || dataType.type == Type::T_U16 || dataType.type == Type::T_U32
      || dataType.type == Type::T_U64;
  return isInteger && shape.size() == 1;
}
}  // namespace

Status DynamicTableRegion::Spec::validate() const
{
  Status status = VectorData::Spec::validate();
  if (tablePath.empty()) {
    std::cerr << "DynamicTableRegion::Spec::validate: tablePath must be set."
              << std::endl;
    status = Status::Failure;
  }
  // The type of linked data is checked by initialize
  const auto* arrayConfig =
      dynamic_cast<const IO::ArrayDataSetConfig*>(data.get());
  if (arrayConfig != nullptr
      && !isValidRegionConfig(arrayConfig->getType(), arrayConfig->getShape()))
  {
    std::cerr << "DynamicTableRegion::Spec::validate: The data must be a 1D "
                 "array of integers."
              << std::endl;
    status = Status::Failure;
  }
  return status;
}

Status DynamicTableRegion::initialize(const Spec& spec)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "DynamicTableRegion::initialize: IO object is not valid."
              << std::endl;
    return Status::Failure;
  }

  // Check the data (also of linked data) and the table before anything is
  // written
  if (spec.data != nullptr) {
    SizeArray shape, chunking;
    IO::BaseDataType dataType;
    if (spec.data->getProperties(ioPtr.get(), shape, chunking, dataType)
        != Status::Success)
    {
      std::cerr << "DynamicTableRegion::initialize: Could not retrieve the "
                   "dataset properties."
                << std::endl;
      return Status::Failure;
    }
    if (!isValidRegionConfig(dataType, shape)) {
      std::cerr << "DynamicTableRegion::initialize: The data must be a 1D "
                   "array of integers."
                << std::endl;
      return Status::Failure;
    }
  }
  if (!spec.tablePath.empty() && !ioPtr->objectExists(spec.tablePath)) {
    std::cerr << "DynamicTableRegion::initialize: The table " << spec.tablePath
              << " does not exist." << std::endl;
    return Status::Failure;
  }

  // Validates the spec and creates the dataset and the description
  Status status = VectorData::initialize(spec);
  if (status != Status::Success) {
    return Status::Failure;
  }
  return ioPtr->createReferenceAttribute(spec.tablePath, m_path, "table");
}

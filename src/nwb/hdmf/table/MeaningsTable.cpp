#include "MeaningsTable.hpp"

#include "Utils.hpp"
// Includes for referenced types
#include "nwb/hdmf/table/VectorData.hpp"

using namespace AQNWB::NWB;
using namespace AQNWB::IO;

// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(MeaningsTable)

// Constructor
MeaningsTable::MeaningsTable(const std::string& path,
                             std::shared_ptr<AQNWB::IO::BaseIO> io)
    : DynamicTable(path, io)
{
}

Status MeaningsTable::validateColumnSpecs(
    const std::vector<ColumnSpecPtr>& columnSpecs) const
{
  Status status = DynamicTable::validateColumnSpecs(columnSpecs);
  if (status != Status::Success) {
    return status;
  }

  status = checkRequiredColumnSpec<VectorData>("value", columnSpecs);
  if (status != Status::Success) {
    return status;
  }

  return checkRequiredColumnSpec<VectorData>(
      "meaning", columnSpecs, IO::BaseDataType(IO::BaseDataType::V_STR));
}

std::vector<DynamicTable::ColumnSpecPtr>
MeaningsTable::createDefaultColumnSpecs(
    const AQNWB::IO::BaseDataType& valueDataType, const SizeType rowChunkSize)
{
  std::vector<ColumnSpecPtr> specs =
      DynamicTable::createDefaultColumnSpecs(rowChunkSize);

  IO::ArrayDataSetConfig valueConfig(
      valueDataType, SizeArray {0}, SizeArray {rowChunkSize});
  specs.push_back(ColumnSpec<VectorData>::create(
      "value",
      VectorData::Spec()
          .withData(valueConfig)
          .withDescription(
              "The value of a row in the referenced VectorData object.")));

  IO::ArrayDataSetConfig meaningConfig(
      IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {rowChunkSize});
  specs.push_back(ColumnSpec<VectorData>::create(
      "meaning",
      VectorData::Spec()
          .withData(meaningConfig)
          .withDescription("The meaning of the value in the referenced "
                           "VectorData object.")));

  return specs;
}

// Initialize the object
Status MeaningsTable::initialize(const VectorData& targetVectorData,
                                 const AQNWB::IO::BaseDataType& valueDataType,
                                 const std::string& description,
                                 const std::vector<ColumnSpecPtr>& columnSpecs)
{
  Status initStatus = Status::Success;

  // Retrieve the IO object
  auto ioPtr = getIO();
  if (ioPtr == nullptr) {
    std::cerr << "IO object has been deleted. Can't initialize MeaningsTable: "
              << m_path << std::endl;
    return Status::Failure;
  }

  std::vector<ColumnSpecPtr> specsToUse = columnSpecs;
  if (specsToUse.empty()) {
    specsToUse = createDefaultColumnSpecs(valueDataType);
  }

  // Call parent initialize method. This initializes the DynamicTable and
  // creates the description attribute.
  Status parentInitStatus = DynamicTable::initialize(description, specsToUse);
  initStatus = initStatus && parentInitStatus;

  // Set the target VectorData reference as an attribute
  Status targetStatus = ioPtr->createReferenceAttribute(
      targetVectorData.getPath(), m_path, "target");

  // Update the overall status and return the final status
  initStatus = initStatus && targetStatus;
  return initStatus;
}

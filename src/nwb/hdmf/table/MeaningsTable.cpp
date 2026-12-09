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
    const std::vector<ColumnSpecPtr>& columnSpecs, bool isSubset) const
{
  // shape [null] in the schema, i.e., a 1D column
  const std::vector<Types::SchemaShape> vectorShape = {{std::nullopt}};
  Status status = DynamicTable::validateColumnSpecs(columnSpecs, isSubset);
  if (status != Status::Success) {
    return status;
  }

  status = checkColumnSpec<VectorData>(
      "value", columnSpecs, {}, vectorShape, !isSubset);
  if (status != Status::Success) {
    return status;
  }

  return checkColumnSpec<VectorData>("meaning",
                                     columnSpecs,
                                     {IO::BaseDataType::V_STR},
                                     vectorShape,
                                     !isSubset);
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

std::vector<DynamicTable::ColumnSpecPtr> MeaningsTable::createDefaultDataSpecs(
    const AQNWB::IO::BaseDataType& valueDataType, const SizeType rowChunkSize)
{
  return createDefaultColumnSpecs(valueDataType, rowChunkSize);
}

Status MeaningsTable::Spec::validate() const
{
  Status status = DynamicTable::Spec::validate();
  if (targetPath.empty()) {
    std::cerr << "MeaningsTable::Spec::validate: The targetPath must be set."
              << std::endl;
    status = Status::Failure;
  }
  if (columns.empty() && !valueType.has_value()) {
    std::cerr << "MeaningsTable::Spec::validate: The valueType must be set "
                 "to create the default columns."
              << std::endl;
    status = Status::Failure;
  }
  // A valueType given together with the columns must match the value column
  if (!columns.empty() && valueType.has_value()) {
    for (const auto& column : columns) {
      if (column == nullptr || column->name != "value") {
        continue;
      }
      const IO::ArrayDataSetConfig* valueConfig = column->getDataConfig();
      if (valueConfig != nullptr
          && !(valueConfig->getType() == valueType.value()))
      {
        std::cerr << "MeaningsTable::Spec::validate: The valueType does not "
                     "match the data type of the value column."
                  << std::endl;
        status = Status::Failure;
      }
    }
  }
  return status;
}

// Initialize the object
Status MeaningsTable::initialize(const VectorData& targetVectorData,
                                 const AQNWB::IO::BaseDataType& valueDataType,
                                 const std::string& description,
                                 const std::vector<ColumnSpecPtr>& columnSpecs)
{
  return initialize(Spec()
                        .withTargetPath(targetVectorData.getPath())
                        .withValueType(valueDataType)
                        .withDescription(description)
                        .withColumns(columnSpecs));
}

Status MeaningsTable::initialize(const Spec& spec)
{
  // Retrieve the IO object
  auto ioPtr = getIO();
  if (ioPtr == nullptr) {
    std::cerr << "IO object has been deleted. Can't initialize MeaningsTable: "
              << m_path << std::endl;
    return Status::Failure;
  }

  // Check the spec before the default columns are created from it
  if (spec.validate() != Status::Success) {
    std::cerr << "MeaningsTable::initialize: Invalid spec for " << m_path
              << std::endl;
    return Status::Failure;
  }

  // The target must be an existing VectorData (the column described by this
  // table). Checked before anything is written.
  if (ioPtr->getStorageObjectType(spec.targetPath)
          != AQNWB::Types::StorageObjectType::Dataset
      || std::dynamic_pointer_cast<VectorData>(
             RegisteredType::create(spec.targetPath, ioPtr))
          == nullptr)
  {
    std::cerr << "MeaningsTable::initialize: The target " << spec.targetPath
              << " of " << m_path << " must be an existing VectorData."
              << std::endl;
    return Status::Failure;
  }

  Spec tableSpec = spec;
  if (tableSpec.columns.empty()) {
    tableSpec.columns = createDefaultColumnSpecs(tableSpec.valueType.value());
  }

  // Check the column specs and create the table, its columns, and the
  // description attribute
  if (DynamicTable::initialize(tableSpec) != Status::Success) {
    return Status::Failure;
  }

  // Set the target VectorData reference as an attribute
  return ioPtr->createReferenceAttribute(
      tableSpec.targetPath, m_path, "target");
}

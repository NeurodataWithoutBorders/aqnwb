#include "nwb/file/ElectrodesTable.hpp"

#include "Channel.hpp"
#include "Utils.hpp"

using namespace AQNWB::NWB;

// ElectrodesTable
// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(ElectrodesTable)

/** Constructor */
ElectrodesTable::ElectrodesTable(std::shared_ptr<IO::BaseIO> io)
    : DynamicTable(electrodesTablePath,  // use the electrodesTablePath
                   io)
{
}

ElectrodesTable::ElectrodesTable(const std::string& path,
                                 std::shared_ptr<IO::BaseIO> io)
    : DynamicTable(electrodesTablePath, io)
{
  if (path != this->electrodesTablePath) {
    std::cerr << "WARNING: ElectrodesTable object is required to appear at "
              << this->electrodesTablePath << ". Ignoring provided path."
              << std::endl;
  }
}

/** Destructor */
ElectrodesTable::~ElectrodesTable() {}

std::vector<DynamicTable::ColumnSpecPtr>
ElectrodesTable::createDefaultColumnSpecs(const SizeType rowChunkSize)
{
  std::vector<ColumnSpecPtr> specs =
      DynamicTable::createDefaultColumnSpecs(rowChunkSize);

  IO::ArrayDataSetConfig locationConfig(
      IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {rowChunkSize});
  specs.push_back(ColumnSpec<VectorData>::create(
      "location",
      VectorData::Spec()
          .withData(locationConfig)
          .withDescription(
              "the location of channel within the subject e.g. brain region")));

  IO::ArrayDataSetConfig groupNameConfig(
      IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {rowChunkSize});
  specs.push_back(ColumnSpec<VectorData>::create(
      "group_name",
      VectorData::Spec()
          .withData(groupNameConfig)
          .withDescription(
              "the name of the ElectrodeGroup this electrode is a part of")));

  // Note: "group" is a reference column, which is currently added dynamically
  // in finalize() We don't add it to the specs here because reference columns
  // are not yet supported in column specs. Also, reference columns can
  // currently not be configured with chunking to support resize/append.
  // TODO: Add support for reference columns in column specs and configure them
  // here.
  // TODO: Add support for creating reference columns with chunking to support
  // resize/append.

  return specs;
}

std::vector<DynamicTable::ColumnSpecPtr>
ElectrodesTable::createDefaultDataSpecs(const SizeType rowChunkSize)
{
  return createDefaultColumnSpecs(rowChunkSize);
}

Status ElectrodesTable::validateColumnSpecs(
    const std::vector<ColumnSpecPtr>& columnSpecs, bool isSubset) const
{
  // shape [null] in the schema, i.e., a 1D column
  const std::vector<Types::SchemaShape> vectorShape = {{std::nullopt}};
  Status status = DynamicTable::validateColumnSpecs(columnSpecs, isSubset);
  if (status != Status::Success) {
    return status;
  }

  status = checkColumnSpec<VectorData>("location",
                                       columnSpecs,
                                       {IO::BaseDataType::V_STR},
                                       vectorShape,
                                       !isSubset)
      && checkColumnSpec<VectorData>("group_name",
                                     columnSpecs,
                                     {IO::BaseDataType::V_STR},
                                     vectorShape,
                                     !isSubset);
  if (status != Status::Success) {
    return status;
  }

  // The optional columns are checked only if they exist. The `group` column
  // is added by the table itself (see finalize).
  // dtype `float32` in the schema: allow float32 and float64
  const std::vector<IO::BaseDataType> floatDataTypes = {IO::BaseDataType::F32,
                                                        IO::BaseDataType::F64};
  for (const std::string name :
       {"x", "y", "z", "imp", "rel_x", "rel_y", "rel_z"})
  {
    status = status
        && checkColumnSpec<VectorData>(
                 name, columnSpecs, floatDataTypes, vectorShape, false);
  }
  return status
      && checkColumnSpec<VectorData>("filtering",
                                     columnSpecs,
                                     {IO::BaseDataType::V_STR},
                                     vectorShape,
                                     false)
      && checkColumnSpec<VectorData>("reference",
                                     columnSpecs,
                                     {IO::BaseDataType::V_STR},
                                     vectorShape,
                                     false);
}

/** Initialization function*/
Status ElectrodesTable::initialize(
    const std::string& description,
    const std::vector<ColumnSpecPtr>& columnSpecs)
{
  return initialize(
      Spec().withDescription(description).withColumns(columnSpecs));
}

Status ElectrodesTable::initialize(const Spec& spec)
{
  Spec tableSpec = spec;
  if (tableSpec.columns.empty()) {
    tableSpec.columns = createDefaultColumnSpecs();
  }

  // create group. This configures the "location" and "group_name" columns
  // (among others) via the column specs, creating and registering the
  // corresponding VectorData recording objects exactly once.
  return DynamicTable::initialize(tableSpec);
}

void ElectrodesTable::addElectrodes(const std::vector<Channel>& channelsInput)
{
  // create datasets
  for (const auto& ch : channelsInput) {
    m_groupReferences.push_back(
        AQNWB::mergePaths(m_groupPathBase, ch.getGroupName()));
    m_groupNames.push_back(ch.getGroupName());
    m_electrodeNumbers.push_back(static_cast<int>(ch.getGlobalIndex()));
    m_locationNames.push_back("unknown");
  }
}

Status ElectrodesTable::finalize()
{
  Status status = Status::Success;
  // Check if new values have been added for the columns and update them
  // Updated electrode numbers
  if (m_electrodeNumbers.size() > 0) {
    Status rowIdStatus = setRowIDs(m_electrodeNumbers);
    m_electrodeNumbers.clear();  // clear after writing
    status = status && rowIdStatus;
  }
  // Add the location names
  if (m_locationNames.size() > 0) {
    auto locationColumn = getConfiguredColumn("location");
    if (!locationColumn) {
      std::cerr << "ElectrodesTable::finalize failed to get location column."
                << std::endl;
      status = Status::Failure;
    } else {
      // Write all strings in a single block
      auto dataset = locationColumn->recordData();
      Status writeStatus =
          dataset->writeDataBlock(SizeArray {m_locationNames.size()},
                                  SizeArray {0},
                                  IO::BaseDataType::V_STR,
                                  m_locationNames);

      m_locationNames.clear();  // clear after writing
      status = status && writeStatus;
    }
  }
  // Add the group names
  if (m_groupNames.size() > 0) {
    auto groupNameColumn = getConfiguredColumn("group_name");
    if (!groupNameColumn) {
      std::cerr << "ElectrodesTable::finalize failed to get group_name column."
                << std::endl;
      status = Status::Failure;
    } else {
      // Write all strings in a single block
      auto dataset = groupNameColumn->recordData();
      Status writeStatus =
          dataset->writeDataBlock(SizeArray {m_groupNames.size()},
                                  SizeArray {0},
                                  IO::BaseDataType::V_STR,
                                  m_groupNames);
      m_groupNames.clear();  // clear after writing
      status = status && writeStatus;
    }
  }
  // Add the group references
  if (m_groupReferences.size() > 0) {
    // create the references to the ElectrodeGroup objects
    Status groupColStatus = addReferenceColumn(
        "group",
        "a reference to the ElectrodeGroup this electrode is a part of",
        m_groupReferences);
    status = status && groupColStatus;
    m_groupReferences.clear();  // clear after writing
  }
  // finalize the parent class
  // This must be done after all columns have been added
  Status dtStatus = DynamicTable::finalize();
  status = status && dtStatus;

  return status;
}

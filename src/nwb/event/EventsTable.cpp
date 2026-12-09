#include "nwb/event/EventsTable.hpp"

#include "Utils.hpp"
#include "nwb/NWBFile.hpp"
// Includes for referenced types
#include "nwb/hdmf/table/ElementIdentifiers.hpp"
#include "nwb/hdmf/table/MeaningsTable.hpp"
#include "nwb/hdmf/table/VectorData.hpp"

using namespace AQNWB::NWB;
using namespace AQNWB::IO;

// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(EventsTable)

// Constructor
EventsTable::EventsTable(const std::string& path,
                         std::shared_ptr<AQNWB::IO::BaseIO> io)
    : DynamicTable(path, io)
{
}

Status EventsTable::validateColumnSpecs(
    const std::vector<ColumnSpecPtr>& columnSpecs, bool isSubset) const
{
  Status status = DynamicTable::validateColumnSpecs(columnSpecs, isSubset);
  if (status != Status::Success) {
    return status;
  }

  // dtype `float` in the schema: allow float32 and float64
  const std::vector<IO::BaseDataType> floatDataTypes = {IO::BaseDataType::F32,
                                                        IO::BaseDataType::F64};
  // The optional columns are checked only if they exist
  return checkColumnSpec<TimestampVectorData>("timestamp",
                                              columnSpecs,
                                              floatDataTypes,
                                              Types::VECTOR_SHAPE,
                                              !isSubset)
      && checkColumnSpec<DurationVectorData>("duration",
                                             columnSpecs,
                                             floatDataTypes,
                                             Types::VECTOR_SHAPE,
                                             false)
      && checkColumnSpec<VectorData>("annotation",
                                     columnSpecs,
                                     {IO::BaseDataType::V_STR},
                                     Types::VECTOR_SHAPE,
                                     false);
}

std::vector<DynamicTable::ColumnSpecPtr> EventsTable::createDefaultColumnSpecs(
    std::optional<float> timestampResolution,
    bool createDurationColumn,
    std::optional<float> durationResolution,
    const bool createAnnotationColumn,
    const SizeType rowChunkSize)
{
  std::vector<ColumnSpecPtr> specs =
      DynamicTable::createDefaultColumnSpecs(rowChunkSize);

  IO::ArrayDataSetConfig timestampConfig(
      IO::BaseDataType::F32, SizeArray {0}, SizeArray {rowChunkSize});
  specs.push_back(ColumnSpec<TimestampVectorData>::create(
      "timestamp",
      TimestampVectorData::Spec()
          .withData(timestampConfig)
          .withDescription(
              "Column containing the time that each event occurred "
              "- in seconds - from the session start time.")
          .withResolution(timestampResolution)));

  if (createDurationColumn) {
    IO::ArrayDataSetConfig durationConfig(
        IO::BaseDataType::F32, SizeArray {0}, SizeArray {rowChunkSize});
    specs.push_back(ColumnSpec<DurationVectorData>::create(
        "duration",
        DurationVectorData::Spec()
            .withData(durationConfig)
            .withDescription("Optional column containing the duration of each "
                             "event - in seconds. A "
                             "value of NaN can be used for events without a "
                             "duration or with a "
                             "duration that is not yet specified.")
            .withResolution(durationResolution)));
  }

  if (createAnnotationColumn) {
    IO::ArrayDataSetConfig annotationConfig(
        IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {rowChunkSize});
    specs.push_back(ColumnSpec<VectorData>::create(
        "annotation",
        VectorData::Spec()
            .withData(annotationConfig)
            .withDescription(
                "Column containing user annotations about events.")));
  }

  return specs;
}

std::vector<DynamicTable::ColumnSpecPtr> EventsTable::createDefaultDataSpecs(
    std::optional<float> timestampResolution,
    bool createDurationColumn,
    std::optional<float> durationResolution,
    const bool createAnnotationColumn,
    const SizeType rowChunkSize)
{
  return createDefaultColumnSpecs(timestampResolution,
                                  createDurationColumn,
                                  durationResolution,
                                  createAnnotationColumn,
                                  rowChunkSize);
}

// Initialize the object
Status EventsTable::initialize(
    const std::string& description,
    const std::optional<std::string>& sourceDescription,
    const std::vector<ColumnSpecPtr>& columnSpecs)
{
  return initialize(Spec()
                        .withDescription(description)
                        .withSourceDescription(sourceDescription)
                        .withColumns(columnSpecs));
}

Status EventsTable::initialize(const Spec& spec)
{
  // Retrieve the IO object
  auto ioPtr = getIO();
  if (ioPtr == nullptr) {
    std::cerr << "IO object has been deleted. Can't initialize EventsTable: "
              << m_path << std::endl;
    return Status::Failure;
  }

  Spec tableSpec = spec;
  if (tableSpec.columns.empty()) {
    tableSpec.columns = createDefaultColumnSpecs();
  }

  // Check the spec and the column specs before anything is written.
  // DynamicTable::initialize checks them again, but only after the events
  // group has been created below.
  if (tableSpec.validate() != Status::Success
      || validateColumnSpecs(tableSpec.columns) != Status::Success)
  {
    std::cerr << "EventsTable::initialize: Invalid spec for " << m_path
              << std::endl;
    return Status::Failure;
  }

  // Ensure the events group exists if this table is being created in the events
  // group
  if (AQNWB::isPathOrDescendant(m_path, NWBFile::EVENTS_PATH)) {
    Status requireStatus = NWBFile::requireEventsGroup(ioPtr);
    if (requireStatus != Status::Success) {
      std::cerr << "Failed to create or verify events group for EventsTable: "
                << m_path << std::endl;
      return Status::Failure;
    }
  }

  // Create the table and its columns
  if (DynamicTable::initialize(tableSpec) != Status::Success) {
    return Status::Failure;
  }

  // Create the source_description attribute if provided
  if (tableSpec.sourceDescription.has_value()
      && !tableSpec.sourceDescription.value().empty())
  {
    return ioPtr->createAttribute(
        tableSpec.sourceDescription.value(), m_path, "source_description");
  }
  return Status::Success;
}

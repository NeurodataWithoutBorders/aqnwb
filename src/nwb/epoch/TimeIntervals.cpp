#include "nwb/epoch/TimeIntervals.hpp"

#include "Utils.hpp"
#include "nwb/NWBFile.hpp"

using namespace AQNWB::NWB;
using namespace AQNWB::IO;

// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(TimeIntervals)

// Constructor
TimeIntervals::TimeIntervals(const std::string& path,
                             std::shared_ptr<AQNWB::IO::BaseIO> io)
    : DynamicTable(path, io)
{
}

// TODO add addTimeseries parameter to also support construction of the
// timeseries and timeseries_index columns
std::vector<DynamicTable::ColumnSpecPtr>
TimeIntervals::createDefaultColumnSpecs(const std::string& timeIntervalsPath,
                                        const SizeType rowChunkSize,
                                        const bool addTagsColumn)
{
  std::vector<ColumnSpecPtr> specs =
      DynamicTable::createDefaultColumnSpecs(rowChunkSize);

  // Add the required start_time column
  IO::ArrayDataSetConfig startTimeConfig(
      IO::BaseDataType::T_F32, SizeArray {0}, SizeArray {rowChunkSize});
  specs.push_back(ColumnSpec<VectorData>::create(
      "start_time",
      VectorData::Spec()
          .withData(startTimeConfig)
          .withDescription("Start time of epoch, in seconds")));

  // Add the required stop_time column
  IO::ArrayDataSetConfig stopTimeConfig(
      IO::BaseDataType::T_F32, SizeArray {0}, SizeArray {rowChunkSize});
  specs.push_back(ColumnSpec<VectorData>::create(
      "stop_time",
      VectorData::Spec()
          .withData(stopTimeConfig)
          .withDescription("Stop time of epoch, in seconds")));

  // add the tags and tags_index columns if requested
  if (addTagsColumn) {
    // add the tags column spec
    IO::ArrayDataSetConfig tagsConfig(
        IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {rowChunkSize});
    specs.push_back(ColumnSpec<VectorData>::create(
        "tags",
        VectorData::Spec()
            .withData(tagsConfig)
            .withDescription(
                "User-defined tags that identify or categorize events")));

    // add the tags_index column
    IO::ArrayDataSetConfig tagsIndexConfig(
        IO::BaseDataType::T_U32, SizeArray {0}, SizeArray {rowChunkSize});
    specs.push_back(ColumnSpec<VectorIndex>::create(
        "tags_index",
        VectorIndex::Spec()
            .withData(tagsIndexConfig)
            .withDescription("Index for user-defined tags that identify or "
                             "categorize events")
            .withTargetPath(AQNWB::mergePaths(timeIntervalsPath, "tags"))));
  }

  // TODO add the timeseries and timeseries_index columns
  // if (addTimeseriesColumn)
  // {
  //    // TODO Add the timeseries TimeSeriesReferenceVectorData column
  //    // TODO Add the timesries_index VectorIndex column
  // }

  return specs;
}

std::vector<DynamicTable::ColumnSpecPtr> TimeIntervals::createDefaultDataSpecs(
    const std::string& timeIntervalsPath,
    const SizeType rowChunkSize,
    const bool addTagsColumn)
{
  return createDefaultColumnSpecs(
      timeIntervalsPath, rowChunkSize, addTagsColumn);
}

Status TimeIntervals::validateColumnSpecs(
    const std::vector<ColumnSpecPtr>& columnSpecs, bool isSubset) const
{
  Status status = DynamicTable::validateColumnSpecs(columnSpecs, isSubset);
  if (status != Status::Success) {
    return status;
  }

  // dtype `float` in the schema: allow float32 and float64
  const std::vector<IO::BaseDataType> timeDataTypes = {IO::BaseDataType::F32,
                                                       IO::BaseDataType::F64};
  // The optional columns are checked only if they exist. The optional
  // `timeseries` column is not checked because AqNWB has no class for it yet.
  return checkColumnSpec<VectorData>("start_time",
                                     columnSpecs,
                                     timeDataTypes,
                                     Types::VECTOR_SHAPE,
                                     !isSubset)
      && checkColumnSpec<VectorData>("stop_time",
                                     columnSpecs,
                                     timeDataTypes,
                                     Types::VECTOR_SHAPE,
                                     !isSubset)
      && checkColumnSpec<VectorData>("tags",
                                     columnSpecs,
                                     {IO::BaseDataType::V_STR},
                                     Types::VECTOR_SHAPE,
                                     false)
      && checkColumnSpec<VectorIndex>(
             "tags_index", columnSpecs, {}, Types::VECTOR_SHAPE, false)
      && checkColumnSpec<VectorIndex>(
             "timeseries_index", columnSpecs, {}, Types::VECTOR_SHAPE, false);
}

// Initialize the object
Status TimeIntervals::initialize(const std::string& description,
                                 const std::vector<ColumnSpecPtr>& columnSpecs)
{
  return initialize(
      Spec().withDescription(description).withColumns(columnSpecs));
}

Status TimeIntervals::initialize(const Spec& spec)
{
  Spec tableSpec = spec;
  if (tableSpec.columns.empty()) {
    tableSpec.columns = createDefaultColumnSpecs(this->getPath());
  }

  // Retrieve the IO object
  auto ioPtr = getIO();
  if (ioPtr == nullptr) {
    std::cerr << "IO object has been deleted. Can't initialize TimeIntervals: "
              << m_path << std::endl;
    return Status::Failure;
  }

  // Check the spec and the column specs before anything is written.
  // DynamicTable::initialize checks them again, but only after the intervals
  // group has been created below.
  if (tableSpec.validate() != Status::Success
      || validateColumnSpecs(tableSpec.columns) != Status::Success)
  {
    std::cerr << "TimeIntervals::initialize: Invalid spec for " << m_path
              << std::endl;
    return Status::Failure;
  }

  // Ensure the intervals group exists if this table is being created in the
  // intervals group
  if (AQNWB::isPathOrDescendant(m_path, NWBFile::INTERVALS_PATH)) {
    Status requireStatus = NWBFile::requireIntervalsGroup(ioPtr);
    if (requireStatus != Status::Success) {
      std::cerr
          << "Failed to create or verify intervals group for TimeIntervals: "
          << m_path << std::endl;
      return Status::Failure;
    }
  }

  // create group. This configures the "start_time" and "stop_time" columns
  // (among others) via the column specs, creating and registering the
  // corresponding VectorData recording objects exactly once.
  Status dtStatus = DynamicTable::initialize(tableSpec);

  return dtStatus;
}

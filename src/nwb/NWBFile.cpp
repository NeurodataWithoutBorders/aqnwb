#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_set>

#include "nwb/NWBFile.hpp"

#include "Channel.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "nwb/device/Device.hpp"
#include "nwb/ecephys/ElectricalSeries.hpp"
#include "nwb/ecephys/SpikeEventSeries.hpp"
#include "nwb/epoch/TimeIntervals.hpp"
#include "nwb/file/ElectrodeGroup.hpp"
#include "nwb/file/Subject.hpp"
#include "nwb/misc/AnnotationSeries.hpp"
#include "spec/NamespaceRegistry.hpp"
#include "spec/core.hpp"
#include "spec/hdmf_common.hpp"
#include "spec/hdmf_experimental.hpp"

using namespace AQNWB::NWB;

constexpr SizeType CHUNK_XSIZE =
    2048;  // TODO - replace these with io settings input
constexpr SizeType SPIKE_CHUNK_TARGET_BYTES =
    32768;  // target size of a chunk of spike waveforms in bytes. TODO -
            // replace with io settings input

// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(NWBFile)

NWBFile::NWBFile(std::shared_ptr<IO::BaseIO> io)
    : NWBContainer("/", io)
{
}

NWBFile::NWBFile(const std::string& path, std::shared_ptr<IO::BaseIO> io)
    : NWBContainer("/", io)  // Always use "/" for the path
{
  if (path != "/") {
    std::cerr << "WARNING: NWBFile object is always the root. Path must be /. "
                 "Ignoring provided path."
              << std::endl;
  }
}

NWBFile::~NWBFile() {}

Status NWBFile::GeneralMetadataSpec::validate() const
{
  if (sourceScript.has_value() != sourceScriptFileName.has_value()) {
    std::cerr << "NWBFile::GeneralMetadataSpec::validate: sourceScript and "
                 "sourceScriptFileName must be set together."
              << std::endl;
    return Status::Failure;
  }
  return Status::Success;
}

Status NWBFile::Spec::validate() const
{
  Status status = NWBContainer::Spec::validate();
  if (identifier.empty()) {
    std::cerr << "NWBFile::Spec::validate: The identifier must not be empty."
              << std::endl;
    status = Status::Failure;
  }
  if (sessionStartTime.has_value() && !isISO8601Date(sessionStartTime.value()))
  {
    std::cerr << "NWBFile::Spec::validate: sessionStartTime not in ISO8601 "
                 "format: "
              << sessionStartTime.value() << std::endl;
    status = Status::Failure;
  }
  if (timestampsReferenceTime.has_value()
      && !isISO8601Date(timestampsReferenceTime.value()))
  {
    std::cerr << "NWBFile::Spec::validate: timestampsReferenceTime not in "
                 "ISO8601 format: "
              << timestampsReferenceTime.value() << std::endl;
    status = Status::Failure;
  }
  if (subject.has_value()) {
    status = status && subject->validate();
  }
  if (generalMetadata.has_value()) {
    status = status && generalMetadata->validate();
  }
  return status;
}

Status NWBFile::initialize(
    const std::string& identifierText,
    const std::string& description,
    const std::string& dataCollection,
    const std::string& sessionStartTime,
    const std::string& timestampsReferenceTime,
    const std::optional<AQNWB::NWB::Subject::Spec>& subjectSpec,
    const std::optional<GeneralMetadataSpec>& generalMetadataSpec)
{
  // Empty strings meant "not set" in the positional arguments
  const auto optionalText = [](const std::string& value)
  { return value.empty() ? std::nullopt : std::optional<std::string>(value); };
  // The data collection is part of the general metadata, unless the general
  // metadata already sets it
  std::optional<GeneralMetadataSpec> generalMetadata = generalMetadataSpec;
  if (!dataCollection.empty()
      && !(generalMetadata.has_value()
           && generalMetadata->dataCollection.has_value()))
  {
    if (!generalMetadata.has_value()) {
      generalMetadata.emplace();
    }
    generalMetadata->withDataCollection(dataCollection);
  }
  return initialize(
      Spec()
          .withIdentifier(identifierText)
          .withSessionDescription(description)
          .withSessionStartTime(optionalText(sessionStartTime))
          .withTimestampsReferenceTime(optionalText(timestampsReferenceTime))
          .withSubject(subjectSpec)
          .withGeneralMetadata(generalMetadata));
}

Status NWBFile::initialize(const Spec& spec)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::initialize IO object has been deleted." << std::endl;
    return Status::Failure;
  }
  if (!ioPtr->isOpen()) {
    std::cerr << "NWBFile::initialize IO object is not open." << std::endl;
    return Status::Failure;
  }
  if (spec.validate() != Status::Success) {
    return Status::Failure;
  }

  // use the current time if a time is not set
  const std::string currentTime = getCurrentTime();
  const std::string sessionStartTime =
      spec.sessionStartTime.value_or(currentTime);
  const std::string timestampsReferenceTime =
      spec.timestampsReferenceTime.value_or(currentTime);

  // Initialize the file structure if the file is empty
  Status initStatus = Status::Success;
  if (!isInitialized()) {
    initStatus = createFileStructure(spec.identifier,
                                     spec.sessionDescription,
                                     sessionStartTime,
                                     timestampsReferenceTime);
  }

  // Create subject group and its contents if subject metadata is provided
  if (spec.subject.has_value()) {
    const std::string subjectPath =
        mergePaths(NWBFile::GENERAL_PATH, "subject");
    if (!ioPtr->objectExists(subjectPath)) {
      auto subject = AQNWB::NWB::Subject::create(subjectPath, ioPtr);
      if (!subject) {
        std::cerr << "NWBFile::initialize failed to create Subject at "
                  << subjectPath << "." << std::endl;
        return Status::Failure;
      }
      Status subjectInitStatus = subject->initialize(spec.subject.value());
      initStatus = initStatus && subjectInitStatus;
    } else {
      std::cerr << "Subject group already exists in the file. Skipping "
                   "subject initialization."
                << std::endl;
    }
  }

  // Create the datasets of the /general metadata if provided
  if (spec.generalMetadata.has_value()) {
    Status generalStatus = createGeneralMetadata(spec.generalMetadata.value());
    initStatus = initStatus && generalStatus;
  }
  return initStatus;
}

Status NWBFile::createGeneralMetadata(const GeneralMetadataSpec& spec)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createGeneralMetadata IO object has been deleted."
              << std::endl;
    return Status::Failure;
  }
  if (spec.validate() != Status::Success) {
    return Status::Failure;
  }
  if (!ioPtr->canModifyObjects()) {
    return Status::Failure;
  }

  const auto generalPath = [](const std::string& name)
  { return mergePaths(NWBFile::GENERAL_PATH, name); };

  // Status && evaluates both operands, so all fields are written even if one
  // of them fails
  Status status = Status::Success;
  status = status
      && createOptionalTextDataSet(generalPath("data_collection"),
                                   spec.dataCollection);
  status = status
      && createOptionalTextDataSet(generalPath("experiment_description"),
                                   spec.experimentDescription);
  status = status
      && createOptionalTextDataSet(generalPath("experimenter"),
                                   spec.experimenter);
  status = status
      && createOptionalTextDataSet(generalPath("institution"),
                                   spec.institution);
  status = status
      && createOptionalTextDataSet(generalPath("keywords"), spec.keywords);
  status = status && createOptionalTextDataSet(generalPath("lab"), spec.lab);
  status =
      status && createOptionalTextDataSet(generalPath("notes"), spec.notes);
  status = status
      && createOptionalTextDataSet(generalPath("pharmacology"),
                                   spec.pharmacology);
  status = status
      && createOptionalTextDataSet(generalPath("protocol"), spec.protocol);
  status = status
      && createOptionalTextDataSet(generalPath("related_publications"),
                                   spec.relatedPublications);
  status = status
      && createOptionalTextDataSet(generalPath("session_id"), spec.sessionId);
  status =
      status && createOptionalTextDataSet(generalPath("slices"), spec.slices);
  status = status
      && createOptionalTextDataSet(generalPath("stimulus"), spec.stimulusNotes);
  status =
      status && createOptionalTextDataSet(generalPath("surgery"), spec.surgery);
  status =
      status && createOptionalTextDataSet(generalPath("virus"), spec.virus);

  const std::string sourceScriptPath = generalPath("source_script");
  if (spec.sourceScript.has_value() && isNewOptionalDataSet(sourceScriptPath)) {
    Status scriptStatus =
        ioPtr->createStringDataSet(sourceScriptPath, spec.sourceScript.value());
    if (scriptStatus == Status::Success) {
      scriptStatus = ioPtr->createAttribute(
          spec.sourceScriptFileName.value(), sourceScriptPath, "file_name");
    }
    status = status && scriptStatus;
  }

  // was_generated_by is a 2D text dataset with one (name, version) row per
  // software package
  const std::string wasGeneratedByPath = generalPath("was_generated_by");
  if (spec.wasGeneratedBy.has_value()
      && isNewOptionalDataSet(wasGeneratedByPath))
  {
    const auto& sources = spec.wasGeneratedBy.value();
    std::vector<std::string> values;
    values.reserve(2 * sources.size());
    for (const auto& [name, version] : sources) {
      values.push_back(name);
      values.push_back(version);
    }
    const SizeType numSources = static_cast<SizeType>(sources.size());
    IO::ArrayDataSetConfig config(
        IO::BaseDataType::V_STR,
        SizeArray {numSources, 2},
        SizeArray {std::max<SizeType>(numSources, 1), 2});
    std::unique_ptr<IO::BaseRecordingData> dataset;
    try {
      dataset = ioPtr->createArrayDataSet(config, wasGeneratedByPath);
    } catch (const std::runtime_error& error) {
      std::cerr << "NWBFile::createGeneralMetadata failed to create "
                << wasGeneratedByPath << ": " << error.what() << std::endl;
    }
    if (!dataset) {
      status = Status::Failure;
    } else if (numSources > 0) {
      status = status
          && dataset->writeDataBlock(SizeArray {numSources, 2},
                                     SizeArray {0, 0},
                                     IO::BaseDataType::V_STR,
                                     values);
    }
  }

  if (status != Status::Success) {
    std::cerr << "NWBFile::createGeneralMetadata failed to write the /general "
                 "metadata."
              << std::endl;
  }
  return status;
}

bool NWBFile::isNewOptionalDataSet(const std::string& path) const
{
  auto ioPtr = getIO();
  if (ioPtr && ioPtr->objectExists(path)) {
    std::cerr << "NWBFile: " << path
              << " already exists in the file and is not changed." << std::endl;
    return false;
  }
  return true;
}

Status NWBFile::createOptionalTextDataSet(
    const std::string& path, const std::optional<std::string>& value)
{
  if (!value.has_value() || !isNewOptionalDataSet(path)) {
    return Status::Success;
  }
  auto ioPtr = getIO();
  return ioPtr ? ioPtr->createStringDataSet(path, value.value())
               : Status::Failure;
}

Status NWBFile::createOptionalTextDataSet(
    const std::string& path,
    const std::optional<std::vector<std::string>>& values)
{
  if (!values.has_value() || !isNewOptionalDataSet(path)) {
    return Status::Success;
  }
  auto ioPtr = getIO();
  return ioPtr ? ioPtr->createStringDataSet(path, values.value())
               : Status::Failure;
}

Status NWBFile::overwriteTimeDataSet(const std::string& path,
                                     const std::string& time,
                                     const std::string& caller)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << caller << " IO object has been deleted." << std::endl;
    return Status::Failure;
  }
  if (!AQNWB::isISO8601Date(time)) {
    std::cerr << caller << " time not in ISO8601 format: " << time << std::endl;
    return Status::Failure;
  }
  // Overwrite the value of the existing (scalar string) dataset. This does not
  // change the structure of the file, so it is also possible in SWMR mode.
  try {
    auto dataset = ioPtr->getDataSet(path);
    if (!dataset) {
      return Status::Failure;
    }
    return dataset->writeDataBlock(SizeArray {},
                                   SizeArray {},
                                   ioPtr->getStorageObjectDataType(path),
                                   std::vector<std::string> {time});
  } catch (const std::exception& e) {
    std::cerr << caller << " failed: " << e.what() << std::endl;
    return Status::Failure;
  }
}

Status NWBFile::setSessionStartTime(const std::string& sessionStartTime)
{
  return overwriteTimeDataSet(
      "/session_start_time", sessionStartTime, "NWBFile::setSessionStartTime");
}

Status NWBFile::setTimestampsReferenceTime(
    const std::string& timestampsReferenceTime)
{
  return overwriteTimeDataSet("/timestamps_reference_time",
                              timestampsReferenceTime,
                              "NWBFile::setTimestampsReferenceTime");
}

bool NWBFile::isInitialized() const
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::isInitialized IO object has been deleted."
              << std::endl;
    return false;
  }
  std::vector<std::pair<std::string, StorageObjectType>> existingGroupObjects =
      ioPtr->getStorageObjects("/", StorageObjectType::Group);
  if (existingGroupObjects.size() == 0) {
    return false;
  }
  // Define the set of required objects
  static const std::unordered_set<std::string> requiredObjects = {
      "acquisition",
      "analysis",
      "processing",
      "stimulus",
      "general",
      "specifications"};
  // Note,  "events" and "intervals" are optional and will be
  // created when the corresponding tables are created, so we don't include them
  // in the required objects set

  // Set to keep track of found objects
  std::unordered_set<std::string> foundObjects;

  // Iterate over the existing objects and add to foundObjects if it's a
  // required object
  for (const auto& obj : existingGroupObjects) {
    if (requiredObjects.find(obj.first) != requiredObjects.end()) {
      foundObjects.insert(obj.first);
    }
  }

  // Check if all required objects are found
  return (foundObjects.size() == requiredObjects.size());
}

Status NWBFile::createFileStructure(const std::string& identifierText,
                                    const std::string& description,
                                    const std::string& sessionStartTime,
                                    const std::string& timestampsReferenceTime)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createFileStructure IO object has been deleted."
              << std::endl;
    return Status::Failure;
  }

  if (!ioPtr->canModifyObjects()) {
    return Status::Failure;
  }

  // Create the namespace, neurodata_type, and nwb_version attributes
  ioPtr->createCommonNWBAttributes(
      m_path, this->getNamespace(), this->getTypeName());
  ioPtr->createAttribute(AQNWB::SPEC::CORE::version, "/", "nwb_version");

  // Create the top-level group structure of the NWB file
  ioPtr->createGroup(NWBFile::ACQUISITION_PATH);
  ioPtr->createGroup(NWBFile::ANALYSIS_PATH);
  ioPtr->createGroup(NWBFile::PROCESSING_PATH);
  ioPtr->createGroup(NWBFile::STIMULUS_PATH);
  ioPtr->createGroup(mergePaths(NWBFile::STIMULUS_PATH, "presentation"));
  ioPtr->createGroup(mergePaths(NWBFile::STIMULUS_PATH, "templates"));
  ioPtr->createGroup(NWBFile::GENERAL_PATH);
  ioPtr->createGroup(mergePaths(NWBFile::GENERAL_PATH, "/devices"));
  ioPtr->createGroup(mergePaths(NWBFile::GENERAL_PATH, "/extracellular_ephys"));
  // NWBFile::EVENTS_PATH and NWBFile::INTERVALS_PATH are optional and will
  // be created when the corresponding tables are created

  // Status && evaluates both operands, so all datasets are created even if one
  // of them fails
  Status datasetsStatus = Status::Success;

  // Setup the specifications cache in the file
  ioPtr->createGroup(NWBFile::SPECIFICATIONS_PATH);
  ioPtr->createReferenceAttribute(
      NWBFile::SPECIFICATIONS_PATH, "/", ".specloc");
  // Cache all namespaces registered with the namespace registry
  const auto& allNamespaces =
      AQNWB::SPEC::NamespaceRegistry::instance().getAllNamespaces();
  for (const auto& [name, info] : allNamespaces) {
    cacheSpecifications(info);
  }

  // Create additional required datasets
  std::vector<std::string> timeVec = {sessionStartTime};
  datasetsStatus = datasetsStatus
      && ioPtr->createStringDataSet("/file_create_date", timeVec);
  datasetsStatus = datasetsStatus
      && ioPtr->createStringDataSet("/session_description", description);
  datasetsStatus = datasetsStatus
      && ioPtr->createStringDataSet("/session_start_time", sessionStartTime);
  datasetsStatus = datasetsStatus
      && ioPtr->createStringDataSet("/timestamps_reference_time",
                                    timestampsReferenceTime);
  datasetsStatus = datasetsStatus
      && ioPtr->createStringDataSet("/identifier", identifierText);
  if (datasetsStatus != Status::Success) {
    std::cerr << "NWBFile::createFileStructure: creating the datasets of the "
                 "NWBFile failed"
              << std::endl;
  }

  return datasetsStatus;
}

std::shared_ptr<ElectrodesTable> NWBFile::createElectrodesTable(
    std::vector<Types::ChannelVector> recordingArrays,
    bool finalizeTable,
    const SizeType rowChunkSize)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createElectrodesTable IO object has been deleted."
              << std::endl;
    return nullptr;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr
        << "NWBFile::createElectrodesTable IO object cannot modify objects."
        << std::endl;
    return nullptr;
  }

  auto electrodeTable = NWB::ElectrodesTable::create(ioPtr);
  if (!electrodeTable) {
    std::cerr << "NWBFile::createElectrodesTable failed to create "
                 "ElectrodesTable object."
              << std::endl;
    return nullptr;
  }

  auto specs = ElectrodesTable::createDefaultColumnSpecs(rowChunkSize);
  Status initStatus =
      electrodeTable->initialize(ElectrodesTable::Spec().withColumns(specs));
  if (initStatus != Status::Success) {
    std::cerr << "NWBFile::createElectrodesTable failed to initialize "
                 "ElectrodesTable."
              << std::endl;
    return nullptr;
  }

  for (const auto& channelVector : recordingArrays) {
    electrodeTable->addElectrodes(channelVector);
  }

  for (size_t i = 0; i < recordingArrays.size(); ++i) {
    const auto& channelVector = recordingArrays[i];

    // Setup electrodes and devices
    std::string groupName = channelVector[0].getGroupName();
    std::string devicePath = AQNWB::mergePaths("/general/devices", groupName);
    std::string electrodePath =
        AQNWB::mergePaths("/general/extracellular_ephys", groupName);

    // Check if device exists for groupName, create device and electrode group
    // if it does not
    if (!ioPtr->objectExists(devicePath)) {
      auto device = NWB::Device::create(devicePath, ioPtr);
      device->initialize(NWB::Device::Spec()
                             .withDescription("description")
                             .withManufacturer("unknown"));

      auto elecGroup = NWB::ElectrodeGroup::create(electrodePath, ioPtr);
      elecGroup->initialize(NWB::ElectrodeGroup::Spec()
                                .withDescription("description")
                                .withLocation("unknown")
                                .withDevice(device));
    }
  }
  if (finalizeTable) {
    Status finalizeStatus = electrodeTable->finalize();
    if (finalizeStatus != Status::Success) {
      std::cerr << "NWBFile::createElectrodesTable failed to finalize "
                   "ElectrodesTable."
                << std::endl;
      return nullptr;
    }
  }

  return electrodeTable;
}

Status NWBFile::requireEventsGroup(std::shared_ptr<IO::BaseIO> io)
{
  if (!io) {
    return Status::Failure;
  }
  if (!io->objectExists(NWBFile::EVENTS_PATH)) {
    if (!io->canModifyObjects()) {
      return Status::Failure;
    }
    return io->createGroup(NWBFile::EVENTS_PATH);
  }
  return Status::Success;
}

Status NWBFile::requireIntervalsGroup(std::shared_ptr<IO::BaseIO> io)
{
  if (!io) {
    return Status::Failure;
  }
  if (!io->objectExists(NWBFile::INTERVALS_PATH)) {
    if (!io->canModifyObjects()) {
      return Status::Failure;
    }
    return io->createGroup(NWBFile::INTERVALS_PATH);
  }
  return Status::Success;
}

std::shared_ptr<EventsTable> NWBFile::createEventsTable(
    const std::string& name,
    const std::string& description,
    const std::optional<std::string>& sourceDescription,
    std::optional<float> timestampResolution,
    bool createDurationColumn,
    std::optional<float> durationResolution,
    const bool createAnnotationColumn,
    const SizeType rowChunkSize)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createEventsTable IO object has been deleted."
              << std::endl;
    return nullptr;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr << "NWBFile::createEventsTable IO object cannot modify objects."
              << std::endl;
    return nullptr;
  }

  std::string tablePath = AQNWB::mergePaths(NWBFile::EVENTS_PATH, name);
  auto eventsTable = NWB::EventsTable::create(tablePath, ioPtr);
  if (!eventsTable) {
    std::cerr
        << "NWBFile::createEventsTable failed to create EventsTable object."
        << std::endl;
    return nullptr;
  }

  auto specs = EventsTable::createDefaultColumnSpecs(timestampResolution,
                                                     createDurationColumn,
                                                     durationResolution,
                                                     createAnnotationColumn,
                                                     rowChunkSize);
  Status initStatus =
      eventsTable->initialize(EventsTable::Spec()
                                  .withDescription(description)
                                  .withSourceDescription(sourceDescription)
                                  .withColumns(specs));

  if (initStatus != Status::Success) {
    std::cerr << "NWBFile::createEventsTable failed to initialize EventsTable."
              << std::endl;
    return nullptr;
  }

  return eventsTable;
}

std::shared_ptr<EventsTable> NWBFile::createEventsTable(
    const std::string& name,
    const std::string& description,
    const std::string& sourceDescription,
    const std::vector<NWB::DynamicTable::ColumnSpecPtr>& columnSpecs)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createEventsTable IO object has been deleted."
              << std::endl;
    return nullptr;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr << "NWBFile::createEventsTable IO object cannot modify objects."
              << std::endl;
    return nullptr;
  }

  std::string tablePath = AQNWB::mergePaths(NWBFile::EVENTS_PATH, name);
  auto eventsTable = NWB::EventsTable::create(tablePath, ioPtr);
  if (!eventsTable) {
    std::cerr
        << "NWBFile::createEventsTable failed to create EventsTable object."
        << std::endl;
    return nullptr;
  }

  Status initStatus =
      eventsTable->initialize(EventsTable::Spec()
                                  .withDescription(description)
                                  .withSourceDescription(sourceDescription)
                                  .withColumns(columnSpecs));

  if (initStatus != Status::Success) {
    std::cerr << "NWBFile::createEventsTable failed to initialize EventsTable."
              << std::endl;
    return nullptr;
  }

  return eventsTable;
}

std::shared_ptr<TimeIntervals> NWBFile::createEpochs(
    const bool createTagsColumn, const SizeType rowChunkSize)
{
  std::string description =
      "Time intervals marking coarse-grained experimental phases or "
      "subdivisions of a recording session, such as baseline, task, rest, or "
      "sleep stage";
  return createTimeIntervals(
      "epochs", description, createTagsColumn, rowChunkSize);
}

std::shared_ptr<TimeIntervals> NWBFile::createTrials(
    const bool createTagsColumn, const SizeType rowChunkSize)
{
  std::string description =
      "Time intervals corresponding to repeated experimental units with "
      "consistent structure, such as individual stimulus-response-reward "
      "cycles.";
  return createTimeIntervals(
      "trials", description, createTagsColumn, rowChunkSize);
}

std::shared_ptr<TimeIntervals> NWBFile::createInvalidTimes(
    const bool createTagsColumn, const SizeType rowChunkSize)
{
  std::string description =
      "Time intervals that should be removed from analysis";
  return createTimeIntervals(
      "invalid_times", description, createTagsColumn, rowChunkSize);
}

std::shared_ptr<TimeIntervals> NWBFile::createTimeIntervals(
    const std::string& name,
    const std::string& description,
    const bool createTagsColumn,
    const SizeType rowChunkSize)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createTimeIntervals IO object has been deleted."
              << std::endl;
    return nullptr;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr << "NWBFile::createTimeIntervals IO object cannot modify objects."
              << std::endl;
    return nullptr;
  }

  std::string tablePath = AQNWB::mergePaths(NWBFile::INTERVALS_PATH, name);
  auto timeIntervals = NWB::TimeIntervals::create(tablePath, ioPtr);
  if (!timeIntervals) {
    std::cerr
        << "NWBFile::createTimeIntervals failed to create TimeIntervals object."
        << std::endl;
    return nullptr;
  }

  auto specs = TimeIntervals::createDefaultColumnSpecs(
      tablePath, rowChunkSize, createTagsColumn);
  Status initStatus = timeIntervals->initialize(
      TimeIntervals::Spec().withDescription(description).withColumns(specs));

  if (initStatus != Status::Success) {
    std::cerr
        << "NWBFile::createTimeIntervals failed to initialize TimeIntervals."
        << std::endl;
    return nullptr;
  }

  return timeIntervals;
}

std::shared_ptr<TimeIntervals> NWBFile::createTimeIntervals(
    const std::string& name,
    const std::string& description,
    const std::vector<NWB::DynamicTable::ColumnSpecPtr>& columnSpecs)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createTimeIntervals IO object has been deleted."
              << std::endl;
    return nullptr;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr << "NWBFile::createTimeIntervals IO object cannot modify objects."
              << std::endl;
    return nullptr;
  }

  std::string tablePath = AQNWB::mergePaths(NWBFile::INTERVALS_PATH, name);
  auto timeIntervals = NWB::TimeIntervals::create(tablePath, ioPtr);
  if (!timeIntervals) {
    std::cerr
        << "NWBFile::createTimeIntervals failed to create TimeIntervals object."
        << std::endl;
    return nullptr;
  }

  Status initStatus =
      timeIntervals->initialize(TimeIntervals::Spec()
                                    .withDescription(description)
                                    .withColumns(columnSpecs));

  if (initStatus != Status::Success) {
    std::cerr
        << "NWBFile::createTimeIntervals failed to initialize TimeIntervals."
        << std::endl;
    return nullptr;
  }

  return timeIntervals;
}

Status NWBFile::createElectricalSeries(
    std::vector<Types::ChannelVector> recordingArrays,
    std::vector<std::string> recordingNames,
    const IO::BaseDataType& dataType,
    std::vector<SizeType>& containerIndexes)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createElectricalSeries IO object has been deleted."
              << std::endl;
    return Status::Failure;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr
        << "NWBFile::createElectricalSeries IO object cannot modify objects."
        << std::endl;
    return Status::Failure;
  }

  if (recordingNames.size() != recordingArrays.size()) {
    return Status::Failure;
  }

  // Setup electrode table if it was not yet created
  bool electrodeTableCreated =
      ioPtr->objectExists(ElectrodesTable::electrodesTablePath);
  if (!electrodeTableCreated) {
    std::cerr << "NWBFile::createElectricalSeries requires an electrodes table "
                 "to be present"
              << std::endl;
    return Status::Failure;
  }

  // Create datasets
  Status overallStatus = Status::Success;
  for (size_t i = 0; i < recordingArrays.size(); ++i) {
    const auto& channelVector = recordingArrays[i];
    const std::string& recordingName = recordingNames[i];

    // Setup electrical series datasets
    IO::ArrayDataSetConfig config(dataType,
                                  SizeArray {0, channelVector.size()},
                                  SizeArray {CHUNK_XSIZE, 0});
    auto electricalSeries =
        this->createAquisitionSeries<ElectricalSeries>(recordingName);
    Status esStatus = electricalSeries->initialize(
        ElectricalSeries::Spec()
            .withData(config)
            .withChannelVector(channelVector)
            .withDescription("Stores continuously sampled voltage data from an "
                             "extracellular ephys recording")
            .withComments(channelVector.empty()
                              ? std::string("no comments")
                              : channelVector[0].getComments()));
    overallStatus = overallStatus && esStatus;
    containerIndexes.push_back(electricalSeries->getRecordingObjectIndex());
  }

  return overallStatus;
}

Status NWBFile::createSpikeEventSeries(
    std::vector<Types::ChannelVector> recordingArrays,
    std::vector<std::string> recordingNames,
    const IO::BaseDataType& dataType,
    std::vector<SizeType>& containerIndexes,
    const SizeType numSamples,
    const bool useChannelConversion)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createSpikeEventSeries IO object has been deleted."
              << std::endl;
    return Status::Failure;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr
        << "NWBFile::createSpikeEventSeries IO object cannot modify objects."
        << std::endl;
    return Status::Failure;
  }

  if (recordingNames.size() != recordingArrays.size()) {
    return Status::Failure;
  }

  if (numSamples == 0) {
    std::cerr << "NWBFile::createSpikeEventSeries numSamples must be > 0"
              << std::endl;
    return Status::Failure;
  }

  // Setup electrode table if it was not yet created
  bool electrodeTableCreated =
      ioPtr->objectExists(ElectrodesTable::electrodesTablePath);
  if (!electrodeTableCreated) {
    std::cerr << "NWBFile::createElectricalSeries requires an electrodes table "
                 "to be present"
              << std::endl;
    return Status::Failure;
  }

  // Create datasets
  Status overallStatus = Status::Success;
  for (size_t i = 0; i < recordingArrays.size(); ++i) {
    const auto& channelVector = recordingArrays[i];
    const std::string& recordingName = recordingNames[i];

    // Setup electrodes and devices
    std::string groupName = channelVector[0].getGroupName();
    std::string devicePath = AQNWB::mergePaths("/general/devices", groupName);
    std::string electrodePath =
        AQNWB::mergePaths("/general/extracellular_ephys", groupName);

    // Check if device exists for groupName, create device and electrode group
    // if not
    if (!ioPtr->objectExists(devicePath)) {
      auto device = Device::create(devicePath, ioPtr);
      device->initialize(Device::Spec()
                             .withDescription("description")
                             .withManufacturer("unknown"));

      auto elecGroup = ElectrodeGroup::create(electrodePath, ioPtr);
      elecGroup->initialize(ElectrodeGroup::Spec()
                                .withDescription("description")
                                .withLocation("unknown")
                                .withDevice(device));
    }

    // Setup Spike Event Series datasets. All events have the same number of
    // channels and samples, so these dimensions have a fixed size (chunking 0)
    // and each chunk stores complete events. The number of events per chunk is
    // chosen such that a chunk is about SPIKE_CHUNK_TARGET_BYTES in size.
    const bool singleChannel = channelVector.size() == 1;
    const SizeType eventBytes =
        channelVector.size() * numSamples * getNumBytes(dataType);
    const SizeType eventsPerChunk =
        std::max<SizeType>(1, SPIKE_CHUNK_TARGET_BYTES / eventBytes);
    IO::ArrayDataSetConfig config(
        dataType,
        singleChannel ? SizeArray {0, numSamples}
                      : SizeArray {0, channelVector.size(), numSamples},
        singleChannel ? SizeArray {eventsPerChunk, 0}
                      : SizeArray {eventsPerChunk, 0, 0});

    // Either store per-channel conversion factors in `channel_conversion`, or
    // store the conversion factor of the first channel in the `conversion`
    // attribute of `data` (for all channels)
    auto spikeEventSeries =
        this->createAquisitionSeries<SpikeEventSeries>(recordingName);
    Status sesStatus = spikeEventSeries->initialize(
        SpikeEventSeries::Spec()
            .withData(config)
            .withChannelVector(channelVector)
            .withDescription(
                "Stores spike waveforms from an extracellular ephys recording")
            .withComments(channelVector[0].getComments())
            .withConversion(
                useChannelConversion ? 1.0f : channelVector[0].getConversion())
            .withUseChannelConversion(useChannelConversion));
    overallStatus = overallStatus && sesStatus;
    containerIndexes.push_back(spikeEventSeries->getRecordingObjectIndex());
  }

  return overallStatus;
}

Status NWBFile::createAnnotationSeries(
    const std::vector<std::string>& recordingNames,
    std::vector<SizeType>& containerIndexes)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::createAnnotationSeries IO object has been deleted."
              << std::endl;
    return Status::Failure;
  }

  if (!ioPtr->canModifyObjects()) {
    std::cerr
        << "NWBFile::createAnnotationSeries IO object cannot modify objects."
        << std::endl;
    return Status::Failure;
  }

  for (size_t i = 0; i < recordingNames.size(); ++i) {
    // Setup annotation series parameters
    const std::string& recordingName = recordingNames[i];
    IO::ArrayDataSetConfig config(
        IO::BaseDataType::V_STR, SizeArray {0}, SizeArray {CHUNK_XSIZE});
    // Create the annotation series in the acquisition group
    auto annotationSeries =
        this->createAquisitionSeries<AnnotationSeries>(recordingName);
    annotationSeries->initialize(
        AnnotationSeries::Spec()
            .withData(config)
            .withDescription(
                "Stores user annotations made during an experiment")
            .withComments("no comments"));
    containerIndexes.push_back(annotationSeries->getRecordingObjectIndex());
  }

  return Status::Success;
}

void NWBFile::cacheSpecifications(const Types::NamespaceInfo& namespaceInfo)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "NWBFile::cacheSpecifications IO object has been deleted."
              << std::endl;
    return;
  }

  std::string specFullPath =
      AQNWB::mergePaths(NWBFile::SPECIFICATIONS_PATH, namespaceInfo.name);
  std::string specFullVersionPath =
      AQNWB::mergePaths(specFullPath, namespaceInfo.version);
  ioPtr->createGroup(specFullPath);
  ioPtr->createGroup(specFullVersionPath);

  for (const auto& [name, content] : namespaceInfo.specVariables) {
    ioPtr->createStringDataSet(
        AQNWB::mergePaths(specFullVersionPath, std::string(name)),
        std::string(content));
  }
}

SizeType NWBFile::getNumBytes(const IO::BaseDataType& dataType)
{
  using AQNWB::IO::BaseDataType;
  const SizeType arrayLength = std::max<SizeType>(1, dataType.typeSize);
  switch (dataType.type) {
    case BaseDataType::T_U8:
    case BaseDataType::T_I8:
      return arrayLength;
    case BaseDataType::T_U16:
    case BaseDataType::T_I16:
      return 2 * arrayLength;
    case BaseDataType::T_U32:
    case BaseDataType::T_I32:
    case BaseDataType::T_F32:
      return 4 * arrayLength;
    case BaseDataType::T_U64:
    case BaseDataType::T_I64:
    case BaseDataType::T_F64:
      return 8 * arrayLength;
    case BaseDataType::T_STR:
      return dataType.typeSize;
    case BaseDataType::V_STR:
    default:
      return sizeof(void*);
  }
}

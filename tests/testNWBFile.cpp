#include <chrono>
#include <cstdio>
#include <numeric>
#include <unordered_map>
#include <unordered_set>

#include <catch2/catch_test_macros.hpp>

#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/RecordingObjects.hpp"
#include "io/hdf5/HDF5IO.hpp"
#include "io/nwbio_utils.hpp"
#include "nwb/NWBFile.hpp"
#include "nwb/base/TimeSeries.hpp"
#include "nwb/ecephys/SpikeEventSeries.hpp"
#include "nwb/file/Subject.hpp"
#include "nwb/hdmf/table/DynamicTable.hpp"
#include "nwb/misc/AnnotationSeries.hpp"
#include "spec/core.hpp"
#include "testUtils.hpp"

using namespace AQNWB;

TEST_CASE("NWBFile registered", "[nwb]")
{
  auto registry = AQNWB::NWB::RegisteredType::getRegistry();
  REQUIRE(registry.find("core::NWBFile") != registry.end());
}

TEST_CASE("saveNWBFile", "[nwb]")
{
  std::string filename = getTestFilePath("testSaveNWBFile.nwb");

  // initialize nwbfile object and create base structure
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  auto nwbfile = NWB::NWBFile::create(io);
  nwbfile->initialize(NWB::NWBFile::Spec().withIdentifier(generateUuid()));
  nwbfile->finalize();  // Good practice since we don't call stop recording, but
                        // not essential
  io->close();
}

TEST_CASE("initialize", "[nwb]")
{
  std::string filename = getTestFilePath("testInitializeNWBFile.nwb");

  // initialize nwbfile object and create base structure
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);

  // bad session start time
  Status initStatus = nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("test file")
          .withSessionStartTime("bad time")
          .withTimestampsReferenceTime(AQNWB::getCurrentTime())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "no collection")));
  REQUIRE(initStatus == Status::Failure);

  // bad timestamp reference time
  initStatus = nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("test file")
          .withSessionStartTime(AQNWB::getCurrentTime())
          .withTimestampsReferenceTime("bad time")
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "no collection")));
  REQUIRE(initStatus == Status::Failure);

  // check that regular init with current times works
  initStatus = nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test initialized NWB file")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));
  REQUIRE(initStatus == Status::Success);
  REQUIRE(nwbfile->isInitialized());

  // Verify that events and intervals groups are NOT created by default
  REQUIRE(io->objectExists("/events") == false);
  REQUIRE(io->objectExists("/intervals") == false);

  // We created a Subject so we should have 1 owned type
  auto result = nwbfile->findOwnedTypes();
  REQUIRE(result.size() == 1);

  nwbfile->finalize();  // Good practice since we don't call stop recording, but
                        // not essential
  io->close();  // close the io
}

TEST_CASE("NWBFile::Spec", "[nwb]")
{
  std::string filename = getTestFilePath("testNWBFileSpec.nwb");
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);

  SECTION("the default values")
  {
    NWB::NWBFile::Spec spec;
    REQUIRE(spec.identifier.empty());
    REQUIRE(spec.sessionDescription == "a recording session");
    REQUIRE_FALSE(spec.sessionStartTime.has_value());
    REQUIRE_FALSE(spec.timestampsReferenceTime.has_value());
    REQUIRE_FALSE(spec.subject.has_value());
    REQUIRE_FALSE(spec.generalMetadata.has_value());
    // the identifier is required
    REQUIRE(spec.validate() == Status::Failure);
    REQUIRE(spec.withIdentifier(generateUuid()).validate() == Status::Success);
  }

  SECTION("invalid specs write nothing")
  {
    REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()) == Status::Failure);
    REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                    .withIdentifier(generateUuid())
                                    .withSessionStartTime("bad time"))
            == Status::Failure);
    // an invalid subject fails before the file structure is created
    REQUIRE(nwbfile->initialize(
                NWB::NWBFile::Spec()
                    .withIdentifier(generateUuid())
                    .withSubject(getTestSubjectSpec().withDateOfBirth("bad")))
            == Status::Failure);
    REQUIRE_FALSE(nwbfile->isInitialized());
    REQUIRE_FALSE(io->objectExists("/identifier"));
    REQUIRE_FALSE(io->objectExists("/general/subject"));
  }

  SECTION("the fields are written")
  {
    const std::string identifier = generateUuid();
    const std::string startTime = "2024-01-01T10:00:00.000000+00:00";
    const std::string referenceTime = "2024-01-01T10:00:05.000000+00:00";
    REQUIRE(nwbfile->initialize(
                NWB::NWBFile::Spec()
                    .withIdentifier(identifier)
                    .withSessionDescription("Test NWBFile::Spec")
                    .withSessionStartTime(startTime)
                    .withTimestampsReferenceTime(referenceTime)
                    .withSubject(getTestSubjectSpec())
                    .withGeneralMetadata(
                        NWB::NWBFile::GeneralMetadataSpec()
                            .withDataCollection("Test data collection")
                            .withLab("Test lab")))
            == Status::Success);
    REQUIRE(nwbfile->readIdentifier()->values().data
            == std::vector<std::string> {identifier});
    REQUIRE(nwbfile->readSessionDescription()->values().data
            == std::vector<std::string> {"Test NWBFile::Spec"});
    REQUIRE(nwbfile->readSessionStartTime()->values().data
            == std::vector<std::string> {startTime});
    REQUIRE(nwbfile->readTimestampsReferenceTime()->values().data
            == std::vector<std::string> {referenceTime});
    REQUIRE(io->objectExists("/general/data_collection"));
    REQUIRE(io->objectExists("/general/subject"));
    REQUIRE(nwbfile->readLab()->values().data
            == std::vector<std::string> {"Test lab"});
  }

  // Disable deprecation warnings to test the deprecated positional initialize
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)
#endif
  SECTION("the deprecated positional initialize forwards to the spec")
  {
    const std::string identifier = generateUuid();
    REQUIRE(nwbfile->initialize(identifier,
                                "Test deprecated initialize",
                                "",
                                "",
                                "",
                                getTestSubjectSpec())
            == Status::Success);
    REQUIRE(nwbfile->readIdentifier()->values().data
            == std::vector<std::string> {identifier});
    REQUIRE(nwbfile->readSessionDescription()->values().data
            == std::vector<std::string> {"Test deprecated initialize"});
    // empty strings mean "not set"
    REQUIRE_FALSE(io->objectExists("/general/data_collection"));
    REQUIRE(
        isISO8601Date(nwbfile->readSessionStartTime()->values().data.at(0)));
    REQUIRE(io->objectExists("/general/subject"));
  }

  SECTION("the deprecated positional dataCollection is general metadata")
  {
    REQUIRE(nwbfile->initialize(
                generateUuid(),
                "Test deprecated initialize",
                "Positional data collection",
                "",
                "",
                std::nullopt,
                NWB::NWBFile::GeneralMetadataSpec().withLab("Test lab"))
            == Status::Success);
    REQUIRE(nwbfile->readDataCollection()->values().data
            == std::vector<std::string> {"Positional data collection"});
    REQUIRE(nwbfile->readLab()->values().data
            == std::vector<std::string> {"Test lab"});
  }

  SECTION(
      "the general metadata takes precedence over the positional "
      "dataCollection")
  {
    REQUIRE(nwbfile->initialize(
                generateUuid(),
                "Test deprecated initialize",
                "Positional data collection",
                "",
                "",
                std::nullopt,
                NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                    "General data collection"))
            == Status::Success);
    REQUIRE(nwbfile->readDataCollection()->values().data
            == std::vector<std::string> {"General data collection"});
  }

  SECTION("the deprecated positional initialize requires an identifier")
  {
    REQUIRE(nwbfile->initialize("") == Status::Failure);
    REQUIRE_FALSE(nwbfile->isInitialized());
  }
#if defined(__clang__) || defined(__GNUC__)
#  pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#  pragma warning(pop)
#endif

  io->close();
}

TEST_CASE("setSessionStartTime and setTimestampsReferenceTime", "[nwb]")
{
  std::string filename = getTestFilePath("testSetReferenceTimes.nwb");
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(nwbfile->initialize(
              NWB::NWBFile::Spec()
                  .withIdentifier(generateUuid())
                  .withSessionDescription("Test setting the reference times")
                  .withSubject(getTestSubjectSpec()))
          == Status::Success);

  // e.g., time zero of the timestamps is known only once recording started
  REQUIRE(io->startRecording() == Status::Success);
  const std::string time =
      formatTime(std::chrono::system_clock::now() - std::chrono::seconds(2));
  REQUIRE(nwbfile->setTimestampsReferenceTime(time) == Status::Success);
  REQUIRE(nwbfile->setSessionStartTime(time) == Status::Success);
  // valid and shorter than the value written by initialize
  const std::string shorterTime = time.substr(0, 19) + "Z";
  REQUIRE(isISO8601Date(shorterTime));
  REQUIRE(nwbfile->setSessionStartTime(shorterTime) == Status::Success);

  // invalid times
  REQUIRE(nwbfile->setTimestampsReferenceTime("yesterday") == Status::Failure);
  // valid, but longer than the value written by initialize
  const std::string longerTime = time.substr(0, 26) + "0" + time.substr(26);
  REQUIRE(isISO8601Date(longerTime));
  REQUIRE(nwbfile->setSessionStartTime(longerTime) == Status::Failure);

  REQUIRE(io->stopRecording() == Status::Success);
  io->close();

  // the values read through the public getters are the values that were set,
  // without the padding of the fixed-length strings
  auto readio = std::make_shared<IO::HDF5::HDF5IO>(filename);
  readio->open(IO::FileMode::ReadOnly);
  auto readFile = NWB::NWBFile::create(readio);
  const std::string sessionStartTime =
      readFile->readSessionStartTime()->values().data[0];
  const std::string referenceTime =
      readFile->readTimestampsReferenceTime()->values().data[0];
  REQUIRE(sessionStartTime == shorterTime);
  REQUIRE(isISO8601Date(sessionStartTime));
  REQUIRE(referenceTime == time);
  REQUIRE(isISO8601Date(referenceTime));
  readio->close();
}

TEST_CASE("initialize with an empty session description", "[nwb]")
{
  const std::string filename =
      getTestFilePath("testInitializeEmptySessionDescription.nwb");
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                  .withIdentifier(generateUuid())
                                  .withSessionDescription("")
                                  .withSubject(getTestSubjectSpec()))
          == Status::Success);
  auto description = nwbfile->readSessionDescription()->values().data;
  REQUIRE(description.size() == 1);
  REQUIRE(description[0].empty());
  io->close();
}

TEST_CASE("initialize fails if a required dataset can't be created", "[nwb]")
{
  // The file is not a valid NWB file, so it uses the .h5 extension to exclude
  // it from the NWB validation of the test files
  const std::string filename =
      getTestFilePath("testInitializeRequiredDatasetFails.h5");
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  // A dataset at the path of the required /session_description (the file has
  // no groups yet, so it is still considered uninitialized)
  REQUIRE(io->createStringDataSet("/session_description", "existing")
          == Status::Success);
  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                  .withIdentifier(generateUuid())
                                  .withSessionDescription("a recording session")
                                  .withSubject(getTestSubjectSpec()))
          == Status::Failure);
  io->close();
}

TEST_CASE("initialize preserves existing subject metadata", "[nwb]")
{
  const std::string filename =
      getTestFilePath("testInitializeExistingSubject.nwb");
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();

  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(
      nwbfile->initialize(NWB::NWBFile::Spec().withIdentifier(generateUuid()))
      == Status::Success);

  auto existingSubjectSpec = getTestSubjectSpec();
  existingSubjectSpec.subjectId = "existing-subject";
  auto subject = NWB::Subject::create("/general/subject", io);
  REQUIRE(subject->initialize(existingSubjectSpec) == Status::Success);

  REQUIRE(nwbfile->initialize(
              NWB::NWBFile::Spec()
                  .withIdentifier(generateUuid())
                  .withSessionDescription("Test initialized NWB file")
                  .withSessionStartTime(getCurrentTime())
                  .withTimestampsReferenceTime(getCurrentTime())
                  .withSubject(getTestSubjectSpec())
                  .withGeneralMetadata(
                      NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                          "Test data collection")))
          == Status::Success);
  REQUIRE(subject->readSubjectId()->values().data
          == std::vector<std::string> {"existing-subject"});
}

TEST_CASE("initialize with general metadata", "[nwb]")
{
  const std::string filename = getTestFilePath("testGeneralMetadata.nwb");
  NWB::NWBFile::GeneralMetadataSpec spec;
  spec.withDataCollection("Test data collection")
      .withExperimentDescription("Test experiment")
      .withExperimenter({"Last, First", "Other, Person"})
      .withInstitution("Test institution")
      .withKeywords({"test", "general metadata"})
      .withLab("Test lab")
      .withNotes("Test notes")
      .withPharmacology("none")
      .withProtocol("IACUC-1")
      .withRelatedPublications({"doi:10.1000/test"})
      .withSessionId("session-1")
      .withSlices("none")
      .withSourceScript("https://github.com/NeurodataWithoutBorders/aqnwb")
      .withSourceScriptFileName("testNWBFile.cpp")
      .withStimulusNotes("no stimulus")
      .withSurgery("none")
      .withVirus("none")
      .withWasGeneratedBy({{"aqnwb", "0.4.0"}, {"test", "1.0"}});

  SECTION("all fields are written and can be read back")
  {
    auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    io->open();
    auto nwbfile = NWB::NWBFile::create(io);
    REQUIRE(
        nwbfile->initialize(NWB::NWBFile::Spec()
                                .withIdentifier(generateUuid())
                                .withSessionDescription("Test general metadata")
                                .withSubject(getTestSubjectSpec())
                                .withGeneralMetadata(spec))
        == Status::Success);
    io->close();

    auto readio = std::make_shared<IO::HDF5::HDF5IO>(filename);
    readio->open(IO::FileMode::ReadOnly);
    auto readFile = NWB::NWBFile::create(readio);
    using Strings = std::vector<std::string>;
    REQUIRE(readFile->readDataCollection()->values().data
            == Strings {"Test data collection"});
    REQUIRE(readFile->readExperimentDescription()->values().data
            == Strings {"Test experiment"});
    REQUIRE(readFile->readExperimenter()->values().data
            == Strings {"Last, First", "Other, Person"});
    REQUIRE(readFile->readInstitution()->values().data
            == Strings {"Test institution"});
    REQUIRE(readFile->readKeywords()->values().data
            == Strings {"test", "general metadata"});
    REQUIRE(readFile->readLab()->values().data == Strings {"Test lab"});
    REQUIRE(readFile->readNotes()->values().data == Strings {"Test notes"});
    REQUIRE(readFile->readPharmacology()->values().data == Strings {"none"});
    REQUIRE(readFile->readProtocol()->values().data == Strings {"IACUC-1"});
    REQUIRE(readFile->readRelatedPublications()->values().data
            == Strings {"doi:10.1000/test"});
    REQUIRE(readFile->readSessionId()->values().data == Strings {"session-1"});
    REQUIRE(readFile->readSlices()->values().data == Strings {"none"});
    REQUIRE(readFile->readSourceScript()->values().data
            == Strings {"https://github.com/NeurodataWithoutBorders/aqnwb"});
    REQUIRE(readFile->readSourceScriptFileName()->values().data
            == Strings {"testNWBFile.cpp"});
    REQUIRE(readFile->readStimulusNotes()->values().data
            == Strings {"no stimulus"});
    REQUIRE(readFile->readSurgery()->values().data == Strings {"none"});
    REQUIRE(readFile->readVirus()->values().data == Strings {"none"});
    auto wasGeneratedBy = readFile->readWasGeneratedBy()->values();
    REQUIRE(wasGeneratedBy.shape == SizeArray {2, 2});
    REQUIRE(wasGeneratedBy.data == Strings {"aqnwb", "0.4.0", "test", "1.0"});
    readio->close();
  }

  SECTION("existing datasets are not changed")
  {
    auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    io->open();
    auto nwbfile = NWB::NWBFile::create(io);
    REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                    .withIdentifier(generateUuid())
                                    .withSessionDescription("Test")
                                    .withSubject(getTestSubjectSpec()))
            == Status::Success);
    REQUIRE(io->createStringDataSet("/general/lab", "Existing lab")
            == Status::Success);
    REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                    .withIdentifier(generateUuid())
                                    .withSessionDescription("")
                                    .withGeneralMetadata(spec))
            == Status::Success);
    REQUIRE(nwbfile->readLab()->values().data
            == std::vector<std::string> {"Existing lab"});
    REQUIRE(nwbfile->readInstitution()->values().data
            == std::vector<std::string> {"Test institution"});
    io->close();
  }

  SECTION("sourceScript requires sourceScriptFileName")
  {
    auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    io->open();
    auto nwbfile = NWB::NWBFile::create(io);
    NWB::NWBFile::GeneralMetadataSpec invalid;
    invalid.withSourceScript("script.py");
    REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                    .withIdentifier(generateUuid())
                                    .withSessionDescription("Test")
                                    .withSubject(getTestSubjectSpec())
                                    .withGeneralMetadata(invalid))
            == Status::Failure);
    // the spec is checked before anything is written
    REQUIRE_FALSE(nwbfile->isInitialized());
    REQUIRE_FALSE(io->objectExists("/general/source_script"));
    io->close();
  }

  SECTION("fails after recording started")
  {
    auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
    io->open();
    auto nwbfile = NWB::NWBFile::create(io);
    REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                    .withIdentifier(generateUuid())
                                    .withSessionDescription("Test")
                                    .withSubject(getTestSubjectSpec()))
            == Status::Success);
    REQUIRE(io->startRecording() == Status::Success);
    REQUIRE(nwbfile->initialize(NWB::NWBFile::Spec()
                                    .withIdentifier(generateUuid())
                                    .withSessionDescription("")
                                    .withGeneralMetadata(spec))
            == Status::Failure);
    REQUIRE(io->stopRecording() == Status::Success);
    io->close();
  }
}

TEST_CASE("initialize fails when Subject has an incompatible cached type",
          "[nwb]")
{
  const std::string filename =
      getTestFilePath("testInitializeIncompatibleCachedSubject.h5");
  auto io = std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();

  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(
      nwbfile->initialize(NWB::NWBFile::Spec().withIdentifier(generateUuid()))
      == Status::Success);

  auto incompatibleSubject = NWB::DynamicTable::create("/general/subject", io);
  REQUIRE(incompatibleSubject != nullptr);
  REQUIRE_FALSE(io->objectExists("/general/subject"));

  REQUIRE(nwbfile->initialize(
              NWB::NWBFile::Spec()
                  .withIdentifier(generateUuid())
                  .withSessionDescription("Test initialized NWB file")
                  .withSessionStartTime(getCurrentTime())
                  .withTimestampsReferenceTime(getCurrentTime())
                  .withSubject(getTestSubjectSpec())
                  .withGeneralMetadata(
                      NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                          "Test data collection")))
          == Status::Failure);

  io->close();
}

TEST_CASE("createTimeIntervalsTables", "[nwb]")
{
  std::string filename = getTestFilePath("createTimeIntervalsTables.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  REQUIRE(nwbfile->initialize(
              NWB::NWBFile::Spec()
                  .withIdentifier(generateUuid())
                  .withSessionDescription("Test initialized NWB file")
                  .withSessionStartTime(getCurrentTime())
                  .withTimestampsReferenceTime(getCurrentTime())
                  .withSubject(getTestSubjectSpec())
                  .withGeneralMetadata(
                      NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                          "Test data collection")))
          == Status::Success);

  // Verify intervals group does not exist initially
  REQUIRE(io->objectExists("/intervals") == false);

  // create the Epochs Table
  auto epochsTable = nwbfile->createEpochs(true, 50);
  REQUIRE(epochsTable != nullptr);
  REQUIRE(epochsTable->getName() == "epochs");

  // Verify intervals group was created
  REQUIRE(io->objectExists("/intervals") == true);
  REQUIRE(epochsTable->readDescription()->values().data[0] == "Time intervals marking coarse-grained experimental phases or subdivisions of a recording session, such as baseline, task, rest, or sleep stage");

  // create the Trials Table
  auto trialsTable = nwbfile->createTrials(true, 50);
  REQUIRE(trialsTable != nullptr);
  REQUIRE(trialsTable->getName() == "trials");
  REQUIRE(trialsTable->readDescription()->values().data[0] == "Time intervals corresponding to repeated experimental units with consistent structure, such as individual stimulus-response-reward cycles.");

  // create the Invalid Times Table
  auto invalidTimesTable = nwbfile->createInvalidTimes(true, 50);
  REQUIRE(invalidTimesTable != nullptr);
  REQUIRE(invalidTimesTable->getName() == "invalid_times");
  REQUIRE(invalidTimesTable->readDescription()->values().data[0]
          == "Time intervals that should be removed from analysis");

  // create a custom TimeIntervals Table
  auto customTable =
      nwbfile->createTimeIntervals("custom_intervals", "test custom", true, 50);
  REQUIRE(customTable != nullptr);
  REQUIRE(customTable->getName() == "custom_intervals");
  REQUIRE(customTable->readDescription()->values().data[0] == "test custom");

  // test readTimeIntervals
  auto readCustomTable = nwbfile->readTimeIntervals("custom_intervals");
  REQUIRE(readCustomTable != nullptr);
  REQUIRE(readCustomTable->getName() == "custom_intervals");
  REQUIRE(readCustomTable->readDescription()->values().data[0]
          == "test custom");

  // create a custom TimeIntervals Table with post initialization
  auto customTimeIntervals =
      nwbfile->createTimeIntervalsInstance("custom_intervals2");
  REQUIRE(customTimeIntervals != nullptr);
  Status customTimeIntervalsInitStatus = customTimeIntervals->initialize(
      NWB::TimeIntervals::Spec().withDescription("no description"));
  REQUIRE(customTimeIntervalsInitStatus == Status::Success);
  REQUIRE(customTimeIntervals->getName() == "custom_intervals2");

  // test readTimeIntervals for the table created with specs
  auto readCustomTimeIntervals =
      nwbfile->readTimeIntervals("custom_intervals2");
  REQUIRE(readCustomTimeIntervals != nullptr);
  REQUIRE(readCustomTimeIntervals->getName() == "custom_intervals2");
  REQUIRE(readCustomTimeIntervals->readDescription()->values().data[0]
          == "no description");

  // Write some data to the epochs table
  io->startRecording();

  AQNWB::Types::RowData row1 = {
      {"start_time", 1.0f}, {"stop_time", 2.0f}, {"tags", std::string("tag1")}};
  AQNWB::Types::RowData row2 = {
      {"start_time", 2.5f}, {"stop_time", 3.5f}, {"tags", std::string("tag2")}};

  REQUIRE(epochsTable->addRow(row1) == Status::Success);
  REQUIRE(epochsTable->addRow(row2) == Status::Success);

  // Write some data to the trials table
  AQNWB::Types::RowData trialRow = {{"start_time", 1.0f},
                                    {"stop_time", 2.0f},
                                    {"tags", std::string("trial1")}};
  REQUIRE(trialsTable->addRow(trialRow) == Status::Success);

  // Write some data to the invalid times table
  AQNWB::Types::RowData invalidTimeRow = {{"start_time", 1.0f},
                                          {"stop_time", 2.0f},
                                          {"tags", std::string("invalid1")}};
  REQUIRE(invalidTimesTable->addRow(invalidTimeRow) == Status::Success);

  // Write some data to the custom intervals table
  AQNWB::Types::RowData customRow = {{"start_time", 1.0f},
                                     {"stop_time", 2.0f},
                                     {"tags", std::string("custom1")}};
  REQUIRE(customTable->addRow(customRow) == Status::Success);

  // Write some data to the custom intervals table with specs
  AQNWB::Types::RowData customRow2 = {{"start_time", 1.0f},
                                      {"stop_time", 2.0f}};
  REQUIRE(customTimeIntervals->addRow(customRow2) == Status::Success);

  io->stopRecording();
  io->close();
}

TEST_CASE("createEventsTable with full initialization", "[nwb]")
{
  std::string filename = getTestFilePath("createEventsTable.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  Status fileStatus = nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test initialized NWB file")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));
  REQUIRE(fileStatus == Status::Success);

  // Verify events group does not exist initially
  REQUIRE(io->objectExists("/events") == false);

  // create the Events Table
  auto eventsTable = nwbfile->createEventsTable("test_events",
                                                "test description",
                                                "test source",
                                                0.001f,
                                                false,
                                                std::nullopt,
                                                true,
                                                50);
  REQUIRE(eventsTable != nullptr);
  REQUIRE(eventsTable->getName() == "test_events");

  // Verify events group was created
  REQUIRE(io->objectExists("/events") == true);
  REQUIRE(eventsTable->readDescription()->values().data[0]
          == "test description");
  REQUIRE(eventsTable->readSourceDescription()->values().data[0]
          == "test source");
  REQUIRE(eventsTable->readTimestampColumn()->readResolution()->values().data[0]
          == Catch::Approx(0.001f));
  REQUIRE(eventsTable->readDurationColumn()
          == nullptr);  // duration column should not exist
  REQUIRE(eventsTable->readAnnotationColumn()
          != nullptr);  // annotation column should exist

  // Write some data to the table
  io->startRecording();

  std::vector<float> timestamps = {1.0f, 2.0f, 3.0f};
  std::vector<std::string> annotations = {"event1", "event2", "event3"};
  std::vector<int> ids = {1, 2, 3};

  SizeArray dataShape = {timestamps.size()};
  SizeArray positionOffset = {0};

  auto timestampColumn = eventsTable->readTimestampColumn();
  timestampColumn->recordData()->writeDataBlock(
      dataShape, positionOffset, BaseDataType::F32, timestamps.data());

  auto annotationColumn = eventsTable->readAnnotationColumn();
  annotationColumn->recordData()->writeDataBlock(
      dataShape, positionOffset, BaseDataType::V_STR, annotations);

  eventsTable->setRowIDs(ids);

  io->stopRecording();
  io->close();
}

TEST_CASE("createEventsTableInstance with post initialization", "[nwb]")
{
  std::string filename = getTestFilePath("createEventsTablePostInit.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  Status fileStatus = nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test initialized NWB file")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));
  REQUIRE(fileStatus == Status::Success);

  // create the Events Table
  auto eventsTable = nwbfile->createEventsTableInstance("test_events");
  REQUIRE(eventsTable != nullptr);
  std::string description = "Test events table";
  std::string sourceDescription = "Test source description";
  float timestampResolution = 1.0f / 30000.0f;
  std::optional<float> durationResolution = std::nullopt;  // no duration column
  auto specs = NWB::EventsTable::createDefaultColumnSpecs(
      timestampResolution, false, durationResolution, true, 100);
  Status initStatus =
      eventsTable->initialize(NWB::EventsTable::Spec()
                                  .withDescription(description)
                                  .withSourceDescription(sourceDescription)
                                  .withColumns(specs));
  REQUIRE(initStatus == Status::Success);
  REQUIRE(eventsTable->getName() == "test_events");
  REQUIRE(eventsTable->readDescription()->values().data[0] == description);
  REQUIRE(eventsTable->readSourceDescription()->values().data[0]
          == sourceDescription);
  REQUIRE(eventsTable->readTimestampColumn()->readResolution()->values().data[0]
          == Catch::Approx(timestampResolution));
  REQUIRE(eventsTable->readDurationColumn()
          == nullptr);  // duration column should not exist
  REQUIRE(eventsTable->readAnnotationColumn()
          != nullptr);  // annotation column should exist

  // Write some data to the table
  io->startRecording();

  std::vector<float> timestamps = {1.0f, 2.0f, 3.0f};
  std::vector<std::string> annotations = {"event1", "event2", "event3"};
  std::vector<int> ids = {1, 2, 3};

  SizeArray dataShape = {timestamps.size()};
  SizeArray positionOffset = {0};

  auto timestampColumn = eventsTable->readTimestampColumn();
  timestampColumn->recordData()->writeDataBlock(
      dataShape, positionOffset, BaseDataType::F32, timestamps.data());

  auto annotationColumn = eventsTable->readAnnotationColumn();
  annotationColumn->recordData()->writeDataBlock(
      dataShape, positionOffset, BaseDataType::V_STR, annotations);

  eventsTable->setRowIDs(ids);

  io->stopRecording();
  io->close();

  // Reopen the file and verify that the data was written correctly
  std::shared_ptr<IO::HDF5::HDF5IO> readio =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  readio->open();
  auto readnwbfile = NWB::NWBFile::create(readio);
  REQUIRE(readnwbfile != nullptr);
  auto readEventsTable = readnwbfile->readEventsTable("test_events");
  REQUIRE(readEventsTable != nullptr);
  REQUIRE(readEventsTable->readDescription()->values().data[0] == description);
  REQUIRE(readEventsTable->readSourceDescription()->values().data[0]
          == sourceDescription);
  REQUIRE(
      readEventsTable->readTimestampColumn()->readResolution()->values().data[0]
      == Catch::Approx(timestampResolution));
  REQUIRE(readEventsTable->readDurationColumn()
          == nullptr);  // duration column should not exist
  REQUIRE(readEventsTable->readAnnotationColumn()
          != nullptr);  // annotation column should exist
}

TEST_CASE("createElectrodesTable", "[nwb]")
{
  std::string filename = getTestFilePath("createElectrodesTable.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test electrodes table")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));

  // create the Electrodes Table
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(1, 2);
  auto electrodesTable = nwbfile->createElectrodesTable(mockArrays, true, 50);
  REQUIRE(electrodesTable != nullptr);

  // Verify chunk size
  auto chunking = io->getStorageObjectChunking(
      "/general/extracellular_ephys/electrodes/id");
  REQUIRE(chunking.size() == 1);
  REQUIRE(chunking[0] == 50);
}

TEST_CASE("createElectricalSeriesWithSubsetOfElectrodes", "[nwb]")
{
  std::string filename =
      getTestFilePath("createElectricalSeriesWithSubset.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test electrical series subset")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));

  // Create electrode table with full set of electrodes (4 channels)
  std::vector<Types::ChannelVector> allElectrodes = getMockChannelArrays(4, 1);
  auto electrodesTable = nwbfile->createElectrodesTable(allElectrodes);
  REQUIRE(electrodesTable != nullptr);
  electrodesTable->finalize();  // finalize to write to file

  // Create electrical series with subset of electrodes (2 channels)
  SizeType numChannels = 2;
  std::vector<Types::ChannelVector> recordingElectrodes =
      getMockChannelArrays(numChannels, 1);
  std::vector<std::string> recordingNames =
      getMockChannelArrayNames("esdata", 1);
  auto recordingObjects = io->getRecordingObjects();
  std::vector<SizeType> containerIndices = {};
  Status resultCreateES = nwbfile->createElectricalSeries(
      recordingElectrodes, recordingNames, BaseDataType::F32, containerIndices);
  REQUIRE(resultCreateES == Status::Success);

  // Write some test data to verify recording works
  Status resultStart = io->startRecording();
  REQUIRE(resultStart == Status::Success);

  std::vector<float> mockData = {1.0f, 2.0f, 3.0f};
  std::vector<double> mockTimestamps = {0.1, 0.2, 0.4};

  for (size_t i = 0; i < recordingElectrodes.size(); ++i) {
    for (size_t j = 0; j < recordingElectrodes[i].size(); ++j) {
      IO::writeElectricalSeriesData(recordingObjects,
                                    containerIndices[0],
                                    recordingElectrodes[i][j],
                                    mockData.size(),
                                    mockData.data(),
                                    mockTimestamps.data());
    }
  }

  io->stopRecording();
}

TEST_CASE("createElectricalSeriesFailsWithoutElectrodesTable", "[nwb]")
{
  std::string filename = getTestFilePath("createElectricalSeriesNoTable.h5");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test multiple ecephys datasets")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));

  // Attempt to create electrical series without creating electrodes table first
  std::vector<Types::ChannelVector> recordingElectrodes =
      getMockChannelArrays(1, 2);
  std::vector<std::string> recordingNames =
      getMockChannelArrayNames("esdata", 1);
  std::vector<SizeType> containerIndices = {};
  Status resultCreateES = nwbfile->createElectricalSeries(
      recordingElectrodes, recordingNames, BaseDataType::F32, containerIndices);
  REQUIRE(resultCreateES == Status::Failure);

  nwbfile->finalize();  // Good practice since we don't call stop recording, but
                        // not essential
  io->close();
}

TEST_CASE("createElectricalSeriesFailsWithOutOfRangeIndices", "[nwb]")
{
  std::string filename = getTestFilePath("createElectricalSeriesOutOfRange.h5");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test annotation series")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));

  // Create electrode table with 2 channels
  std::vector<Types::ChannelVector> tableElectrodes =
      getMockChannelArrays(2, 1);
  auto electrodesTable = nwbfile->createElectrodesTable(tableElectrodes);
  REQUIRE(electrodesTable != nullptr);

  // Attempt to create electrical series with channels having higher indices
  // Create mock channels with global indices > 1 (out of range of table)
  std::vector<Types::ChannelVector> recordingElectrodes =
      getMockChannelArrays(4, 1);

  std::vector<std::string> recordingNames =
      getMockChannelArrayNames("esdata", 1);
  std::vector<SizeType> containerIndices = {};
  Status resultCreateES = nwbfile->createElectricalSeries(
      recordingElectrodes, recordingNames, BaseDataType::F32, containerIndices);
  REQUIRE(resultCreateES == Status::Failure);
}

TEST_CASE("createElectricalSeries", "[nwb]")
{
  std::string filename = getTestFilePath("createElectricalSeries.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  AQNWB::NWB::Subject::Spec subjectSpec;
  subjectSpec.subjectId = "mouse001";
  subjectSpec.species = "Mus musculus";
  subjectSpec.sex = "M";
  subjectSpec.age = "P90D";
  subjectSpec.description = "Wild type mouse used for electrophysiology study";
  std::string currentTime = getCurrentTime();
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("a recording session")
          .withSessionStartTime(currentTime)
          .withTimestampsReferenceTime(currentTime)
          .withSubject(subjectSpec)
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "data collection info")));

  // create the Electrodes Table
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays();
  auto electrodesTable = nwbfile->createElectrodesTable(mockArrays);
  REQUIRE(electrodesTable != nullptr);

  // create Electrical Series
  std::vector<std::string> mockChannelNames =
      getMockChannelArrayNames("esdata");
  auto recordingObjects = io->getRecordingObjects();
  std::vector<SizeType> containerIndices = {};
  Status resultCreate = nwbfile->createElectricalSeries(
      mockArrays, mockChannelNames, BaseDataType::F32, containerIndices);
  REQUIRE(resultCreate == Status::Success);

  // start recording
  Status resultStart = io->startRecording();
  REQUIRE(resultStart == Status::Success);

  // write timeseries data
  std::vector<float> mockData = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f};
  std::vector<double> mockTimestamps = {0.1, 0.3, 0.4, 0.5, 0.8};
  SizeArray positionOffset = {0, 0};
  SizeArray dataShape = {mockData.size(), 0};

  auto ts0 = std::dynamic_pointer_cast<NWB::TimeSeries>(
      recordingObjects->getRecordingObject(containerIndices[0]));
  ts0->writeData(
      dataShape, positionOffset, mockData.data(), mockTimestamps.data());
  auto ts1 = std::dynamic_pointer_cast<NWB::TimeSeries>(
      recordingObjects->getRecordingObject(containerIndices[1]));
  ts1->writeData(
      dataShape, positionOffset, mockData.data(), mockTimestamps.data());

  io->flush();

  // test searching for all NWBFile objects
  std::unordered_set<std::string> typesToSearch = {"core::NWBFile"};
  std::unordered_map<std::string, std::string> found_types =
      io->findTypes("/", typesToSearch, IO::SearchMode::CONTINUE_ON_TYPE);
  REQUIRE(found_types.size() == 1);  // We should have a single NWBFile

  // test searching for all ElectricalSeries objects
  std::unordered_set<std::string> typesToSearch2 = {"core::ElectricalSeries"};
  std::unordered_map<std::string, std::string> found_types2 =
      io->findTypes("/", typesToSearch2, IO::SearchMode::CONTINUE_ON_TYPE);
  REQUIRE(found_types2.size() == 2);  // We should have esdata1 and esdata2
  for (const auto& pair : found_types2) {
    // only ElectricalSeries should be found
    REQUIRE(pair.second == "core::ElectricalSeries");
    // only esdata1 or esdata2 should be in the list
    REQUIRE(((pair.first == "/acquisition/esdata1")
             || (pair.first == "/acquisition/esdata0")));
  }

  // Check that we can find all the types that we created
  // - /general/subject : core::Subject (created by default in initialize)
  // - /general/extracellular_ephys/array0 : core::ElectrodeGroup
  // - /general/devices/array1 : core::Device
  // - /general/extracellular_ephys/electrodes : core::DynamicTable
  // - /acquisition/esdata1 : core::ElectricalSeries
  // - /general/devices/array0 : core::Device
  // - /general/extracellular_ephys/array1 : core::ElectrodeGroup
  // - /acquisition/esdata0 : core::ElectricalSeries
  auto result = nwbfile->findOwnedTypes();
  REQUIRE(result.size() == 8);

  // finalize the nwb file
  io->stopRecording();
}

TEST_CASE("createMultipleEcephysDatasets", "[nwb]")
{
  std::string filename = getTestFilePath("createESandSES.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<HDF5::HDF5IO> io = std::make_shared<HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = AQNWB::NWB::NWBFile::create(io);
  auto currentTime = getCurrentTime();
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("a recording session")
          .withSessionStartTime(currentTime)
          .withTimestampsReferenceTime(currentTime)
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "data collection info")));

  // create ElectrodesTable
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(2, 2);
  auto electrodesTable = nwbfile->createElectrodesTable(mockArrays);
  REQUIRE(electrodesTable != nullptr);

  // create Electrical Series
  std::vector<std::string> mockChannelNames =
      getMockChannelArrayNames("esdata");
  auto recordingObjects = io->getRecordingObjects();
  std::vector<SizeType> containerIndices = {};
  Status resultCreateES = nwbfile->createElectricalSeries(
      mockArrays, mockChannelNames, BaseDataType::F32, containerIndices);
  REQUIRE(resultCreateES == Status::Success);

  // create SpikeEventSeries
  SizeType numSamples = 5;
  std::vector<std::string> mockSpikeChannelNames =
      getMockChannelArrayNames("spikedata");
  Status resultCreateSES =
      nwbfile->createSpikeEventSeries(mockArrays,
                                      mockSpikeChannelNames,
                                      BaseDataType::F32,
                                      containerIndices,
                                      numSamples);
  REQUIRE(resultCreateSES == Status::Success);

  // start recording
  Status resultStart = io->startRecording();
  REQUIRE(resultStart == Status::Success);

  // write electrical series data
  std::vector<float> mockData = {
      1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f};
  std::vector<double> mockTimestamps = {
      0.1, 0.3, 0.4, 0.5, 0.8, 0.9, 1.0, 1.1, 1.2, 1.3};
  SizeArray positionOffset = {0, 0};
  SizeArray dataShape = {mockData.size(), 0};

  auto ts0 = std::dynamic_pointer_cast<NWB::TimeSeries>(
      recordingObjects->getRecordingObject(containerIndices[0]));
  ts0->writeData(
      dataShape, positionOffset, mockData.data(), mockTimestamps.data());
  auto ts1 = std::dynamic_pointer_cast<NWB::TimeSeries>(
      recordingObjects->getRecordingObject(containerIndices[1]));
  ts1->writeData(
      dataShape, positionOffset, mockData.data(), mockTimestamps.data());

  // write spike event series data
  SizeType numEvents = 10;
  auto ses0 = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
      recordingObjects->getRecordingObject(containerIndices[2]));
  auto ses1 = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
      recordingObjects->getRecordingObject(containerIndices[3]));
  for (SizeType i = 0; i < numEvents; ++i) {
    ses0->writeSpike(
        numSamples, mockArrays.size(), mockData.data(), &mockTimestamps[i]);
    ses1->writeSpike(
        numSamples, mockArrays.size(), mockData.data(), &mockTimestamps[i]);
  }

  io->stopRecording();
}

TEST_CASE("createSpikeEventSeries chunking", "[nwb]")
{
  std::string filename = getTestFilePath("createSESChunking.nwb");

  std::shared_ptr<HDF5::HDF5IO> io = std::make_shared<HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = AQNWB::NWB::NWBFile::create(io);
  auto currentTime = getCurrentTime();
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("a recording session")
          .withSessionStartTime(currentTime)
          .withTimestampsReferenceTime(currentTime)
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "data collection info")));

  // a 4-channel (tetrode) and a single-channel electrode. Float data is used
  // since the chunking is independent of the data type.
  std::vector<Types::ChannelVector> arrays = {
      {Channel("ch0", "array0", 0, 0, 0),
       Channel("ch1", "array0", 0, 1, 1),
       Channel("ch2", "array0", 0, 2, 2),
       Channel("ch3", "array0", 0, 3, 3)},
      {Channel("ch0", "array1", 1, 0, 4)}};
  REQUIRE(nwbfile->createElectrodesTable(arrays) != nullptr);
  auto recordingObjects = io->getRecordingObjects();
  const SizeType numSamples = 40;
  std::vector<SizeType> containerIndices = {};

  // numSamples is required
  REQUIRE(
      nwbfile->createSpikeEventSeries(
          arrays, {"tetrode", "single"}, BaseDataType::F32, containerIndices, 0)
      == Status::Failure);
  REQUIRE(containerIndices.empty());

  // fixed waveform size and whole-event chunks of about 32 KiB
  REQUIRE(nwbfile->createSpikeEventSeries(arrays,
                                          {"tetrode", "single"},
                                          BaseDataType::F32,
                                          containerIndices,
                                          numSamples)
          == Status::Success);
  auto tetrode = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
      recordingObjects->getRecordingObject(containerIndices[0]));
  auto single = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
      recordingObjects->getRecordingObject(containerIndices[1]));
  REQUIRE(tetrode != nullptr);
  REQUIRE(single != nullptr);
  std::string tetrodeData = tetrode->getPath() + "/data";
  std::string singleData = single->getPath() + "/data";
  REQUIRE(io->getStorageObjectShape(tetrodeData)
          == SizeArray {0, 4, numSamples});
  // 32768 bytes / (4 channels * 40 samples * 4 bytes) = 51 events
  REQUIRE(io->getStorageObjectChunking(tetrodeData)
          == SizeArray {51, 4, numSamples});
  REQUIRE(io->getStorageObjectShape(singleData) == SizeArray {0, numSamples});
  // 32768 bytes / (40 samples * 4 bytes) = 204 events
  REQUIRE(io->getStorageObjectChunking(singleData)
          == SizeArray {204, numSamples});

  // events larger than the target chunk size are chunked one event at a time
  const SizeType numSamplesLong = 10000;
  REQUIRE(nwbfile->createSpikeEventSeries({arrays[0]},
                                          {"long"},
                                          BaseDataType::F32,
                                          containerIndices,
                                          numSamplesLong)
          == Status::Success);
  auto longEvents = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
      recordingObjects->getRecordingObject(containerIndices[2]));
  REQUIRE(longEvents != nullptr);
  REQUIRE(io->getStorageObjectChunking(longEvents->getPath() + "/data")
          == SizeArray {1, 4, numSamplesLong});

  // write spikes and check that the datasets grow along the event dimension
  REQUIRE(io->startRecording() == Status::Success);
  std::vector<float> tetrodeSpike(4 * numSamples, 1.0f);
  std::vector<float> singleSpike(numSamples, 2.0f);
  std::vector<float> longSpike(4 * numSamplesLong, 3.0f);
  const std::vector<double> timestamps = {0.1, 0.35, 0.9, 1.2};  // irregular
  for (double timestamp : timestamps) {
    REQUIRE(tetrode->writeSpike(numSamples, 4, tetrodeSpike.data(), &timestamp)
            == Status::Success);
    REQUIRE(single->writeSpike(numSamples, 1, singleSpike.data(), &timestamp)
            == Status::Success);
    REQUIRE(
        longEvents->writeSpike(numSamplesLong, 4, longSpike.data(), &timestamp)
        == Status::Success);
  }
  REQUIRE(io->flush() == Status::Success);
  REQUIRE(io->getStorageObjectShape(tetrodeData)
          == SizeArray {timestamps.size(), 4, numSamples});
  REQUIRE(io->getStorageObjectShape(singleData)
          == SizeArray {timestamps.size(), numSamples});
  REQUIRE(io->getStorageObjectShape(longEvents->getPath() + "/data")
          == SizeArray {timestamps.size(), 4, numSamplesLong});
  io->stopRecording();
}

TEST_CASE("createSpikeEventSeries chunking of array-valued types", "[nwb]")
{
  // Array-valued types are not valid for SpikeEventSeries data in NWB, so the
  // file uses the .h5 extension to exclude it from the NWB validation of the
  // test files
  std::string filename = getTestFilePath("createSESChunkingArrayType.h5");

  std::shared_ptr<HDF5::HDF5IO> io = std::make_shared<HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = AQNWB::NWB::NWBFile::create(io);
  auto currentTime = getCurrentTime();
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("a recording session")
          .withSessionStartTime(currentTime)
          .withTimestampsReferenceTime(currentTime)
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "data collection info")));

  std::vector<Types::ChannelVector> arrays = {
      {Channel("ch0", "array0", 0, 0, 0),
       Channel("ch1", "array0", 0, 1, 1),
       Channel("ch2", "array0", 0, 2, 2),
       Channel("ch3", "array0", 0, 3, 3)}};
  REQUIRE(nwbfile->createElectrodesTable(arrays) != nullptr);
  auto recordingObjects = io->getRecordingObjects();
  const SizeType numSamples = 40;

  // int16 with typeSize 5 is stored as an array of 5 values per element:
  // 32768 bytes / (4 channels * 40 samples * 5 * 2 bytes) = 20 events
  std::vector<SizeType> containerIndices = {};
  REQUIRE(nwbfile->createSpikeEventSeries(arrays,
                                          {"int16array"},
                                          BaseDataType(BaseDataType::T_I16, 5),
                                          containerIndices,
                                          numSamples)
          == Status::Success);
  auto ses = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
      recordingObjects->getRecordingObject(containerIndices[0]));
  REQUIRE(ses != nullptr);
  REQUIRE(io->getStorageObjectChunking(ses->getPath() + "/data")
          == SizeArray {20, 4, numSamples});

  // the same for float32 with typeSize 3:
  // 32768 bytes / (4 channels * 40 samples * 3 * 4 bytes) = 17 events
  REQUIRE(nwbfile->createSpikeEventSeries(arrays,
                                          {"float32array"},
                                          BaseDataType(BaseDataType::T_F32, 3),
                                          containerIndices,
                                          numSamples)
          == Status::Success);
  auto sesFloat = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
      recordingObjects->getRecordingObject(containerIndices[1]));
  REQUIRE(sesFloat != nullptr);
  REQUIRE(io->getStorageObjectChunking(sesFloat->getPath() + "/data")
          == SizeArray {17, 4, numSamples});
  io->close();
}

TEST_CASE("createSpikeEventSeries conversion", "[nwb]")
{
  std::string filename = getTestFilePath("createSESConversion.nwb");

  std::shared_ptr<HDF5::HDF5IO> io = std::make_shared<HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = AQNWB::NWB::NWBFile::create(io);
  auto currentTime = getCurrentTime();
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("a recording session")
          .withSessionStartTime(currentTime)
          .withTimestampsReferenceTime(currentTime)
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "data collection info")));

  const float bitVoltsA = 0.195f;
  const float bitVoltsB = 0.5f;
  std::vector<Types::ChannelVector> arrays = {
      {Channel("ch0", "array0", 0, 0, 0, 1e6f, 30000.f, bitVoltsA),
       Channel("ch1", "array0", 0, 1, 1, 1e6f, 30000.f, bitVoltsB)}};
  REQUIRE(nwbfile->createElectrodesTable(arrays) != nullptr);
  auto recordingObjects = io->getRecordingObjects();
  std::shared_ptr<NWB::SpikeEventSeries> ses = nullptr;
  const SizeType numSamples = 5;

  SECTION("default: per-channel factors are stored in channel_conversion")
  {
    std::vector<SizeType> containerIndices = {};
    Status status = nwbfile->createSpikeEventSeries(
        arrays, {"spikedata"}, BaseDataType::I16, containerIndices, numSamples);
    REQUIRE(status == Status::Success);
    ses = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
        recordingObjects->getRecordingObject(containerIndices[0]));
    REQUIRE(ses != nullptr);

    REQUIRE(io->objectExists(ses->getPath() + "/channel_conversion"));
    auto channelConversion = ses->readChannelConversion()->values().data;
    REQUIRE(channelConversion.size() == 2);
    REQUIRE(channelConversion[0] == Catch::Approx(bitVoltsA / 1e6f));
    REQUIRE(channelConversion[1] == Catch::Approx(bitVoltsB / 1e6f));
    auto conversion = ses->readDataConversion()->values().data;
    REQUIRE(conversion.size() == 1);
    REQUIRE(conversion[0] == Catch::Approx(1.0f));
  }

  SECTION("useChannelConversion=false: first channel's factor in conversion")
  {
    std::vector<SizeType> containerIndices = {};
    Status status = nwbfile->createSpikeEventSeries(arrays,
                                                    {"spikedata"},
                                                    BaseDataType::I16,
                                                    containerIndices,
                                                    numSamples,
                                                    false);
    REQUIRE(status == Status::Success);
    ses = std::dynamic_pointer_cast<NWB::SpikeEventSeries>(
        recordingObjects->getRecordingObject(containerIndices[0]));
    REQUIRE(ses != nullptr);

    REQUIRE_FALSE(io->objectExists(ses->getPath() + "/channel_conversion"));
    auto conversion = ses->readDataConversion()->values().data;
    REQUIRE(conversion.size() == 1);
    REQUIRE(conversion[0] == Catch::Approx(bitVoltsA / 1e6f));
  }

  // write a few spikes so that the file contains valid (non-empty) data
  REQUIRE(io->startRecording() == Status::Success);
  std::vector<int16_t> spike(arrays[0].size() * numSamples, 1);
  const std::vector<double> timestamps = {0.1, 0.35, 0.9};  // irregular
  for (double timestamp : timestamps) {
    REQUIRE(
        ses->writeSpike(numSamples, arrays[0].size(), spike.data(), &timestamp)
        == Status::Success);
  }
  io->stopRecording();
}

TEST_CASE("createSpikeEventSeries fails for out-of-range channels", "[nwb]")
{
  // The file contains a SpikeEventSeries that could not be initialized, so it
  // uses the .h5 extension to exclude it from the NWB validation of the test
  // files
  std::string filename = getTestFilePath("createSESOutOfRange.h5");

  std::shared_ptr<HDF5::HDF5IO> io = std::make_shared<HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = AQNWB::NWB::NWBFile::create(io);
  auto currentTime = getCurrentTime();
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("a recording session")
          .withSessionStartTime(currentTime)
          .withTimestampsReferenceTime(currentTime)
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "data collection info")));

  std::vector<Types::ChannelVector> electrodes = {
      {Channel("ch0", "array0", 0, 0, 0), Channel("ch1", "array0", 0, 1, 1)}};
  REQUIRE(nwbfile->createElectrodesTable(electrodes) != nullptr);

  // The first series references electrode 5, which is not in the electrodes
  // table; the second series is valid, and its success must not mask the
  // failure of the first one
  std::vector<Types::ChannelVector> arrays = {
      {Channel("ch5", "array0", 0, 0, 5)}, {Channel("ch0", "array0", 0, 0, 0)}};
  std::vector<SizeType> containerIndices = {};
  Status status = nwbfile->createSpikeEventSeries(
      arrays, {"invalid", "valid"}, BaseDataType::I16, containerIndices, 5);
  REQUIRE(status == Status::Failure);
  REQUIRE(containerIndices.size() == 2);
  REQUIRE(io->objectExists("/acquisition/valid"));
  io->close();
}

TEST_CASE("createAnnotationSeries", "[nwb]")
{
  std::string filename = getTestFilePath("createAnnotationSeries.nwb");

  // initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  auto currentTime = getCurrentTime();
  auto subjectSpec = getTestSubjectSpec();
  nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("a recording session")
          .withSessionStartTime(currentTime)
          .withTimestampsReferenceTime(currentTime)
          .withSubject(subjectSpec)
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "data collection info")));

  // create Annotation Series
  std::vector<std::string> mockAnnotationNames = {"annotations1",
                                                  "annotations2"};
  auto recordingObjects = io->getRecordingObjects();
  std::vector<SizeType> containerIndices = {};
  Status resultCreate =
      nwbfile->createAnnotationSeries(mockAnnotationNames, containerIndices);
  REQUIRE(resultCreate == Status::Success);

  // start recording
  Status resultStart = io->startRecording();
  REQUIRE(resultStart == Status::Success);

  // write annotation data
  std::vector<std::string> mockAnnotations = {
      "Start recording", "Subject moved", "End recording"};
  std::vector<double> mockTimestamps = {0.1, 0.5, 1.0};
  SizeType dataShape = mockAnnotations.size();

  // write to both annotation series
  IO::writeAnnotationSeriesData(recordingObjects,
                                containerIndices[0],
                                dataShape,
                                mockAnnotations,
                                mockTimestamps.data());
  IO::writeAnnotationSeriesData(recordingObjects,
                                containerIndices[1],
                                dataShape,
                                mockAnnotations,
                                mockTimestamps.data());

  // test searching for all AnnotationSeries objects
  std::unordered_set<std::string> typesToSearch = {"core::AnnotationSeries"};
  std::unordered_map<std::string, std::string> found_types =
      io->findTypes("/", typesToSearch, IO::SearchMode::CONTINUE_ON_TYPE);
  REQUIRE(found_types.size()
          == 2);  // We should have annotations1 and annotations2
  for (const auto& pair : found_types) {
    // only AnnotationSeries should be found
    REQUIRE(pair.second == "core::AnnotationSeries");
    // only annotations1 or annotations2 should be in the list
    REQUIRE(((pair.first == "/acquisition/annotations1")
             || (pair.first == "/acquisition/annotations2")));
  }

  io->stopRecording();
}

TEST_CASE("setCanModifyObjectsMode", "[nwb]")
{
  std::string filename = getTestFilePath("testCanModifyObjectsMode.nwb");

  // initialize nwbfile object and create base structure with HDF5IO object
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);
  Status initStatus = nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(generateUuid())
          .withSessionDescription("Test recording mode")
          .withSessionStartTime(getCurrentTime())
          .withTimestampsReferenceTime(getCurrentTime())
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  "Test data collection")));
  REQUIRE(initStatus == Status::Success);

  // start recording
  Status resultStart = io->startRecording();
  REQUIRE(resultStart == Status::Success);

  // test that modifying the file structure after starting the recording fails
  // Status resultInitializePostStart =
  // nwbfile->initialize(NWB::NWBFile::Spec().withIdentifier(generateUuid()));
  Status resultInitializePostStart = io->createGroup("/new_group");
  REQUIRE(io->canModifyObjects() == false);
  REQUIRE(resultInitializePostStart == Status::Failure);

  // test that dataset creation fails after starting the recording
  std::vector<Types::ChannelVector> mockArrays = getMockChannelArrays(1, 2);
  // create the Electrodes Table
  // This will fail because we cannot modify objects after starting the
  // recording
  auto electrodesTable = nwbfile->createElectrodesTable(mockArrays);
  REQUIRE(electrodesTable == nullptr);
  // Because we done have and ElectrodesTable, we cannot create an
  // ElectricalSeries either and that would fail even earlier.

  // stop recording
  io->stopRecording();
}

TEST_CASE("testAttributeAndDatasetFields", "[nwb]")
{
  std::string filename =
      getTestFilePath("testAttributeAndDatasetFieldsRead.nwb");

  // Initialize nwbfile object and create base structure
  std::shared_ptr<IO::HDF5::HDF5IO> io =
      std::make_shared<IO::HDF5::HDF5IO>(filename);
  io->open();
  auto nwbfile = NWB::NWBFile::create(io);

  // Generate a unique identifier for the file
  std::string identifier = generateUuid();
  std::string description = "Test file for attribute and dataset fields";
  std::string dataCollection = "Test data collection";
  std::string sessionStartTime = AQNWB::getCurrentTime();
  std::string timestampsReferenceTime = AQNWB::getCurrentTime();

  // Initialize the file with our test values
  Status initStatus = nwbfile->initialize(
      NWB::NWBFile::Spec()
          .withIdentifier(identifier)
          .withSessionDescription(description)
          .withSessionStartTime(sessionStartTime)
          .withTimestampsReferenceTime(timestampsReferenceTime)
          .withSubject(getTestSubjectSpec())
          .withGeneralMetadata(
              NWB::NWBFile::GeneralMetadataSpec().withDataCollection(
                  dataCollection)));
  REQUIRE(initStatus == Status::Success);
  REQUIRE(nwbfile->isInitialized());

  // Test reading attribute fields (DEFINE_ATTRIBUTE_FIELD)
  auto nwbVersionData = nwbfile->readNWBVersion();
  REQUIRE(nwbVersionData->exists());
  REQUIRE(nwbVersionData->getStorageObjectType()
          == StorageObjectType::Attribute);
  std::string nwbVersion = nwbVersionData->values().data[0];
  REQUIRE(nwbVersion == AQNWB::SPEC::CORE::version);  // This should match the
                                                      // current NWB version

  // Test reading dataset fields (DEFINE_DATASET_FIELD)
  auto identifierData = nwbfile->readIdentifier();
  REQUIRE(identifierData->exists());
  REQUIRE(identifierData->getStorageObjectType() == StorageObjectType::Dataset);
  std::string readIdentifier = identifierData->values().data[0];
  REQUIRE(readIdentifier == identifier);

  auto sessionDescriptionData = nwbfile->readSessionDescription();
  REQUIRE(sessionDescriptionData->exists());
  REQUIRE(sessionDescriptionData->getStorageObjectType()
          == StorageObjectType::Dataset);
  std::string readDescription = sessionDescriptionData->values().data[0];
  REQUIRE(readDescription == description);

  auto sessionStartTimeData = nwbfile->readSessionStartTime();
  REQUIRE(sessionStartTimeData->exists());
  REQUIRE(sessionStartTimeData->getStorageObjectType()
          == StorageObjectType::Dataset);
  std::string readSessionStartTime = sessionStartTimeData->values().data[0];
  REQUIRE(readSessionStartTime == sessionStartTime);

  // Mirrors nwbinspector's check_session_start_time_future_date: the
  // session_start_time written to the file must not be in the future.
  // The old mktime-based UTC offset was wrong during DST, which caused
  // the recorded time to be ~1 hour ahead of actual UTC.
  {
    std::tm parsed {};
    int offset_h = 0, offset_m = 0;
    char offset_sign = '+';
    // Parse "YYYY-MM-DDTHH:MM:SS.uuuuuu+HH:MM"
#if defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable : 4996)  // sscanf deprecation
#endif
    int parsed_fields = std::sscanf(readSessionStartTime.c_str(),
                                    "%4d-%2d-%2dT%2d:%2d:%2d.%*d%c%2d:%2d",
                                    &parsed.tm_year,
                                    &parsed.tm_mon,
                                    &parsed.tm_mday,
                                    &parsed.tm_hour,
                                    &parsed.tm_min,
                                    &parsed.tm_sec,
                                    &offset_sign,
                                    &offset_h,
                                    &offset_m);
#if defined(_MSC_VER)
#  pragma warning(pop)
#endif
    REQUIRE(parsed_fields == 9);
    parsed.tm_year -= 1900;
    parsed.tm_mon -= 1;
    parsed.tm_isdst = 0;
    // Convert struct tm (interpreted as UTC) to time_t
#if defined(_WIN32)
    std::time_t utc_epoch = _mkgmtime(&parsed);
#else
    std::time_t utc_epoch = timegm(&parsed);
#endif
    long offset_total = (static_cast<long>(offset_h) * 3600 + offset_m * 60)
        * (offset_sign == '-' ? -1 : 1);
    // Convert local time to UTC by subtracting the offset
    utc_epoch -= offset_total;
    auto written_tp = std::chrono::system_clock::from_time_t(utc_epoch);
    auto now_tp = std::chrono::system_clock::now();
    REQUIRE(written_tp <= now_tp);
  }

  auto timestampsReferenceTimeData = nwbfile->readTimestampsReferenceTime();
  REQUIRE(timestampsReferenceTimeData->exists());
  REQUIRE(timestampsReferenceTimeData->getStorageObjectType()
          == StorageObjectType::Dataset);
  std::string readTimestampsReferenceTime =
      timestampsReferenceTimeData->values().data[0];
  REQUIRE(readTimestampsReferenceTime == timestampsReferenceTime);

  auto fileCreateDateData = nwbfile->readFileCreateDate();
  REQUIRE(fileCreateDateData->exists());
  REQUIRE(fileCreateDateData->getStorageObjectType()
          == StorageObjectType::Dataset);
  REQUIRE(fileCreateDateData->values().data.size() > 0);

  // Test record methods (from DEFINE_DATASET_FIELD)
  // Start the recording for the file
  Status resultStart = io->startRecording();
  REQUIRE(resultStart == Status::Success);

  // Test recordIdentifier method
  auto identifierRecorder = nwbfile->recordIdentifier();
  REQUIRE(identifierRecorder != nullptr);

  // Test recordSessionDescription method
  auto sessionDescriptionRecorder = nwbfile->recordSessionDescription();
  REQUIRE(sessionDescriptionRecorder != nullptr);

  // Test recordSessionStartTime method
  auto sessionStartTimeRecorder = nwbfile->recordSessionStartTime();
  REQUIRE(sessionStartTimeRecorder != nullptr);

  // Test recordTimestampsReferenceTime method
  auto timestampsReferenceTimeRecorder =
      nwbfile->recordTimestampsReferenceTime();
  REQUIRE(timestampsReferenceTimeRecorder != nullptr);

  // Test recordFileCreateDate method
  auto fileCreateDateRecorder = nwbfile->recordFileCreateDate();
  REQUIRE(fileCreateDateRecorder != nullptr);

  // Finalize the file and close the io
  io->stopRecording();
}

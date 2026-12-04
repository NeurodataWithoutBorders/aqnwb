#include <cmath>

#include "nwb/misc/AnnotationSeries.hpp"

#include "Utils.hpp"

using namespace AQNWB::NWB;

// AnnotationSeries
// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(AnnotationSeries)

/** Constructor */
AnnotationSeries::AnnotationSeries(const std::string& path,
                                   std::shared_ptr<IO::BaseIO> io)
    : TimeSeries(path, io)
{
}

/** Destructor */
AnnotationSeries::~AnnotationSeries() {}

/** Initialization function*/
Status AnnotationSeries::initialize(
    const std::string& description,
    const std::string& comments,
    const IO::BaseArrayDataSetConfig& dataConfig)
{
  Spec spec;
  // Non-owning pointer to the dataConfig, which outlives the call to
  // initialize
  spec.data = Spec::DataConfigPtr(std::shared_ptr<void>(), &dataConfig);
  spec.description = description;
  spec.comments = comments;
  return initialize(spec);
}

Status AnnotationSeries::Spec::validate() const
{
  Status status = TimeSeries::Spec::validate();
  if (unit != "n/a") {
    std::cerr << "AnnotationSeries::Spec::validate: unit must be 'n/a' but is '"
              << unit << "'." << std::endl;
    status = Status::Failure;
  }
  // The schema fixes these values, since the unit is n/a
  auto differs = [](float value, float fixed)
  { return std::isnan(value) || value < fixed || value > fixed; };
  if (differs(conversion, 1.0f) || differs(resolution, -1.0f)
      || differs(offset, 0.0f))
  {
    std::cerr << "AnnotationSeries::Spec::validate: conversion, resolution, "
                 "and offset must be 1.0, -1.0, and 0.0."
              << std::endl;
    status = Status::Failure;
  }
  return status;
}

Status AnnotationSeries::initialize(const Spec& spec)
{
  return TimeSeries::initialize(spec);
}

Status AnnotationSeries::writeAnnotation(
    const SizeType& numSamples,
    const std::vector<std::string>& dataInput,
    const void* timestampsInput,
    const void* controlInput)
{
  auto dataRecorder = this->recordData();
  if (dataRecorder == nullptr) {
    std::cerr << "AnnotationSeries::writeAnnotation: " << m_path
              << " has no data dataset." << std::endl;
    return Status::Failure;
  }
  // The timing mode of the series determines whether timestamps are written
  const bool hasTimestamps = this->usesTimestamps();
  std::shared_ptr<IO::BaseRecordingData> timestampsRecorder =
      hasTimestamps ? this->recordTimestamps() : nullptr;
  if (hasTimestamps && timestampsInput == nullptr) {
    std::cerr << "AnnotationSeries::writeAnnotation: " << m_path
              << " uses timestamps, i.e., the timestamps of the annotations "
                 "are required."
              << std::endl;
    return Status::Failure;
  }
  if (!hasTimestamps && timestampsInput != nullptr) {
    std::cerr << "AnnotationSeries::writeAnnotation: " << m_path
              << " uses starting_time and rate, i.e., timestamps must be "
                 "nullptr."
              << std::endl;
    return Status::Failure;
  }
  std::shared_ptr<IO::BaseRecordingData> controlRecorder;
  if (controlInput != nullptr) {
    controlRecorder = this->recordControl();
    if (controlRecorder == nullptr) {
      std::cerr << "AnnotationSeries::writeAnnotation: " << m_path
                << " has no control dataset." << std::endl;
      return Status::Failure;
    }
  }

  SizeArray dataShape = {numSamples};
  // Write at the position of the data (see
  // IO::BaseRecordingData::getPosition)
  if (dataRecorder->getPosition().empty()) {
    std::cerr << "AnnotationSeries::writeAnnotation: The data of " << m_path
              << " must have one dimension." << std::endl;
    return Status::Failure;
  }
  SizeArray positionOffset = {dataRecorder->getPosition()[0]};

  // Write the timestamps
  Status tsStatus = Status::Success;
  if (timestampsRecorder != nullptr) {
    tsStatus = timestampsRecorder->writeDataBlock(
        dataShape, positionOffset, this->timestampsType, timestampsInput);
  }

  // Write the data
  Status dataStatus = dataRecorder->writeDataBlock(
      dataShape, positionOffset, this->getDataType(), dataInput);

  // Write the control data if it exists
  Status controlStatus = Status::Success;
  if (controlRecorder != nullptr) {
    controlStatus = controlRecorder->writeDataBlock(
        dataShape, positionOffset, this->controlType, controlInput);
  }

  return dataStatus && tsStatus && controlStatus;
}

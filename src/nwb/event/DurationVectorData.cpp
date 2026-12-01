#include "DurationVectorData.hpp"

#include "Utils.hpp"

using namespace AQNWB::NWB;
using namespace AQNWB::IO;

// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(DurationVectorData)

// Constructor
DurationVectorData::DurationVectorData(const std::string& path,
                                       std::shared_ptr<AQNWB::IO::BaseIO> io)
    : VectorData(path, io)
{
}

Status DurationVectorData::initialize(const AQNWB::IO::ArrayDataSetConfig& data,
                                      const std::string& description,
                                      std::optional<float> resolution)
{
  // Use the configuration without copying it
  Spec spec;
  spec.data = Spec::DataConfigPtr(std::shared_ptr<void>(), &data);
  spec.description = description;
  spec.resolution = resolution;
  return initialize(spec);
}

Status DurationVectorData::initialize(const Spec& spec)
{
  // Retrieve the IO object
  auto ioPtr = getIO();
  if (ioPtr == nullptr) {
    std::cerr
        << "IO object has been deleted. Can't initialize DurationVectorData: "
        << m_path << std::endl;
    return Status::Failure;
  }

  // Linked data keeps the attributes of its target, which must have a unit.
  // Checked before anything is written.
  if (spec.data != nullptr && spec.data->isLink()) {
    if (spec.resolution.has_value()) {
      std::cerr
          << "DurationVectorData::initialize: The resolution of linked data "
             "is the resolution of its target and cannot be set."
          << std::endl;
      return Status::Failure;
    }
    if (checkLinkedDataTarget(spec, {"unit"}) != Status::Success) {
      return Status::Failure;
    }
  }

  // Validates the spec and creates the dataset and the description
  Status initStatus = VectorData::initialize(spec);
  if (initStatus != Status::Success) {
    return Status::Failure;
  }
  if (spec.data->isLink()) {
    return Status::Success;
  }
  // The unit is fixed to seconds
  const std::string unit = "seconds";
  initStatus = initStatus && ioPtr->createAttribute(unit, m_path, "unit");
  if (spec.resolution.has_value()) {
    float resValue = spec.resolution.value();
    initStatus = initStatus
        && ioPtr->createAttribute(
            AQNWB::IO::BaseDataType::F32, &resValue, m_path, "resolution");
  }
  return initStatus;
}

std::shared_ptr<ColumnSpec<DurationVectorData>>
DurationVectorData::createDataSpec(
    const std::string& name,
    const AQNWB::IO::ArrayDataSetConfig& dataConfig,
    const std::string& description,
    std::optional<float> resolution)
{
  return ColumnSpec<DurationVectorData>::create(
      name,
      Spec()
          .withData(dataConfig)
          .withDescription(description)
          .withResolution(resolution));
}

#include "LabMetaDataExtensionExample.hpp"
#include "Utils.hpp"
#include <iostream>

using namespace AQNWB::NWB;

// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(LabMetaDataExtensionExample)

/** Constructor */ 
LabMetaDataExtensionExample::LabMetaDataExtensionExample(
    const std::string& path,
    std::shared_ptr<AQNWB::IO::BaseIO> io)
    : AQNWB::NWB::Container(path, io)
{
    // Check that our path points to expected location in the NWB file
    if (path.find(m_nwbBasePath) != 0) {
        std::cerr << "LabMetaData path expected to appear in "
                  << m_nwbBasePath <<  " in the NWB file" << std::endl;
    }
}

/** Validate the spec */
Status LabMetaDataExtensionExample::Spec::validate() const
{
  Status status = Container::Spec::validate();
  if (tissuePreparation.empty()) {
    std::cerr << "LabMetaDataExtensionExample::Spec::validate: "
              << "tissuePreparation must not be empty." << std::endl;
    status = Status::Failure;
  }
  return status;
}

/** Initialize */
Status LabMetaDataExtensionExample::initialize(const Spec& spec)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    return Status::Failure;
  }
  // Container::initialize validates the spec and creates the group
  Status containerStatus = Container::initialize(spec);
  if (containerStatus != Status::Success) {
    return Status::Failure;
  }
  auto tissuePrepPath = AQNWB::mergePaths(m_path, "tissue_preparation");
  return ioPtr->createStringDataSet(tissuePrepPath, spec.tissuePreparation);
}

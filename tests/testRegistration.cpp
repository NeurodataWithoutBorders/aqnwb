// Checks that all neurodata_types are registered in an application that links
// AqNWB but does not use any of its type classes (e.g., a reader for arbitrary
// NWB files). This program must not include the headers of type classes, since
// referencing a class would link its object file also without the whole
// archive (see AQNWB_LINK_WHOLE_ARCHIVE).

#include <exception>
#include <iostream>
#include <memory>
#include <string>

#include "io/BaseIO.hpp"
#include "nwb/RegisteredType.hpp"

using namespace AQNWB;

namespace
{
/// Reads a group tagged with the given type and checks the created class
bool checkCreate(std::shared_ptr<IO::BaseIO> io,
                 const std::string& path,
                 const std::string& fullTypeName)
{
  auto object = NWB::RegisteredType::create(path, io);
  if (object == nullptr || object->getFullTypeName() != fullTypeName) {
    std::cerr << "Reading " << path << " did not create " << fullTypeName
              << std::endl;
    return false;
  }
  return true;
}
}  // namespace

int main(int argc, const char* const argv[])
{
  if (argc < 2) {
    std::cerr << "Usage: " << argv[0] << " <file path>" << std::endl;
    return 1;
  }
  try {
    const std::string path = argv[1];
    {
      std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
      io->open(IO::FileMode::Overwrite);
      io->createGroup("/series");
      io->createCommonNWBAttributes("/series", "core", "ElectricalSeries");
#ifdef AQNWB_HAS_OPHYS
      io->createGroup("/imaging");
      io->createCommonNWBAttributes("/imaging", "core", "TwoPhotonSeries");
#endif
#ifdef AQNWB_HAS_OGEN
      io->createGroup("/stimulation");
      io->createCommonNWBAttributes(
          "/stimulation", "core", "OptogeneticSeries");
#endif
      io->close();
    }

    std::shared_ptr<IO::BaseIO> io = createIO("HDF5", path);
    io->open(IO::FileMode::ReadOnly);
    bool success = checkCreate(io, "/series", "core::ElectricalSeries");
#ifdef AQNWB_HAS_OPHYS
    success = checkCreate(io, "/imaging", "core::TwoPhotonSeries") && success;
#endif
#ifdef AQNWB_HAS_OGEN
    success =
        checkCreate(io, "/stimulation", "core::OptogeneticSeries") && success;
#endif
    io->close();
    std::cout << "Registered types: "
              << NWB::RegisteredType::getRegistry().size() << std::endl;
    return success ? 0 : 1;
  } catch (const std::exception& error) {
    std::cerr << "Error: " << error.what() << std::endl;
    return 1;
  }
}

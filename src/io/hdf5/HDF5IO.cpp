#include <algorithm>
#include <cassert>
#include <codecvt>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <system_error>
#include <vector>

#include "io/hdf5/HDF5IO.hpp"

#include <H5Cpp.h>
#include <H5Fpublic.h>

#ifdef H5_HAVE_ROS3_VFD
#  include <H5FDros3.h>
#endif

#ifdef AQNWB_HAVE_REMFILE_VFD
#  include <remfile/remfile_vfd.h>
#endif

#include "Utils.hpp"
#include "io/hdf5/HDF5ArrayDataSetConfig.hpp"
#include "io/hdf5/HDF5RecordingData.hpp"

using namespace H5;
using namespace AQNWB::IO::HDF5;

// HDF5IO
HDF5IO::HDF5IO(const std::string& fileName)
    : BaseIO(fileName)
    , m_disableSWMRMode(false)
{
}

FileAccPropList HDF5IO::createFileAccessPropertyList(
    const ChunkCacheConfig& chunkCache)
{
  FileAccPropList fapl;  // new property list (do not modify the shared DEFAULT)
  H5Pset_libver_bounds(fapl.getId(), H5F_LIBVER_LATEST, H5F_LIBVER_LATEST);
  if (chunkCache.numBytes > 0) {
    const SizeType numSlots =
        chunkCache.numSlots > 0 ? chunkCache.numSlots : 12421;
    H5Pset_cache(fapl.getId(),
                 0,
                 static_cast<size_t>(numSlots),
                 static_cast<size_t>(chunkCache.numBytes),
                 chunkCache.preemptionPolicy);
  }
  return fapl;
}

bool HDF5IO::isValidChunkCacheConfig(const ChunkCacheConfig& chunkCache)
{
  // written as a check for membership in [0, 1], so that NaN is rejected too
  if (!(chunkCache.preemptionPolicy >= 0.0
        && chunkCache.preemptionPolicy <= 1.0))
  {
    std::cerr << "HDF5IO: ChunkCacheConfig::preemptionPolicy must be in [0, 1]"
              << std::endl;
    return false;
  }
  return true;
}

std::string HDF5IO::fixedLengthString(const char* data, size_t size)
{
  const char* end = std::find(data, data + size, '\0');
  return std::string(data, static_cast<size_t>(end - data));
}

SizeType HDF5IO::getChunkCacheNumBytes() const
{
  if (!m_opened || m_file == nullptr) {
    return 0;
  }
  hid_t fapl = H5Fget_access_plist(m_file->getId());
  size_t numBytes = 0;
  if (fapl >= 0) {
    H5Pget_cache(fapl, nullptr, nullptr, &numBytes, nullptr);
    H5Pclose(fapl);
  }
  return static_cast<SizeType>(numBytes);
}

SizeType HDF5IO::getDefaultChunkCacheNumBytes()
{
  // A new file access property list has the library defaults
  hid_t fapl = H5Pcreate(H5P_FILE_ACCESS);
  size_t numBytes = 0;
  if (fapl >= 0) {
    H5Pget_cache(fapl, nullptr, nullptr, &numBytes, nullptr);
    H5Pclose(fapl);
  }
  return static_cast<SizeType>(numBytes);
}

HDF5IO::~HDF5IO()
{
  try {
    BaseIO::close();  // clear the recording containers
    closeFileImpl();
  } catch (const H5::Exception& e) {
    std::cerr << "HDF5IO::~HDF5IO: error closing file '" << getFileName()
              << "': " << e.getDetailMsg() << std::endl;
  } catch (const std::exception& e) {
    std::cerr << "HDF5IO::~HDF5IO: error closing file '" << getFileName()
              << "': " << e.what() << std::endl;
  } catch (...) {
    std::cerr << "HDF5IO::~HDF5IO: unknown error closing file '"
              << getFileName() << "'" << std::endl;
  }
}

#ifdef H5_HAVE_ROS3_VFD
Status HDF5IO::openS3(const std::string& aws_region,
                      const std::string& secret_id,
                      const std::string& secret_key,
                      const ChunkCacheConfig& chunkCache)
{
  if (m_opened || !isValidChunkCacheConfig(chunkCache)) {
    return Status::Failure;
  }

  // Helper: safely copy a std::string into a fixed-size char array.
  // Copies at most (N-1) characters and always null-terminates.
  auto copyField = [](const std::string& src, char* dst, std::size_t N)
  {
    std::size_t len = std::min(src.length(), N - 1);
    std::memcpy(dst, src.c_str(), len);
    dst[len] = '\0';
  };

  H5FD_ros3_fapl_t ros3_fa = {};  // zero-initialize all fields
  ros3_fa.version = H5FD_CURR_ROS3_FAPL_T_VERSION;
  ros3_fa.authenticate = !secret_id.empty() && !secret_key.empty();

  copyField(aws_region, ros3_fa.aws_region, sizeof(ros3_fa.aws_region));
  copyField(secret_id, ros3_fa.secret_id, sizeof(ros3_fa.secret_id));
  copyField(secret_key, ros3_fa.secret_key, sizeof(ros3_fa.secret_key));

  // HDF5 throws if it can't open the file, e.g., if the URL is invalid or the
  // file is not an HDF5 file
  try {
    FileAccPropList fapl = createFileAccessPropertyList(chunkCache);
    if (H5Pset_fapl_ros3(fapl.getId(), &ros3_fa) < 0) {
      std::cerr << "HDF5IO::openS3: unable to set the ROS3 driver for file '"
                << getFileName() << "'" << std::endl;
      return Status::Failure;
    }
    m_file = std::make_unique<H5::H5File>(
        getFileName(), H5F_ACC_RDONLY, FileCreatPropList::DEFAULT, fapl);
  } catch (const H5::Exception& e) {
    std::cerr << "HDF5IO::openS3: error opening file '" << getFileName()
              << "': " << e.getDetailMsg() << std::endl;
    return Status::Failure;
  }
  m_opened = true;

  return Status::Success;
}
#endif  // H5_HAVE_ROS3_VFD

#ifdef AQNWB_HAVE_REMFILE_VFD
Status HDF5IO::openRemote(const ChunkCacheConfig& chunkCache)
{
  if (m_opened || !isValidChunkCacheConfig(chunkCache)) {
    return Status::Failure;
  }

  // HDF5 throws if it can't open the file, e.g., if the URL is invalid or the
  // file is not an HDF5 file
  try {
    FileAccPropList fapl = createFileAccessPropertyList(chunkCache);
    if (H5Pset_fapl_remfile(fapl.getId(), nullptr) < 0) {
      std::cerr << "HDF5IO::openRemote: unable to set the remfile driver for "
                   "file '"
                << getFileName() << "'" << std::endl;
      return Status::Failure;
    }
    m_file = std::make_unique<H5::H5File>(
        getFileName(), H5F_ACC_RDONLY, FileCreatPropList::DEFAULT, fapl);
  } catch (const H5::Exception& e) {
    std::cerr << "HDF5IO::openRemote: error opening file '" << getFileName()
              << "': " << e.getDetailMsg() << std::endl;
    return Status::Failure;
  }
  m_opened = true;

  return Status::Success;
}
#endif  // AQNWB_HAVE_REMFILE_VFD

Status HDF5IO::open()
{
  std::error_code ec;  // use the non-throwing overload of exists
  if (std::filesystem::exists(getFileName(), ec)) {
    return open(FileMode::ReadWrite);
  } else {
    return open(FileMode::Overwrite);
  }
}

Status HDF5IO::open(FileMode mode)
{
  return open(mode, ChunkCacheConfig());
}

Status HDF5IO::open(FileMode mode, const ChunkCacheConfig& chunkCache)
{
  unsigned int accFlags = 0;

  if (m_opened || !isValidChunkCacheConfig(chunkCache)) {
    return Status::Failure;
  }

  std::error_code ec;  // use the non-throwing overload of exists
  if (!std::filesystem::exists(getFileName(), ec)) {
    if (mode == FileMode::ReadWrite || mode == FileMode::ReadOnly) {
      return Status::Failure;
    }
  }

  switch (mode) {
    case FileMode::Overwrite:
      accFlags = H5F_ACC_TRUNC;
      break;
    case FileMode::ReadWrite:
      accFlags = H5F_ACC_RDWR;
      break;
    case FileMode::ReadOnly:
      accFlags = H5F_ACC_RDONLY | H5F_ACC_SWMR_READ;
      break;
    default:
      std::cerr << "HDF5IO::open: invalid file mode for file '" << getFileName()
                << "'" << std::endl;
      return Status::Failure;
  }

  // HDF5 throws if it can't open or create the file, e.g., if the file is not
  // an HDF5 file or the directory does not exist or is not writable
  try {
    FileAccPropList fapl = createFileAccessPropertyList(chunkCache);
    m_file = std::make_unique<H5::H5File>(
        getFileName(), accFlags, FileCreatPropList::DEFAULT, fapl);
  } catch (const H5::Exception& e) {
    std::cerr << "HDF5IO::open: error opening file '" << getFileName()
              << "': " << e.getDetailMsg() << std::endl;
    return Status::Failure;
  }
  m_opened = true;

  return Status::Success;
}

Status HDF5IO::close()
{
  auto baseCloseStatus = BaseIO::close();  // clear the recording containers
  return baseCloseStatus && closeFileImpl();
}

Status HDF5IO::closeFileImpl()
{
  // Close the file if it is open
  if (m_file != nullptr && m_opened) {
    try {
      m_file->close();
    } catch (const H5::Exception& e) {
      std::cerr << "HDF5IO::closeFileImpl: error closing file '"
                << getFileName() << "': " << e.getDetailMsg() << std::endl;
      return Status::Failure;
    }
    m_file = nullptr;
    m_opened = false;
  }
  return Status::Success;
}

Status HDF5IO::flush()
{
  int status = H5Fflush(m_file->getId(), H5F_SCOPE_GLOBAL);
  return intToStatus(status);
}

// H5O_info2_t and the trailing `fields` argument to H5Ovisit were introduced
// in HDF5 1.12.0. On older versions (e.g. the 1.10.x that ships with Ubuntu's
// libhdf5-serial package) the type is H5O_info_t and H5Ovisit takes one fewer
// argument. This alias adapts the callback signature to the installed
// version. H5_VERS_MAJOR/MINOR are provided by H5public.h (pulled in via
// H5Opublic.h). We avoid the function-like H5_VERSION_GE macro so that tools
// without the HDF5 headers (e.g., cppcheck) can still evaluate the condition.
#if H5_VERS_MAJOR > 1 || (H5_VERS_MAJOR == 1 && H5_VERS_MINOR >= 12)
using H5OInfoCompat = H5O_info2_t;
#else
using H5OInfoCompat = H5O_info_t;
#endif

std::string HDF5IO::findObject(const std::string& name,
                               const std::string& starting_path) const
{
  if (m_file == nullptr) {
    return "";
  }

  // Local helper: true if the last path component of `path` equals `objName`.
  // This ensures we match a full path component and not just a substring,
  // e.g., searching for "es" should not match "electrodes".
  auto pathEndsWithName = [](const std::string& path,
                             const std::string& objName) -> bool
  {
    if (path.size() < objName.size()) {
      return false;
    }
    if (path.compare(path.size() - objName.size(), objName.size(), objName)
        != 0)
    {
      return false;
    }
    const size_t matchStart = path.size() - objName.size();
    return (matchStart == 0) || (path[matchStart - 1] == '/');
  };

  // Only Groups can be traversed. If the starting path does not exist we bail
  // out; if it exists but is not a group (e.g. a Dataset), there are no
  // children to traverse and we only need to check the object itself. This
  // matches the behavior of the generic BaseIO implementation.
  const H5O_type_t startType = getH5ObjectType(starting_path);
  if (startType == H5O_TYPE_UNKNOWN) {
    return "";  // starting_path does not exist
  }
  if (startType != H5O_TYPE_GROUP) {
    return pathEndsWithName(starting_path, name) ? starting_path
                                                 : std::string();
  }

  // Context passed through the H5Ovisit callback via op_data. Defined locally
  // since it is only used here. The callback must be convertible to a plain C
  // function pointer, so it cannot capture; all state travels via op_data.
  struct FindObjectContext
  {
    const std::string* name =
        nullptr;  //!< name (last path component) to search for
    std::string starting_path;  //!< starting path ("/" for root)
    std::string result;  //!< full path of the first match (output)
  };

  FindObjectContext ctx;
  ctx.name = &name;
  ctx.starting_path = starting_path;

  // Non-capturing lambda -> implicitly converts to a C function pointer, which
  // is what H5Ovisit requires.
  //
  // `nameC` is the path of the visited object relative to the object on which
  // H5Ovisit was called, using '/' separators and without a leading '/'. The
  // starting object itself is reported with the relative name ".".
  // The info parameter type (H5OInfoCompat) adapts to the HDF5 version; only
  // info->type is used, which exists in both H5O_info_t and H5O_info2_t.
  auto visitCallback = [](hid_t /*obj*/,
                          const char* nameC,
                          const H5OInfoCompat* info,
                          void* op_data) -> herr_t
  {
    if (info->type != H5O_TYPE_GROUP && info->type != H5O_TYPE_DATASET) {
      return 0;  // skip named datatypes, etc.
    }

    auto* c = static_cast<FindObjectContext*>(op_data);
    const std::string relative(nameC);

    // Build the absolute path corresponding to this relative name so that the
    // returned value matches the generic implementation (which returns full,
    // absolute-style paths built from starting_path).
    std::string fullPath;
    if (relative == ".") {
      fullPath = c->starting_path.empty() ? "/" : c->starting_path;
    } else {
      fullPath = AQNWB::mergePaths(
          c->starting_path.empty() ? "/" : c->starting_path, relative);
    }

    // Inlined equivalent of pathEndsWithName.
    const std::string& n = *c->name;
    bool match = false;
    if (fullPath.size() >= n.size()
        && fullPath.compare(fullPath.size() - n.size(), n.size(), n) == 0)
    {
      const size_t matchStart = fullPath.size() - n.size();
      match = (matchStart == 0) || (fullPath[matchStart - 1] == '/');
    }

    if (match) {
      c->result = fullPath;
      return 1;  // stop iteration: first match found
    }
    return 0;  // continue
  };

  // We know that we are starting at a group, because the dataset case is
  // handled above. Open it to get the group ID for H5Ovisit.
  H5::Group startGroup = m_file->openGroup(starting_path);

  // H5Ovisit performs a single, library-driven traversal of the object
  // hierarchy rooted at startGroup.
  //
  // H5_INDEX_NAME + H5_ITER_INC give a deterministic, name-ordered traversal
  // that matches the depth-first, name-ordered behavior of getStorageObjects.
  //
  // The 1.12+ signature takes a trailing `fields` argument (H5O_INFO_BASIC)
  // that requests only the object type; the 1.10 signature omits it.
#if H5_VERS_MAJOR > 1 || (H5_VERS_MAJOR == 1 && H5_VERS_MINOR >= 12)
  const herr_t status = H5Ovisit(startGroup.getId(),
                                 H5_INDEX_NAME,
                                 H5_ITER_INC,
                                 visitCallback,
                                 &ctx,
                                 H5O_INFO_BASIC);
#else
  const herr_t status = H5Ovisit(
      startGroup.getId(), H5_INDEX_NAME, H5_ITER_INC, visitCallback, &ctx);
#endif

  // status > 0  => callback returned non-zero (match found), result is set
  // status == 0 => traversal completed with no match
  // status < 0  => an error occurred during traversal
  if (status < 0) {
    return "";
  }
  return ctx.result;
}

std::unique_ptr<H5::Attribute> HDF5IO::getAttribute(
    const std::string& path) const
{
  // Split the path to get the parent object and the attribute name
  size_t pos = path.find_last_of('/');
  if (pos == std::string::npos) {
    std::cerr << "Invalid path: " << path << std::endl;
    return nullptr;
  }

  std::string parentPath = path.substr(0, pos);
  std::string attrName = path.substr(pos + 1);
  // If we are at the root, set parentPath to "/"
  if (parentPath.empty()) {
    parentPath = "/";
  }

  // open the group or dataset
  H5O_type_t objectType = getH5ObjectType(parentPath);
  if (objectType == H5O_TYPE_GROUP) {
    Group group = m_file->openGroup(parentPath);
    if (group.attrExists(attrName)) {
      return std::make_unique<H5::Attribute>(group.openAttribute(attrName));
    }
  } else if (objectType == H5O_TYPE_DATASET) {
    DataSet dataset = m_file->openDataSet(parentPath);
    if (dataset.attrExists(attrName)) {
      return std::make_unique<H5::Attribute>(dataset.openAttribute(attrName));
    }
  }
  return nullptr;
}

StorageObjectType HDF5IO::getStorageObjectType(std::string path) const
{
  try {
    H5O_type_t objectType = getH5ObjectType(path);

    switch (objectType) {
      case H5O_TYPE_GROUP:
        return StorageObjectType::Group;
      case H5O_TYPE_DATASET:
        return StorageObjectType::Dataset;
      case H5O_TYPE_NAMED_DATATYPE:
        // Handle named datatype if needed
        return StorageObjectType::Undefined;
      default:
        // Check if the object is an attribute
        if (auto attr = getAttribute(path)) {
          return StorageObjectType::Attribute;
        }
        return StorageObjectType::Undefined;
    }
  } catch (const H5::Exception& e) {
    // Handle HDF5 exceptions
    std::cerr << "HDF5 error: " << e.getDetailMsg() << std::endl;
    return StorageObjectType::Undefined;
  }
}

template<typename T, typename HDF5TYPE>
std::vector<T> HDF5IO::readDataHelper(const HDF5TYPE& dataSource,
                                      size_t numElements,
                                      const H5::DataSpace& memspace,
                                      const H5::DataSpace& dataspace)
{
  std::vector<T> data(numElements);
  // Read with the native type, such that HDF5 converts non-native (e.g.,
  // big-endian) integers and floats
  if (const H5::DataSet* dataset =
          dynamic_cast<const H5::DataSet*>(&dataSource))
  {
    H5::DataType type = toNativeNumericType(dataset->getDataType());
    dataset->read(data.data(), type, memspace, dataspace);
  } else if (const H5::Attribute* attribute =
                 dynamic_cast<const H5::Attribute*>(&dataSource))
  {
    H5::DataType type = toNativeNumericType(attribute->getDataType());
    attribute->read(type, data.data());
  } else {
    throw std::runtime_error("Unsupported data source type");
  }

  return data;
}

template<typename T, typename HDF5TYPE>
std::vector<T> HDF5IO::readDataHelper(const HDF5TYPE& dataSource,
                                      size_t numElements)
{
  return readDataHelper<T>(
      dataSource, numElements, H5::DataSpace(), H5::DataSpace());
}

template<typename HDF5TYPE>
std::vector<std::string> HDF5IO::readStringDataHelper(
    const HDF5TYPE& dataSource,
    size_t numElements,
    const H5::DataSpace& memspace,
    const H5::DataSpace& dataspace)
{
  std::vector<std::string> data(numElements);

  try {
    // Check if the data source is a DataSet
    if (const H5::DataSet* dataset =
            dynamic_cast<const H5::DataSet*>(&dataSource))
    {
      // Get the string type of the dataset
      H5::StrType strType = dataset->getStrType();

      // Check if the dataset is empty
      if (numElements == 0) {
        return data;
      }

      if (strType.isVariableStr()) {
        // Handle variable-length strings
        std::vector<char*> buffer(numElements, nullptr);
        dataset->read(buffer.data(), strType, memspace, dataspace);

        // Convert char* to std::string and free allocated memory
        for (size_t i = 0; i < numElements; ++i) {
          if (buffer[i] == nullptr) {
            // Handle empty strings gracefully
            data[i] = "";
          } else {
            data[i] = std::string(buffer[i]);
            free(buffer[i]);  // Free the memory allocated by HDF5
          }
        }
      } else {
        // Handle fixed-length strings
        size_t strSize =
            strType.getSize();  // Get the size of the fixed-length string
        std::vector<char> buffer(numElements * strSize);
        dataset->read(buffer.data(), strType, memspace, dataspace);
        for (size_t i = 0; i < numElements; ++i) {
          data[i] = fixedLengthString(buffer.data() + i * strSize, strSize);
        }
      }
    }
    // Check if the data source is an Attribute
    else if (const H5::Attribute* attribute =
                 dynamic_cast<const H5::Attribute*>(&dataSource))
    {
      // Get the string type of the attribute
      H5::StrType strType = attribute->getStrType();

      // Check if the attribute is empty
      if (numElements == 0) {
        return data;
      }

      if (strType.isVariableStr()) {
        // Handle variable-length strings
        std::vector<char*> buffer(numElements, nullptr);
        attribute->read(strType, buffer.data());

        // Convert char* to std::string and free allocated memory
        for (size_t i = 0; i < numElements; ++i) {
          if (buffer[i] == nullptr) {
            // Handle empty strings gracefully
            data[i] = "";
          } else {
            data[i] = std::string(buffer[i]);
            free(buffer[i]);  // Free the memory allocated by HDF5
          }
        }
      } else {
        // Handle fixed-length strings
        size_t strSize =
            strType.getSize();  // Get the size of the fixed-length string
        std::vector<char> buffer(numElements * strSize);
        attribute->read(strType, buffer.data());
        for (size_t i = 0; i < numElements; ++i) {
          data[i] = fixedLengthString(buffer.data() + i * strSize, strSize);
        }
      }
    } else {
      // Throw an error if the data source type is unsupported
      throw std::runtime_error("Unsupported data source type");
    }
  } catch (const H5::Exception& e) {
    // Catch and rethrow HDF5 exceptions with a detailed message
    throw std::runtime_error("Failed to read string data: "
                             + std::string(e.getDetailMsg()));
  }

  return data;
}

template<typename HDF5TYPE>
std::vector<std::string> HDF5IO::readStringDataHelper(
    const HDF5TYPE& dataSource, size_t numElements)
{
  // Call the main readStringDataHelper function with default DataSpaces
  return readStringDataHelper(
      dataSource, numElements, H5::DataSpace(), H5::DataSpace());
}

std::string HDF5IO::readReferenceAttribute(const std::string& dataPath) const
{
  // Read the attribute
  auto attributePtr = this->getAttribute(dataPath);
  if (attributePtr == nullptr) {
    throw std::invalid_argument(
        "HDF5IO::readReferenceAttribute, attribute does not exist.");
  }

  H5::Attribute& attribute = *attributePtr;
  H5::DataType dataType = attribute.getDataType();

  // Check if the attribute is a reference
  if (dataType != H5::PredType::STD_REF_OBJ) {
    throw std::invalid_argument(
        "HDF5IO::readReferenceAttribute, attribute is not a reference.");
  }

  // Read the reference
  hobj_ref_t ref;
  attribute.read(dataType, &ref);

  // Dereference the reference to get the HDF5 object ID
  // TODO: Note as of HDF5-1.12, H5Rdereference2() has been deprecated in
  //       favor of H5Ropen_attr(), H5Ropen_object() and H5Ropen_region().
  hid_t obj_id =
      H5Rdereference2(attribute.getId(), H5P_DEFAULT, H5R_OBJECT, &ref);
  if (obj_id < 0) {
    throw std::runtime_error(
        "HDF5IO::readReferenceAttribute, failed to dereference object.");
  }

  // Get the name (path) of the dereferenced object
  ssize_t buf_size = H5Iget_name(obj_id, nullptr, 0) + 1;
  // LCOV_EXCL_START
  // This is a safety check to safeguard against possible runtime issues,
  // but this should never happen.
  if (buf_size <= 0) {
    H5Oclose(obj_id);
    throw std::runtime_error(
        "HDF5IO::readReferenceAttribute, failed to get object name size.");
  }
  // LCOV_EXCL_STOP

  std::vector<char> obj_name(static_cast<size_t>(buf_size));
  // LCOV_EXCL_START
  // This is a safety check to safeguard against possible runtime issues,
  // but this should never happen.
  if (H5Iget_name(obj_id, obj_name.data(), static_cast<size_t>(buf_size)) < 0) {
    H5Oclose(obj_id);
    throw std::runtime_error(
        "HDF5IO::readReferenceAttribute, failed to get object name.");
  }
  // LCOV_EXCL_STOP

  std::string referencedPath(obj_name.data());

  // Close the dereferenced object
  H5Oclose(obj_id);

  return referencedPath;
}

AQNWB::IO::DataBlockGeneric HDF5IO::readAttribute(
    const std::string& dataPath) const
{
  // Create the return value to fill
  AQNWB::IO::DataBlockGeneric result;
  // Read the attribute
  auto attributePtr = this->getAttribute(dataPath);
  if (attributePtr == nullptr) {
    throw std::invalid_argument(
        "HDF5IO::readAttribute, attribute does not exist. " + dataPath);
  }

  H5::Attribute& attribute = *attributePtr;
  H5::DataType dataType = toNativeNumericType(attribute.getDataType());

  // Determine the shape of the attribute
  H5::DataSpace dataspace = attribute.getSpace();
  SizeType rank = static_cast<SizeType>(dataspace.getSimpleExtentNdims());
  result.shape.clear();
  if (rank > 0) {
    std::vector<hsize_t> tempShape(rank);
    dataspace.getSimpleExtentDims(tempShape.data(), nullptr);
    result.shape.assign(tempShape.begin(), tempShape.end());
  }

  // Determine the size of the attribute from the shape
  size_t numElements = std::accumulate(result.shape.begin(),
                                       result.shape.end(),
                                       size_t {1},
                                       std::multiplies<size_t> {});

  // Set the base data type for the attribute
  result.baseDataType = getBaseDataType(dataType);

  // Read the attribute into a vector of the appropriate type
  if (dataType.getClass() == H5T_STRING) {
    if (dataType.isVariableStr()) {
      // Handle variable-length strings
      std::vector<std::string> stringData;
      std::vector<char*> buffer(numElements);
      attribute.read(dataType, buffer.data());

      for (size_t i = 0; i < numElements; ++i) {
        stringData.emplace_back(buffer[i]);
        free(buffer[i]);  // Free the memory allocated by HDF5
      }
      result.data = stringData;
      result.typeIndex = typeid(std::string);
    } else {
      // Handle fixed-length strings
      result.data = readStringDataHelper(
          attribute, numElements, H5::DataSpace(), dataspace);
      result.typeIndex = typeid(std::string);
    }
  } else if (dataType == H5::PredType::NATIVE_DOUBLE) {
    result.data = readDataHelper<double>(attribute, numElements);
    result.typeIndex = typeid(double);
  } else if (dataType == H5::PredType::NATIVE_FLOAT) {
    result.data = readDataHelper<float>(attribute, numElements);
    result.typeIndex = typeid(float);
  } else if (dataType == H5::PredType::NATIVE_INT8) {
    result.data = readDataHelper<int8_t>(attribute, numElements);
    result.typeIndex = typeid(int8_t);
  } else if (dataType == H5::PredType::NATIVE_UINT8) {
    result.data = readDataHelper<uint8_t>(attribute, numElements);
    result.typeIndex = typeid(uint8_t);
  } else if (dataType == H5::PredType::NATIVE_INT16) {
    result.data = readDataHelper<int16_t>(attribute, numElements);
    result.typeIndex = typeid(int16_t);
  } else if (dataType == H5::PredType::NATIVE_UINT16) {
    result.data = readDataHelper<uint16_t>(attribute, numElements);
    result.typeIndex = typeid(uint16_t);
  } else if (dataType == H5::PredType::NATIVE_INT32) {
    result.data = readDataHelper<int32_t>(attribute, numElements);
    result.typeIndex = typeid(int32_t);
  } else if (dataType == H5::PredType::NATIVE_UINT32) {
    result.data = readDataHelper<uint32_t>(attribute, numElements);
    result.typeIndex = typeid(uint32_t);
  } else if (dataType == H5::PredType::NATIVE_INT) {
    result.data = readDataHelper<int>(attribute, numElements);
    result.typeIndex = typeid(int);
  } else if (dataType == H5::PredType::NATIVE_UINT) {
    result.data = readDataHelper<unsigned int>(attribute, numElements);
    result.typeIndex = typeid(unsigned int);
  } else if (dataType == H5::PredType::NATIVE_LONG) {
    result.data = readDataHelper<long>(attribute, numElements);
    result.typeIndex = typeid(long);
  } else if (dataType == H5::PredType::NATIVE_ULONG) {
    result.data = readDataHelper<unsigned long>(attribute, numElements);
    result.typeIndex = typeid(unsigned long);
  } else if (dataType == H5::PredType::NATIVE_LLONG) {
    result.data = readDataHelper<long long>(attribute, numElements);
    result.typeIndex = typeid(long long);
  } else if (dataType == H5::PredType::NATIVE_ULLONG) {
    result.data = readDataHelper<unsigned long long>(attribute, numElements);
    result.typeIndex = typeid(unsigned long long);
  } else if (dataType.getClass() == H5T_ARRAY) {
    // Handle array attributes
    H5::ArrayType arrayType(dataType.getId());
    H5::DataType baseType = arrayType.getSuper();
    SizeType arrayRank = static_cast<SizeType>(arrayType.getArrayNDims());
    std::vector<hsize_t> arrayDims(arrayRank);
    arrayType.getArrayDims(arrayDims.data());

    // Update the shape to reflect the array dimensions
    result.shape.assign(arrayDims.begin(), arrayDims.end());

    size_t arrayNumElements = std::accumulate(arrayDims.begin(),
                                              arrayDims.end(),
                                              size_t {1},
                                              std::multiplies<size_t> {});

    if (baseType == H5::PredType::NATIVE_INT32) {
      result.data =
          readDataHelper<int32_t>(attribute, numElements * arrayNumElements);
      result.typeIndex = typeid(int32_t);
    } else if (baseType == H5::PredType::NATIVE_UINT32) {
      result.data =
          readDataHelper<uint32_t>(attribute, numElements * arrayNumElements);
      result.typeIndex = typeid(uint32_t);
    } else if (baseType == H5::PredType::NATIVE_FLOAT) {
      result.data =
          readDataHelper<float>(attribute, numElements * arrayNumElements);
      result.typeIndex = typeid(float);
    } else if (baseType == H5::PredType::NATIVE_DOUBLE) {
      result.data =
          readDataHelper<double>(attribute, numElements * arrayNumElements);
      result.typeIndex = typeid(double);
    } else {
      throw std::runtime_error("Unsupported array base data type");
    }
  } else if (dataType.getClass() == H5T_REFERENCE) {
    // Handle object references
    std::vector<hobj_ref_t> refData(numElements);
    attribute.read(dataType, refData.data());
    result.data = refData;
    result.typeIndex = typeid(hobj_ref_t);
  } else {
    throw std::runtime_error("Unsupported data type");
  }

  return result;
}

AQNWB::IO::DataBlockGeneric HDF5IO::readDataset(const std::string& dataPath,
                                                const SizeArray& start,
                                                const SizeArray& count,
                                                const SizeArray& stride,
                                                const SizeArray& block)
{
  return readDatasetImpl(dataPath, start, count, stride, block, nullptr);
}

AQNWB::IO::DataBlockGeneric HDF5IO::readCompoundDataset(
    const std::string& dataPath,
    const IO::BaseDataType& memoryType,
    const SizeArray& start,
    const SizeArray& count,
    const SizeArray& stride,
    const SizeArray& block)
{
  if (!memoryType.isCompound() || memoryType.compoundSize == 0) {
    throw std::invalid_argument(
        "HDF5IO::readCompoundDataset: The memory type must be a compound "
        "type.");
  }
  return readDatasetImpl(dataPath, start, count, stride, block, &memoryType);
}

AQNWB::IO::DataBlockGeneric HDF5IO::readDatasetImpl(
    const std::string& dataPath,
    const SizeArray& start,
    const SizeArray& count,
    const SizeArray& stride,
    const SizeArray& block,
    const IO::BaseDataType* memoryType)
{
  // Check that the dataset exists
  assert(H5Lexists(m_file->getId(), dataPath.c_str(), H5P_DEFAULT) > 0);

  // Create the return value to fill
  IO::DataBlockGeneric result;

  // Create new vectors of type hsize_t for stride and block because
  // HDF5 needs hsize_t and we use SizeType in AqNWB instead
  std::vector<hsize_t> stride_hsize(stride.size());
  std::vector<hsize_t> block_hsize(block.size());
  // Copy elements from the original vectors to the new vectors
  std::copy(stride.begin(), stride.end(), stride_hsize.begin());
  std::copy(block.begin(), block.end(), block_hsize.begin());

  // Read the dataset
  H5::DataSet dataset;
  try {
    dataset = m_file->openDataSet(dataPath);
  } catch (const H5::Exception& e) {
    std::cerr << "Failed to open dataset: " << e.getDetailMsg() << std::endl;
    throw std::runtime_error("Failed to open dataset");
  }

  if (dataset.getId() < 0) {
    throw std::runtime_error("Dataset is not valid");
  }

  // Get the dataspace of the dataset
  H5::DataSpace dataspace = dataset.getSpace();

  // Get the number of dimensions and their sizes
  SizeType rank = static_cast<SizeType>(dataspace.getSimpleExtentNdims());
  std::vector<hsize_t> dims(rank);
  dataspace.getSimpleExtentDims(dims.data(), nullptr);

  // Store the shape information
  result.shape.assign(dims.begin(), dims.end());

  // Create a memory dataspace for the slice
  H5::DataSpace memspace;
  if (!start.empty() && !count.empty()) {
    std::vector<hsize_t> offset(rank);
    std::vector<hsize_t> block_count(rank);
    for (SizeType i = 0; i < rank; ++i) {
      offset[i] = start[i];
      block_count[i] = count[i];
      // Check that the offset and block count are within the dimensions
      if (offset[i] + block_count[i] > dims[i]) {
        throw std::runtime_error(
            "Selection + offset for dimension not within extent.");
      }
    }

    dataspace.selectHyperslab(
        H5S_SELECT_SET,
        block_count.data(),
        offset.data(),
        stride_hsize.empty() ? nullptr : stride_hsize.data(),
        block_hsize.empty() ? nullptr : block_hsize.data());

    // Calculate the memory space dimensions
    std::vector<hsize_t> mem_dims(rank);
    for (SizeType i = 0; i < rank; ++i) {
      mem_dims[i] = block_count[i];
      if (!block_hsize.empty()) {
        mem_dims[i] *= block_hsize[i];
      }
    }

    memspace = H5::DataSpace(static_cast<int>(rank), mem_dims.data());

    // Update the shape information based on the hyperslab selection
    result.shape.assign(mem_dims.begin(), mem_dims.end());
  } else {
    memspace = H5::DataSpace(dataspace);
  }

  // Calculate the total number of elements based on the hyperslab selection
  size_t numElements = std::accumulate(result.shape.begin(),
                                       result.shape.end(),
                                       size_t {1},
                                       std::multiplies<size_t> {});

  // Read the dataset into a vector of the appropriate type
  H5::DataType dataType = toNativeNumericType(dataset.getDataType());
  if (memoryType != nullptr) {
    // Read the members of the memory type, matched by name by HDF5
    if (dataType.getClass() != H5T_COMPOUND) {
      throw std::invalid_argument("HDF5IO::readCompoundDataset: " + dataPath
                                  + " is not a compound dataset.");
    }
    H5::CompType fileType(dataType.getId());
    std::vector<std::string> fileMembers;
    for (int i = 0; i < fileType.getNmembers(); ++i) {
      fileMembers.push_back(fileType.getMemberName(static_cast<unsigned>(i)));
    }
    auto missing = std::find_if(
        memoryType->members.begin(),
        memoryType->members.end(),
        [&fileMembers](const IO::BaseDataType::CompoundMember& member)
        {
          return std::find(fileMembers.begin(), fileMembers.end(), member.name)
              == fileMembers.end();
        });
    if (missing != memoryType->members.end()) {
      throw std::invalid_argument("HDF5IO::readCompoundDataset: " + dataPath
                                  + " has no member '" + missing->name + "'.");
    }
    std::vector<uint8_t> buffer(numElements * memoryType->compoundSize);
    try {
      H5::DataType memType = getNativeType(*memoryType);
      dataset.read(buffer.data(), memType, memspace, dataspace);
    } catch (const H5::Exception& error) {
      throw std::runtime_error("Failed to read compound data: "
                               + error.getDetailMsg());
    }
    result.baseDataType = *memoryType;
    result.data = buffer;
    result.typeIndex = typeid(uint8_t);
    return result;
  }
  result.baseDataType = getBaseDataType(dataType);
  if (dataType.getClass() == H5T_STRING) {
    // Use readStringDataHelper to read string data
    result.data =
        readStringDataHelper(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(std::string);
  } else if (dataType == H5::PredType::NATIVE_DOUBLE) {
    result.data =
        readDataHelper<double>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(double);
  } else if (dataType == H5::PredType::NATIVE_FLOAT) {
    result.data =
        readDataHelper<float>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(float);
  } else if (dataType == H5::PredType::NATIVE_INT8) {
    result.data =
        readDataHelper<int8_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(int8_t);
  } else if (dataType == H5::PredType::NATIVE_UINT8) {
    result.data =
        readDataHelper<uint8_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(uint8_t);
  } else if (dataType == H5::PredType::NATIVE_INT16) {
    result.data =
        readDataHelper<int16_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(int16_t);
  } else if (dataType == H5::PredType::NATIVE_UINT16) {
    result.data =
        readDataHelper<uint16_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(uint16_t);
  } else if (dataType == H5::PredType::NATIVE_INT32) {
    result.data =
        readDataHelper<int32_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(int32_t);
  } else if (dataType == H5::PredType::NATIVE_UINT32) {
    result.data =
        readDataHelper<uint32_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(uint32_t);
  } else if (dataType == H5::PredType::NATIVE_INT64) {
    result.data =
        readDataHelper<int64_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(int64_t);
  } else if (dataType == H5::PredType::NATIVE_UINT64) {
    result.data =
        readDataHelper<uint64_t>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(uint64_t);
  } else if (dataType == H5::PredType::NATIVE_INT) {
    result.data =
        readDataHelper<int>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(int);
  } else if (dataType == H5::PredType::NATIVE_UINT) {
    result.data =
        readDataHelper<unsigned int>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(unsigned int);
  } else if (dataType == H5::PredType::NATIVE_LONG) {
    result.data =
        readDataHelper<long>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(long);
  } else if (dataType == H5::PredType::NATIVE_ULONG) {
    result.data = readDataHelper<unsigned long>(
        dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(unsigned long);
  } else if (dataType == H5::PredType::NATIVE_LLONG) {
    result.data =
        readDataHelper<long long>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(long long);
  } else if (dataType == H5::PredType::NATIVE_ULLONG) {
    result.data = readDataHelper<unsigned long long>(
        dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(unsigned long long);
  } else if (dataType == H5::PredType::NATIVE_UCHAR) {
    result.data = readDataHelper<unsigned char>(
        dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(unsigned char);
  } else if (dataType == H5::PredType::NATIVE_USHORT) {
    result.data = readDataHelper<unsigned short>(
        dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(unsigned short);
  } else if (dataType == H5::PredType::NATIVE_CHAR) {
    result.data =
        readDataHelper<char>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(char);
  } else if (dataType == H5::PredType::NATIVE_SHORT) {
    result.data =
        readDataHelper<short>(dataset, numElements, memspace, dataspace);
    result.typeIndex = typeid(short);
  } else if (dataType.getClass() == H5T_COMPOUND) {
    if (!result.baseDataType.isCompound()) {
      throw std::runtime_error(
          "Unsupported data type: compound data types are only supported if "
          "all members are scalar numeric types");
    }
    // Compound data is returned as the raw bytes of the values in the
    // memory layout described by result.baseDataType (members and
    // compoundSize), i.e., it can be reinterpreted as an array of the
    // corresponding C++ struct
    const size_t compoundSize = result.baseDataType.compoundSize;
    std::vector<uint8_t> buffer(numElements * compoundSize);
    try {
      H5::DataType memType = getNativeType(result.baseDataType);
      dataset.read(buffer.data(), memType, memspace, dataspace);
    } catch (const H5::Exception& error) {
      throw std::runtime_error("Failed to read compound data: "
                               + error.getDetailMsg());
    }
    result.data = buffer;
    result.typeIndex = typeid(uint8_t);
  } else {
    throw std::runtime_error("Unsupported data type");
  }
  // Return the result
  return result;
}

Status HDF5IO::createAttribute(const IO::BaseDataType& type,
                               const void* data,
                               const std::string& path,
                               const std::string& name,
                               const SizeType& size)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  // For array attributes (size > 1), use the underlying element type (not
  // ArrayType) with a 1D dataspace when the array length was historically
  // encoded via BaseDataType::typeSize (legacy behavior). If the caller
  // supplies a distinct element type (e.g., fixed-length array elements with
  // typeSize > 1), preserve it instead of flattening.
  IO::BaseDataType elementType =
      (size > 1  // array data indicated by size > 1
       && type.type != IO::BaseDataType::Type::T_STR  // non-string types
       && type.type != IO::BaseDataType::Type::V_STR  // non-string types
       && type.typeSize == static_cast<SizeType>(size)  // array-size in type
       )
      ? IO::BaseDataType(type.type,
                         1)  // flatten element type for array attribute
      : type;  // otherwise use the provided type as-is
  DataType H5type = getH5Type(elementType);
  DataType origType = getNativeType(elementType);

  DataSpace attr_dataspace;
  if (size > 1) {
    hsize_t dims = static_cast<hsize_t>(size);
    attr_dataspace = DataSpace(1, &dims);  // Create 1D dataspace of size 'dims'
  } else {
    attr_dataspace = DataSpace(H5S_SCALAR);
  }

  auto manage_attribute = [&](H5Object& loc)
  {
    Attribute attr = loc.attrExists(name)
        ? loc.openAttribute(name)
        : loc.createAttribute(name, H5type, attr_dataspace);
    attr.write(origType, data);
    return Status::Success;
  };

  // open the group or dataset
  H5O_type_t objectType = getH5ObjectType(path);
  if (objectType == H5O_TYPE_GROUP) {
    Group gloc = m_file->openGroup(path);
    return manage_attribute(gloc);
  } else if (objectType == H5O_TYPE_DATASET) {
    DataSet dloc = m_file->openDataSet(path);
    return manage_attribute(dloc);
  }

  return Status::Failure;  // not a valid dataset or group type
}

Status HDF5IO::createAttribute(const std::string& data,
                               const std::string& path,
                               const std::string& name,
                               const bool overwrite)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  const IO::BaseDataType strType(IO::BaseDataType::Type::V_STR);
  DataType H5type = getH5Type(strType);
  DataType nativeType = getNativeType(strType);

  auto manage_attribute = [&](H5Object& loc)
  {
    try {
      if (loc.attrExists(name)) {
        if (overwrite) {
          loc.removeAttr(name);
        } else {
          return Status::Failure;  // Don't allow overwriting
        }
      }

      // Create dataspace for scalar
      DataSpace attr_dataspace(H5S_SCALAR);

      // Create the attribute
      Attribute attr = loc.createAttribute(name, H5type, attr_dataspace);

      // Write the scalar string data
      const char* dataPtr = data.c_str();
      attr.write(nativeType, &dataPtr);

    } catch (const GroupIException& error) {
      error.printErrorStack();
      return Status::Failure;
    } catch (const AttributeIException& error) {
      error.printErrorStack();
      return Status::Failure;
    } catch (const FileIException& error) {
      error.printErrorStack();
      return Status::Failure;
    } catch (const DataSetIException& error) {
      error.printErrorStack();
      return Status::Failure;
    }
    return Status::Success;
  };

  // Open the group or dataset
  H5O_type_t objectType = getH5ObjectType(path);
  if (objectType == H5O_TYPE_GROUP) {
    Group gloc = m_file->openGroup(path);
    return manage_attribute(gloc);
  } else if (objectType == H5O_TYPE_DATASET) {
    DataSet dloc = m_file->openDataSet(path);
    return manage_attribute(dloc);
  }

  return Status::Failure;  // Not a valid dataset or group type
}

Status HDF5IO::createAttribute(const std::vector<std::string>& data,
                               const std::string& path,
                               const std::string& name,
                               const bool overwrite)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  const IO::BaseDataType strType(IO::BaseDataType::Type::V_STR);
  DataType H5type = getH5Type(strType);
  DataType nativeType = getNativeType(strType);

  auto manage_attribute = [&](H5Object& loc)
  {
    try {
      if (loc.attrExists(name)) {
        if (overwrite) {
          // Delete the existing attribute
          loc.removeAttr(name);
        } else {
          return Status::Failure;  // don't allow overwriting
        }
      }

      // Create dataspace based on number of strings
      hsize_t dims[1];
      dims[0] = data.size();
      DataSpace attr_dataspace(1, dims);

      // Create the attribute
      Attribute attr = loc.createAttribute(name, H5type, attr_dataspace);

      // Write the data directly from the vector of strings.
      // Note: c_str() pointers are valid only while 'data' is unchanged.
      std::vector<const char*> dataPtrs(data.size());
      std::transform(data.begin(),
                     data.end(),
                     dataPtrs.begin(),
                     [](const std::string& str) { return str.c_str(); });
      attr.write(nativeType, dataPtrs.data());

    } catch (const GroupIException& error) {
      error.printErrorStack();
      return Status::Failure;
    } catch (const AttributeIException& error) {
      error.printErrorStack();
      return Status::Failure;
    } catch (const FileIException& error) {
      error.printErrorStack();
      return Status::Failure;
    } catch (const DataSetIException& error) {
      error.printErrorStack();
      return Status::Failure;
    }
    return Status::Success;
  };

  // open the group or dataset
  H5O_type_t objectType = getH5ObjectType(path);
  if (objectType == H5O_TYPE_GROUP) {
    Group gloc = m_file->openGroup(path);
    return manage_attribute(gloc);
  } else if (objectType == H5O_TYPE_DATASET) {
    DataSet dloc = m_file->openDataSet(path);
    return manage_attribute(dloc);
  }

  return Status::Failure;  // not a valid dataset or group type
}

Status HDF5IO::createReferenceAttribute(const std::string& referencePath,
                                        const std::string& path,
                                        const std::string& name)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  auto manage_attribute = [&](H5Object& loc)
  {
    try {
      Attribute attr = loc.attrExists(name)
          ? loc.openAttribute(name)
          : loc.createAttribute(
                name, H5::PredType::STD_REF_OBJ, DataSpace(H5S_SCALAR));

      hobj_ref_t rdata;
      m_file->reference(&rdata, referencePath.c_str());

      attr.write(H5::PredType::STD_REF_OBJ, &rdata);
    } catch (const H5::Exception& error) {
      error.printErrorStack();
      return Status::Failure;
    }
    return Status::Success;
  };

  // open the group or dataset
  H5O_type_t objectType = getH5ObjectType(path);
  if (objectType == H5O_TYPE_GROUP) {
    Group gloc = m_file->openGroup(path);
    return manage_attribute(gloc);
  } else if (objectType == H5O_TYPE_DATASET) {
    DataSet dloc = m_file->openDataSet(path);
    return manage_attribute(dloc);
  }

  return Status::Failure;  // not a valid dataset or group type
}

Status HDF5IO::createGroup(const std::string& path)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  try {
    m_file->createGroup(path);
  } catch (const FileIException& error) {
    error.printErrorStack();
    return Status::Failure;
  } catch (const GroupIException& error) {
    error.printErrorStack();
    return Status::Failure;
  }
  return Status::Success;
}

Status HDF5IO::createGroupIfDoesNotExist(const std::string& path)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }
  try {
    m_file->childObjType(path);
  } catch (const FileIException&) {
    return createGroup(path);
  }
  return Status::Success;
}

/** Creates a link to another location in the file */
Status HDF5IO::createLink(const std::string& path, const std::string& reference)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }
  if (!objectExists(reference)) {
    std::cerr << "HDF5IO::createLink Reference target does not exist: "
              << reference << std::endl;
    return Status::Failure;  // Reference target must exist
  }

  herr_t error = H5Lcreate_soft(reference.c_str(),
                                m_file->getLocId(),
                                path.c_str(),
                                H5P_DEFAULT,
                                H5P_DEFAULT);

  return intToStatus(error);
}

Status HDF5IO::createReferenceDataSet(
    const std::string& path,
    const std::vector<std::string>& references,
    const SizeType& chunkSize)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  const hsize_t size = references.size();
  std::vector<hobj_ref_t> rdata(references.size());
  for (SizeType i = 0; i < references.size(); i++) {
    m_file->reference(&rdata[i], references[i].c_str());
  }

  // A chunk size of 0 creates a dataset with a fixed size (contiguous layout)
  const hsize_t maxSize = chunkSize > 0 ? H5S_UNLIMITED : size;
  hid_t space = H5Screate_simple(1, &size, &maxSize);
  hid_t dcpl = H5Pcreate(H5P_DATASET_CREATE);
  if (chunkSize > 0) {
    const hsize_t chunk = static_cast<hsize_t>(chunkSize);
    H5Pset_chunk(dcpl, 1, &chunk);
  }

  hid_t dset = H5Dcreate(m_file->getLocId(),
                         path.c_str(),
                         H5T_STD_REF_OBJ,
                         space,
                         H5P_DEFAULT,
                         dcpl,
                         H5P_DEFAULT);
  H5Pclose(dcpl);
  if (dset < 0) {
    H5Sclose(space);
    return Status::Failure;
  }

  herr_t writeStatus = 0;
  if (size > 0) {
    writeStatus = H5Dwrite(dset,
                           H5T_STD_REF_OBJ,
                           H5S_ALL,
                           H5S_ALL,
                           H5P_DEFAULT,
                           static_cast<const void*>(rdata.data()));
  }

  herr_t dsetStatus = H5Dclose(dset);
  if (intToStatus(dsetStatus) == Status::Failure) {
    return Status::Failure;
  }

  herr_t spaceStatus = H5Sclose(space);
  if (intToStatus(spaceStatus) == Status::Failure) {
    return Status::Failure;
  }

  return intToStatus(writeStatus);
}

Status HDF5IO::createScalarDataSet(const IO::BaseDataType& type,
                                   const void* data,
                                   const std::string& path)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }
  if (data == nullptr) {
    std::cerr << "HDF5IO::createScalarDataSet: data must not be null for "
              << path << std::endl;
    return Status::Failure;
  }
  if (type.type == IO::BaseDataType::Type::T_STR
      || type.type == IO::BaseDataType::Type::V_STR || type.typeSize != 1)
  {
    std::cerr << "HDF5IO::createScalarDataSet: only scalar numeric types are "
                 "supported for "
              << path << ". Use createStringDataSet for strings." << std::endl;
    return Status::Failure;
  }

  DataType H5type = getH5Type(type);
  DataType nativeType = getNativeType(type);
  DataSpace dSpace(H5S_SCALAR);

  try {
    H5::DataSet dataset = m_file->createDataSet(path, H5type, dSpace);
    dataset.write(data, nativeType);
  } catch (const H5::Exception& error) {
    std::cerr << "HDF5IO::createScalarDataSet failed to create " << path << ": "
              << error.getDetailMsg() << std::endl;
    return Status::Failure;
  }
  return Status::Success;
}

Status HDF5IO::createStringDataSet(const std::string& path,
                                   const std::string& value)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  // HDF5 doesn't support fixed-length strings of size 0, so empty strings are
  // stored with size 1 (null-padded, i.e., read back as an empty string)
  DataType H5type =
      getH5Type(IO::BaseDataType::STR(std::max<SizeType>(value.length(), 1)));
  DataSpace dSpace(H5S_SCALAR);

  try {
    H5::DataSet dataset = m_file->createDataSet(path, H5type, dSpace);
    dataset.write(value.c_str(), H5type);
  } catch (const H5::Exception& error) {
    std::cerr << "HDF5IO::createStringDataSet failed to create " << path << ": "
              << error.getDetailMsg() << std::endl;
    return Status::Failure;
  }

  return Status::Success;
}

Status HDF5IO::createStringDataSet(const std::string& path,
                                   const std::vector<std::string>& values)
{
  if (!canModifyObjects()) {
    return Status::Failure;
  }

  std::unique_ptr<IO::BaseRecordingData> dataset;
  IO::ArrayDataSetConfig config(
      IO::BaseDataType::V_STR, SizeArray {values.size()}, SizeArray {1});
  try {
    dataset = createArrayDataSet(config, path);
    if (!dataset) {
      return Status::Failure;
    }
  } catch (const std::runtime_error&) {
    return Status::Failure;
  }

  dataset->writeDataBlock(SizeArray {values.size()},
                          SizeArray {0},
                          IO::BaseDataType::V_STR,
                          values);

  return Status::Success;
}

Status HDF5IO::startRecording()
{
  return startRecording(m_disableSWMRMode);
}

Status HDF5IO::startRecording(bool disableSWMRMode)
{
  if (!m_opened) {
    return Status::Failure;
  }
  m_disableSWMRMode = disableSWMRMode;
  // Call the base class method to pre-finalize all recording objects
  Status status = BaseIO::startRecording();
  // Start SWMR mode if it is not disabled
  if (!m_disableSWMRMode) {
    herr_t swmr_status = H5Fstart_swmr_write(m_file->getId());
    status = status && intToStatus(swmr_status);
  }
  return status;
}

Status HDF5IO::stopRecording()
{
  // Call the base class method to finalize all recording objects
  Status baseStatus = BaseIO::stopRecording();

  // if SWMR mode is disabled, stopping the recording will leave the file open
  if (!m_disableSWMRMode) {
    close();  // SWMR mode cannot be disabled so close the file
  } else {
    this->flush();
  }

  return baseStatus;
}

bool HDF5IO::canModifyObjects()
{
  // check if the file is opened
  if (!m_opened) {
    return false;
  }

  // Query the file intent flags
  unsigned int intent = 0;
  herr_t status = H5Fget_intent(m_file->getId(), &intent);
  if (status < 0) {
    return false;
  }

  // H5F_ACC_RDONLY == 0x0000, so we cannot test for it with a bitmask.
  // Instead, a file is writable only when H5F_ACC_RDWR is set.
  bool isWritable = (intent & H5F_ACC_RDWR) != 0;

  // SWMR write mode also prevents structural modifications
  bool inSWMRMode = (intent & (H5F_ACC_SWMR_READ | H5F_ACC_SWMR_WRITE)) != 0;

  return isWritable && !inSWMRMode;
}

bool HDF5IO::objectExists(const std::string& path) const
{
  htri_t exists = H5Lexists(m_file->getId(), path.c_str(), H5P_DEFAULT);
  if (exists > 0) {
    return true;
  } else {
    return false;
  }
}

bool HDF5IO::isLink(const std::string& path) const
{
  if (!objectExists(path)) {
    return false;
  }
  H5L_info_t info;
  if (H5Lget_info(m_file->getId(), path.c_str(), &info, H5P_DEFAULT) < 0) {
    return false;
  }
  return info.type == H5L_TYPE_SOFT || info.type == H5L_TYPE_EXTERNAL;
}

bool HDF5IO::attributeExists(const std::string& path) const
{
  auto attributePtr = this->getAttribute(path);
  return (attributePtr != nullptr);
}

std::vector<std::pair<std::string, StorageObjectType>>
HDF5IO::getStorageObjects(const std::string& path,
                          const StorageObjectType& objectType) const

{
  std::vector<std::pair<std::string, StorageObjectType>> objects;

  H5O_type_t h5Type = getH5ObjectType(path);
  if (h5Type == H5O_TYPE_GROUP) {
    H5::Group group = m_file->openGroup(path);
    hsize_t num_objs = group.getNumObjs();
    for (hsize_t i = 0; i < num_objs; ++i) {
      std::string objName = group.getObjnameByIdx(i);
      H5G_obj_t objType = group.getObjTypeByIdx(i);
      StorageObjectType storageObjectType;
      switch (objType) {
        case H5G_GROUP:
          storageObjectType = StorageObjectType::Group;
          break;
        case H5G_DATASET:
          storageObjectType = StorageObjectType::Dataset;
          break;
        default:
          storageObjectType = StorageObjectType::Undefined;
      }
      if (storageObjectType == objectType
          || objectType == StorageObjectType::Undefined)
      {
        objects.emplace_back(objName, storageObjectType);
      }
    }

    // Include attributes for groups
    if (objectType == StorageObjectType::Attribute
        || objectType == StorageObjectType::Undefined)
    {
      unsigned int numAttrs = static_cast<unsigned int>(group.getNumAttrs());
      for (unsigned int i = 0; i < numAttrs; ++i) {
        H5::Attribute attr = group.openAttribute(i);
        objects.emplace_back(attr.getName(), StorageObjectType::Attribute);
      }
    }
  } else if (h5Type == H5O_TYPE_DATASET) {
    if (objectType == StorageObjectType::Attribute
        || objectType == StorageObjectType::Undefined)
    {
      H5::DataSet dataset = m_file->openDataSet(path);
      unsigned int numAttrs = static_cast<unsigned int>(dataset.getNumAttrs());
      for (unsigned int i = 0; i < numAttrs; ++i) {
        H5::Attribute attr = dataset.openAttribute(i);
        objects.emplace_back(attr.getName(), StorageObjectType::Attribute);
      }
    }
  }

  return objects;
}

SizeArray HDF5IO::getStorageObjectShape(const std::string& path) const
{
  // Check the object type and handle groups and missing objects
  auto objectType = getStorageObjectType(path);
  if (objectType == StorageObjectType::Group) {
    return SizeArray();  // Groups don't have a shape
  } else if (objectType == StorageObjectType::Undefined) {
    throw std::runtime_error("HDF5IO::getStorageObjectShape: Object at '" + path
                             + "' does not exist.");
  }

  // For datasets and attributes, get the dataspace and extract the dimensions
  H5::DataSpace dataspace;
  try {
    H5::DataSet dataset = m_file->openDataSet(path);
    dataspace = dataset.getSpace();
  } catch (H5::Exception&) {
    // Read the attribute
    std::unique_ptr<H5::Attribute> attributePtr = this->getAttribute(path);
    dataspace = attributePtr->getSpace();
  }
  const int rank = dataspace.getSimpleExtentNdims();
  std::vector<hsize_t> dims(static_cast<size_t>(rank));
  dataspace.getSimpleExtentDims(dims.data());

  return SizeArray(dims.begin(), dims.end());
}

SizeArray HDF5IO::getStorageObjectChunking(const std::string& path) const
{
  // First check what type of object we're dealing with
  StorageObjectType objectType = getStorageObjectType(path);

  // Only datasets can have chunking - return empty for groups and attributes
  if (objectType != StorageObjectType::Dataset) {
    return SizeArray();
  }

  try {
    H5::DataSet dataset = m_file->openDataSet(path);
    H5::DSetCreatPropList plist = dataset.getCreatePlist();

    // Check if the dataset is chunked
    if (plist.getLayout() != H5D_CHUNKED) {
      return SizeArray();
    }

    // Get the chunk dimensions
    int rank = dataset.getSpace().getSimpleExtentNdims();
    std::vector<hsize_t> chunk_dims(static_cast<size_t>(rank));
    plist.getChunk(rank, chunk_dims.data());

    return SizeArray(chunk_dims.begin(), chunk_dims.end());
  } catch (H5::Exception& e) {
    std::cerr << "HDF5IO::getStorageObjectChunking: Could not get chunking for "
                 "dataset at "
              << path << ": " << e.getDetailMsg() << std::endl;
    return SizeArray();
  }
}

AQNWB::IO::BaseDataType HDF5IO::getStorageObjectDataType(
    const std::string& path) const
{
  StorageObjectType objType = getStorageObjectType(path);

  // Handle datasets
  if (objType == StorageObjectType::Dataset) {
    try {
      H5::DataSet dataset = m_file->openDataSet(path);
      H5::DataType dataType = dataset.getDataType();
      return getBaseDataType(dataType);
    } catch (H5::Exception& e) {
      throw std::runtime_error(
          "HDF5IO::getStorageObjectDataType: Could not get data type for "
          + Types::storageObjectTypeToString(objType) + " at '" + path
          + "': " + e.getDetailMsg());
    }
  }

  // Handle attributes
  if (objType == StorageObjectType::Attribute) {
    try {
      std::unique_ptr<H5::Attribute> attributePtr = getAttribute(path);
      if (!attributePtr) {
        throw std::runtime_error(
            "HDF5IO::getStorageObjectDataType: Could not open "
            + Types::storageObjectTypeToString(objType) + " at '" + path + "'");
      }
      H5::DataType dataType = attributePtr->getDataType();
      return getBaseDataType(dataType);
    } catch (H5::Exception& e) {
      throw std::runtime_error(
          "HDF5IO::getStorageObjectDataType: Could not get data type for "
          + Types::storageObjectTypeToString(objType) + " at '" + path
          + "': " + e.getDetailMsg());
    }
  }

  // Groups don't have data types
  throw std::runtime_error("HDF5IO::getStorageObjectDataType: Object at '"
                           + path + "' is a "
                           + Types::storageObjectTypeToString(objType)
                           + ". Groups do not have data types.");
}

std::shared_ptr<AQNWB::IO::BaseRecordingData> HDF5IO::getDataSetImpl(
    const std::string& path)
{
  std::unique_ptr<DataSet> data;

  if (!m_opened)
    return nullptr;

  try {
    data = std::make_unique<H5::DataSet>(m_file->openDataSet(path));
    return std::make_shared<HDF5RecordingData>(std::move(data));
  } catch (const DataSetIException& error) {
    error.printErrorStack();
    return nullptr;
  } catch (const FileIException& error) {
    error.printErrorStack();
    return nullptr;
  } catch (const DataSpaceIException& error) {
    error.printErrorStack();
    return nullptr;
  }
}

std::unique_ptr<AQNWB::IO::BaseRecordingData> HDF5IO::createArrayDataSet(
    const IO::BaseArrayDataSetConfig& config, const std::string& path)
{
  if (!canModifyObjects()) {
    throw std::runtime_error(
        "Cannot create dataset at '" + path
        + "' because objects cannot be modified in this file.");
  }

  // Check if this is a link configuration
  if (config.isLink()) {
    const IO::LinkArrayDataSetConfig* linkConfig =
        dynamic_cast<const IO::LinkArrayDataSetConfig*>(&config);
    if (linkConfig) {
      Status status = createLink(path, linkConfig->getTargetPath());
      if (status != Status::Success) {
        throw std::runtime_error("Failed to create link from " + path + " to "
                                 + linkConfig->getTargetPath());
      }
      // Return nullptr for links as they don't provide a recordable dataset
      return nullptr;
    }
  }

  // Regular dataset creation
  const IO::ArrayDataSetConfig* arrayConfig =
      dynamic_cast<const IO::ArrayDataSetConfig*>(&config);
  if (!arrayConfig) {
    throw std::runtime_error(
        "Invalid configuration type for dataset creation. Expected "
        "ArrayDataSetConfig or LinkArrayDataSetConfig.");
  }

  std::unique_ptr<DataSet> data;
  DSetCreatPropList prop;
  DataType H5type = getH5Type(arrayConfig->getType());

  const SizeArray& size = arrayConfig->getShape();
  const SizeArray& chunking = arrayConfig->getChunking();

  SizeType dimension = size.size();
  if (dimension < 1) {
    throw std::runtime_error("Invalid dimension size");
  }

  // Ensure chunking is properly allocated and has at least 'dimension' elements
  assert(chunking.size() >= dimension);

  // Use vectors to support an arbitrary number of dimensions
  std::vector<hsize_t> dims(dimension), chunk_dims(dimension),
      max_dims(dimension);

  for (SizeType i = 0; i < dimension; i++) {
    dims[i] = static_cast<hsize_t>(size[i]);
    if (chunking[i] > 0) {
      chunk_dims[i] = static_cast<hsize_t>(chunking[i]);
      max_dims[i] = H5S_UNLIMITED;
    } else {
      chunk_dims[i] = static_cast<hsize_t>(size[i]);
      max_dims[i] = static_cast<hsize_t>(size[i]);
    }
  }

  try {
    DataSpace dSpace(static_cast<int>(dimension), dims.data(), max_dims.data());
    prop.setChunk(static_cast<int>(dimension), chunk_dims.data());

    // Apply filters if HDF5ArrayDataSetConfig is used
    const HDF5ArrayDataSetConfig* hdf5Config =
        dynamic_cast<const HDF5ArrayDataSetConfig*>(&config);
    if (hdf5Config) {
      for (const auto& filter : hdf5Config->getFilters()) {
        prop.setFilter(filter.filter_id,
                       0,
                       static_cast<size_t>(filter.cd_values.size()),
                       filter.cd_values.data());
      }
    }

    data = std::make_unique<DataSet>(
        m_file->createDataSet(path, H5type, dSpace, prop));
  } catch (const H5::Exception& e) {
    throw std::runtime_error("Failed to create dataset at path '" + path
                             + "': " + e.getDetailMsg());
  }

  return std::make_unique<HDF5RecordingData>(std::move(data));
}

H5O_type_t HDF5IO::getH5ObjectType(const std::string& path) const
{
  H5O_info_t objInfo;  // Structure to hold information about the object
  herr_t status;

  // Don't print the HDF5 error stack if the object doesn't exist
  H5E_BEGIN_TRY
  {
#if H5_VERS_MAJOR > 1 || (H5_VERS_MAJOR == 1 && H5_VERS_MINOR >= 12)
    status = H5Oget_info_by_name(
        m_file->getId(), path.c_str(), &objInfo, H5O_INFO_BASIC, H5P_DEFAULT);
#else
    status = H5Oget_info_by_name(
        m_file->getId(), path.c_str(), &objInfo, H5P_DEFAULT);
#endif
  }
  H5E_END_TRY

  // Check if the object exists
  if (status < 0) {
    // Return a special value indicating the object does not exist
    return H5O_TYPE_UNKNOWN;
  }

  // Get the object type
  H5O_type_t objectType = objInfo.type;

  return objectType;
}

H5::DataType HDF5IO::getNativeType(IO::BaseDataType type)
{
  H5::DataType baseType;

  switch (type.type) {
    case IO::BaseDataType::Type::T_I8:
      baseType = H5::PredType::NATIVE_INT8;
      break;
    case IO::BaseDataType::Type::T_I16:
      baseType = H5::PredType::NATIVE_INT16;
      break;
    case IO::BaseDataType::Type::T_I32:
      baseType = H5::PredType::NATIVE_INT32;
      break;
    case IO::BaseDataType::Type::T_I64:
      baseType = H5::PredType::NATIVE_INT64;
      break;
    case IO::BaseDataType::Type::T_U8:
      baseType = H5::PredType::NATIVE_UINT8;
      break;
    case IO::BaseDataType::Type::T_U16:
      baseType = H5::PredType::NATIVE_UINT16;
      break;
    case IO::BaseDataType::Type::T_U32:
      baseType = H5::PredType::NATIVE_UINT32;
      break;
    case IO::BaseDataType::Type::T_U64:
      baseType = H5::PredType::NATIVE_UINT64;
      break;
    case IO::BaseDataType::Type::T_F32:
      baseType = H5::PredType::NATIVE_FLOAT;
      break;
    case IO::BaseDataType::Type::T_F64:
      baseType = H5::PredType::NATIVE_DOUBLE;
      break;
    case IO::BaseDataType::Type::T_STR: {
      H5::StrType strType(H5::PredType::C_S1, type.typeSize);
      strType.setCset(H5T_CSET_UTF8);
      return strType;
    }
    case IO::BaseDataType::Type::V_STR: {
      H5::StrType strType(H5::PredType::C_S1,
                          static_cast<size_t>(H5T_VARIABLE));
      strType.setCset(H5T_CSET_UTF8);
      return strType;
    }
    case IO::BaseDataType::Type::T_COMPOUND: {
      H5::CompType compType(static_cast<size_t>(type.compoundSize));
      for (const auto& member : type.members) {
        compType.insertMember(member.name,
                              static_cast<size_t>(member.offset),
                              getNativeType(IO::BaseDataType(member.type)));
      }
      return compType;
    }
    default:
      baseType = H5::PredType::NATIVE_INT32;
  }

  if (type.typeSize > 1) {
    hsize_t size = type.typeSize;
    return H5::ArrayType(baseType, 1, &size);
  } else {
    return baseType;
  }
}

hid_t HDF5IO::getNativeNumericTypeId(const IO::BaseDataType& type)
{
  if (type.typeSize != 1) {
    return H5I_INVALID_HID;  // array types have no predefined native type
  }
  switch (type.type) {
    case IO::BaseDataType::Type::T_I8:
      return H5T_NATIVE_INT8;
    case IO::BaseDataType::Type::T_I16:
      return H5T_NATIVE_INT16;
    case IO::BaseDataType::Type::T_I32:
      return H5T_NATIVE_INT32;
    case IO::BaseDataType::Type::T_I64:
      return H5T_NATIVE_INT64;
    case IO::BaseDataType::Type::T_U8:
      return H5T_NATIVE_UINT8;
    case IO::BaseDataType::Type::T_U16:
      return H5T_NATIVE_UINT16;
    case IO::BaseDataType::Type::T_U32:
      return H5T_NATIVE_UINT32;
    case IO::BaseDataType::Type::T_U64:
      return H5T_NATIVE_UINT64;
    case IO::BaseDataType::Type::T_F32:
      return H5T_NATIVE_FLOAT;
    case IO::BaseDataType::Type::T_F64:
      return H5T_NATIVE_DOUBLE;
    default:
      return H5I_INVALID_HID;
  }
}

H5::DataType HDF5IO::toNativeNumericType(const H5::DataType& type)
{
  const H5T_class_t typeClass = type.getClass();
  if (typeClass != H5T_INTEGER && typeClass != H5T_FLOAT) {
    return type;
  }
  // The H5::DataType takes ownership of the new id
  const hid_t nativeId = H5Tget_native_type(type.getId(), H5T_DIR_ASCEND);
  if (nativeId < 0) {
    return type;
  }
  return H5::DataType(nativeId);
}

AQNWB::IO::BaseDataType HDF5IO::getBaseDataType(const H5::DataType& nativeType)
{
  // Classify integers and floats by their class, size, and sign, which also
  // covers non-native types (e.g., big-endian types in files written on other
  // systems). HDF5 converts them to the native type when reading.
  const H5T_class_t typeClass = nativeType.getClass();
  if (typeClass == H5T_INTEGER) {
    const bool isSigned = H5Tget_sign(nativeType.getId()) == H5T_SGN_2;
    switch (nativeType.getSize()) {
      case 1:
        return IO::BaseDataType(isSigned ? IO::BaseDataType::Type::T_I8
                                         : IO::BaseDataType::Type::T_U8);
      case 2:
        return IO::BaseDataType(isSigned ? IO::BaseDataType::Type::T_I16
                                         : IO::BaseDataType::Type::T_U16);
      case 4:
        return IO::BaseDataType(isSigned ? IO::BaseDataType::Type::T_I32
                                         : IO::BaseDataType::Type::T_U32);
      case 8:
        return IO::BaseDataType(isSigned ? IO::BaseDataType::Type::T_I64
                                         : IO::BaseDataType::Type::T_U64);
      default:
        break;
    }
  } else if (typeClass == H5T_FLOAT) {
    if (nativeType.getSize() == 4) {
      return IO::BaseDataType(IO::BaseDataType::Type::T_F32);
    } else if (nativeType.getSize() == 8) {
      return IO::BaseDataType(IO::BaseDataType::Type::T_F64);
    }
  }
  if (typeClass == H5T_STRING) {
    if (nativeType.isVariableStr()) {
      return IO::BaseDataType(IO::BaseDataType::Type::V_STR);
    } else {
      // Fixed length string: get the size
      size_t size = nativeType.getSize();
      return IO::BaseDataType(IO::BaseDataType::Type::T_STR, size);
    }
  } else if (nativeType.getClass() == H5T_COMPOUND) {
    // Compound type: get the members and their offsets
    H5::CompType compType(nativeType.getId());
    std::vector<IO::BaseDataType::CompoundMember> members;
    for (int i = 0; i < compType.getNmembers(); ++i) {
      const unsigned memberIndex = static_cast<unsigned>(i);
      const H5::DataType memberType = compType.getMemberDataType(memberIndex);
      const H5T_class_t memberClass = memberType.getClass();
      if (memberClass != H5T_INTEGER && memberClass != H5T_FLOAT) {
        // Compound types with non-numeric members (e.g., references or
        // strings) are not supported. Use the default type as for other
        // unsupported types. readDataset throws for such data.
        return IO::BaseDataType(IO::BaseDataType::Type::T_I32);
      }
      members.push_back(
          {compType.getMemberName(memberIndex),
           getBaseDataType(memberType).type,
           static_cast<SizeType>(compType.getMemberOffset(memberIndex))});
    }
    return IO::BaseDataType::Compound(members, compType.getSize());
  } else if (nativeType.getClass() == H5T_ARRAY) {
    // Array type: get the base type and size
    hid_t nativeTypeId = nativeType.getId();
    H5::ArrayType arrayType(nativeTypeId);
    H5::DataType baseType = arrayType.getSuper();
    // The typeSize is the number of values per element (the product of the
    // array dimensions), not the number of array dimensions
    const int numDims = arrayType.getArrayNDims();
    std::vector<hsize_t> dims(static_cast<size_t>(std::max(numDims, 0)));
    arrayType.getArrayDims(dims.data());
    const hsize_t size = std::accumulate(
        dims.begin(), dims.end(), hsize_t {1}, std::multiplies<hsize_t> {});
    return IO::BaseDataType(getBaseDataType(baseType).type,
                            static_cast<SizeType>(size));
  } else {
    // Default case: return a 32-bit integer type
    return IO::BaseDataType(IO::BaseDataType::Type::T_I32);
  }
}

H5::DataType HDF5IO::getH5Type(IO::BaseDataType type)
{
  H5::DataType baseType;

  switch (type.type) {
    case BaseDataType::Type::T_I8:
      baseType = PredType::STD_I8LE;
      break;
    case BaseDataType::Type::T_I16:
      baseType = PredType::STD_I16LE;
      break;
    case BaseDataType::Type::T_I32:
      baseType = PredType::STD_I32LE;
      break;
    case BaseDataType::Type::T_I64:
      baseType = PredType::STD_I64LE;
      break;
    case BaseDataType::Type::T_U8:
      baseType = PredType::STD_U8LE;
      break;
    case BaseDataType::Type::T_U16:
      baseType = PredType::STD_U16LE;
      break;
    case BaseDataType::Type::T_U32:
      baseType = PredType::STD_U32LE;
      break;
    case BaseDataType::Type::T_U64:
      baseType = PredType::STD_U64LE;
      break;
    case BaseDataType::Type::T_F32:
      baseType = PredType::IEEE_F32LE;
      break;
    case BaseDataType::Type::T_F64:
      baseType = PredType::IEEE_F64LE;
      break;
    case BaseDataType::Type::T_STR: {
      StrType strType(PredType::C_S1, type.typeSize);
      strType.setCset(H5T_CSET_UTF8);
      return strType;
    }
    case BaseDataType::Type::V_STR: {
      StrType strType(PredType::C_S1, static_cast<size_t>(H5T_VARIABLE));
      strType.setCset(H5T_CSET_UTF8);
      return strType;
    }
    case BaseDataType::Type::T_COMPOUND: {
      // Use the same layout in the file as in memory with little-endian
      // member types
      CompType compType(static_cast<size_t>(type.compoundSize));
      for (const auto& member : type.members) {
        compType.insertMember(member.name,
                              static_cast<size_t>(member.offset),
                              getH5Type(BaseDataType(member.type)));
      }
      // Pack the type such that padding bytes of the memory layout are not
      // stored in the file
      compType.pack();
      return compType;
    }
    default:
      return PredType::STD_I32LE;
  }
  if (type.typeSize > 1) {
    hsize_t size = type.typeSize;
    return ArrayType(baseType, 1, &size);
  } else
    return baseType;
}

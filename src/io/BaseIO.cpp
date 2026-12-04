#include <algorithm>
#include <cstddef>
#include <stdexcept>

#include "io/BaseIO.hpp"

#include "Utils.hpp"
#include "io/RecordingObjects.hpp"

using namespace AQNWB::IO;
using namespace AQNWB;

// BaseDataType

BaseDataType::BaseDataType(BaseDataType::Type t, SizeType s)
    : type(t)
    , typeSize(s)
{
}

DataBlockGeneric BaseIO::readCompoundDataset(const std::string& dataPath,
                                             const BaseDataType& memoryType,
                                             const SizeArray& start,
                                             const SizeArray& count,
                                             const SizeArray& stride,
                                             const SizeArray& block)
{
  (void)memoryType;
  (void)start;
  (void)count;
  (void)stride;
  (void)block;
  throw std::runtime_error(
      "BaseIO::readCompoundDataset is not supported by "
      "this IO backend: "
      + dataPath);
}

BaseDataType BaseDataType::Compound(const std::vector<CompoundMember>& members,
                                    SizeType size)
{
  if (members.empty() || size == 0) {
    throw std::invalid_argument(
        "BaseDataType::Compound: A compound type needs at least one member "
        "and a size > 0.");
  }
  for (size_t i = 0; i < members.size(); ++i) {
    const SizeType memberSize = getScalarNumBytes(members[i].type);
    if (memberSize == 0) {
      throw std::invalid_argument("BaseDataType::Compound: The member '"
                                  + members[i].name
                                  + "' must be a scalar numeric type.");
    }
    if (members[i].offset + memberSize > size) {
      throw std::invalid_argument("BaseDataType::Compound: The member '"
                                  + members[i].name
                                  + "' does not fit into the compound size.");
    }
    const std::string& name = members[i].name;
    if (std::any_of(members.begin(),
                    members.begin() + static_cast<std::ptrdiff_t>(i),
                    [&name](const CompoundMember& other)
                    { return other.name == name; }))
    {
      throw std::invalid_argument(
          "BaseDataType::Compound: Duplicate member name '" + name + "'.");
    }
  }
  BaseDataType result(T_COMPOUND, 1);
  result.members = members;
  result.compoundSize = size;
  return result;
}

BaseDataType BaseDataType::STR(SizeType size)
{
  return BaseDataType(T_STR, size);
}

const BaseDataType BaseDataType::U8 = BaseDataType(T_U8, 1);
const BaseDataType BaseDataType::U16 = BaseDataType(T_U16, 1);
const BaseDataType BaseDataType::U32 = BaseDataType(T_U32, 1);
const BaseDataType BaseDataType::U64 = BaseDataType(T_U64, 1);
const BaseDataType BaseDataType::I8 = BaseDataType(T_I8, 1);
const BaseDataType BaseDataType::I16 = BaseDataType(T_I16, 1);
const BaseDataType BaseDataType::I32 = BaseDataType(T_I32, 1);
const BaseDataType BaseDataType::I64 = BaseDataType(T_I64, 1);
const BaseDataType BaseDataType::F32 = BaseDataType(T_F32, 1);
const BaseDataType BaseDataType::F64 = BaseDataType(T_F64, 1);
const BaseDataType BaseDataType::DSTR = BaseDataType(T_STR, DEFAULT_STR_SIZE);

// ArrayDataSetConfig
ArrayDataSetConfig::ArrayDataSetConfig(const BaseDataType& type,
                                       const SizeArray& shape,
                                       const SizeArray& chunking)
    : m_type(type)
    , m_shape(shape)
    , m_chunking(chunking)
{
}

// LinkArrayDataSetConfig
LinkArrayDataSetConfig::LinkArrayDataSetConfig(const std::string& targetPath)
    : m_targetPath(targetPath)
{
}

bool LinkArrayDataSetConfig::targetExists(const BaseIO& io) const
{
  return io.objectExists(m_targetPath);
}

SizeArray LinkArrayDataSetConfig::getTargetShape(const BaseIO& io) const
{
  return io.getStorageObjectShape(m_targetPath);
}

SizeArray LinkArrayDataSetConfig::getTargetChunking(const BaseIO& io) const
{
  return io.getStorageObjectChunking(m_targetPath);
}

BaseDataType LinkArrayDataSetConfig::getTargetDataType(const BaseIO& io) const
{
  return io.getStorageObjectDataType(m_targetPath);
}

Status LinkArrayDataSetConfig::validateTarget(
    const BaseIO& io,
    const std::vector<BaseDataType>& allowedTypes,
    const std::vector<SizeType>& allowedDimensionalities,
    const std::vector<std::string>& requiredAttributes) const
{
  // Check that the target dataset exists
  if (!targetExists(io)) {
    std::cerr << "LinkArrayDataSetConfig::validateTarget: target dataset '"
              << m_targetPath << "' does not exist." << std::endl;
    return Status::Failure;
  }

  // Validate data type if restrictions are specified
  if (!allowedTypes.empty()) {
    BaseDataType targetType;
    try {
      targetType = getTargetDataType(io);
    } catch (const std::runtime_error& e) {
      std::cerr << "LinkArrayDataSetConfig::validateTarget: failed to get "
                   "data type of target dataset '"
                << m_targetPath << "': " << e.what() << std::endl;
      return Status::Failure;
    }
    bool typeMatch = std::any_of(allowedTypes.begin(),
                                 allowedTypes.end(),
                                 [&targetType](const auto& allowed)
                                 { return targetType == allowed; });
    if (!typeMatch) {
      std::cerr << "LinkArrayDataSetConfig::validateTarget: data type of "
                   "target dataset '"
                << m_targetPath << "' is not in the list of allowed types."
                << std::endl;
      return Status::Failure;
    }
  }

  // Validate dimensionality if restrictions are specified
  if (!allowedDimensionalities.empty()) {
    SizeArray shape;
    try {
      shape = getTargetShape(io);
    } catch (const std::runtime_error& e) {
      std::cerr << "LinkArrayDataSetConfig::validateTarget: failed to get "
                   "shape of target dataset '"
                << m_targetPath << "': " << e.what() << std::endl;
      return Status::Failure;
    }
    SizeType ndims = static_cast<SizeType>(shape.size());
    bool dimsMatch =
        std::any_of(allowedDimensionalities.begin(),
                    allowedDimensionalities.end(),
                    [ndims](const auto& allowed) { return ndims == allowed; });
    if (!dimsMatch) {
      std::cerr << "LinkArrayDataSetConfig::validateTarget: dimensionality ("
                << ndims << ") of target dataset '" << m_targetPath
                << "' is not in the list of allowed dimensionalities."
                << std::endl;
      return Status::Failure;
    }
  }

  // Validate required attributes
  for (const auto& attrName : requiredAttributes) {
    std::string attrPath = mergePaths(m_targetPath, attrName);
    if (!io.attributeExists(attrPath)) {
      std::cerr
          << "LinkArrayDataSetConfig::validateTarget: required attribute '"
          << attrName << "' is missing on target dataset '" << m_targetPath
          << "'." << std::endl;
      return Status::Failure;
    }
  }

  return Status::Success;
}

// BaseIO

BaseIO::BaseIO(const std::string& filename)
    : m_filename(filename)
    , m_readyToOpen(true)
    , m_opened(false)
    , m_recording_objects(std::make_shared<RecordingObjects>())
{
}

BaseIO::~BaseIO() {}

Status BaseIO::createCommonNWBAttributes(const std::string& path,
                                         const std::string& objectNamespace,
                                         const std::string& neurodataType)
{
  createAttribute(objectNamespace, path, "namespace");
  createAttribute(generateUuid(), path, "object_id");
  if (neurodataType != "")
    createAttribute(neurodataType, path, "neurodata_type");
  return Status::Success;
}

std::string BaseIO::getFullTypeName(const std::string& path) const
{
  // Read the "namespace" attribute
  AQNWB::IO::DataBlockGeneric namespaceData =
      readAttribute(AQNWB::mergePaths(path, "namespace"));
  auto namespaceBlock =
      AQNWB::IO::DataBlock<std::string>::fromGeneric(namespaceData);
  std::string typeNamespace = namespaceBlock.data[0];

  AQNWB::IO::DataBlockGeneric typeData =
      readAttribute(AQNWB::mergePaths(path, "neurodata_type"));
  auto typeBlock = AQNWB::IO::DataBlock<std::string>::fromGeneric(typeData);
  std::string typeName = typeBlock.data[0];

  // Combine the namespace and type name to get the full class name
  std::string fullClassName = typeNamespace + "::" + typeName;

  // Backward compatibility logic to ensure use of the ElectrodesTable class for
  // reading the electrodes table even ffor NWB <=2.8 where ElectrodesTable was
  // a DynamicTable without its own specific neurodata_type
  if (path == "/general/extracellular_ephys/electrodes"
      && fullClassName == "core::DynamicTable")
  {
    fullClassName = "core::ElectrodesTable";
  }

  // return the result
  return fullClassName;
}

std::unordered_map<std::string, std::string> BaseIO::findTypes(
    const std::string& starting_path,
    const std::unordered_set<std::string>& types,
    SearchMode search_mode,
    bool exclude_starting_path) const
{
  std::unordered_map<std::string, std::string> found_types;

  //
  // Helper function to recursively search for types.
  //
  // This function checks each object's attributes to determine its type and
  // matches it against the given types. If a match is found, it adds the
  // object's path and type to the found_types map.
  //
  // Declared as an internal function to encapsulate the recursive search logic,
  // avoid recursive function call overhead, and reduce the risk of stack
  // overflow.
  //
  // current_path The current path being searched.
  //
  std::function<void(const std::string&)> searchTypes =
      [&](const std::string& current_path)
  {
    // Check if the current object exists as a dataset or group
    if (objectExists(current_path)) {
      // Check if we have a typed object
      if (attributeExists(current_path + "/neurodata_type")
          && attributeExists(current_path + "/namespace"))
      {
        // Read the namespace and neurodata_type attributes
        try {
          auto namespace_attr = DataBlock<std::string>::fromGeneric(
              readAttribute(current_path + "/namespace"));
          auto neurodata_type_attr = DataBlock<std::string>::fromGeneric(
              readAttribute(current_path + "/neurodata_type"));
          // Combine the namespace and neurodata_type attributes
          std::string full_type =
              namespace_attr.data[0] + "::" + neurodata_type_attr.data[0];

          // Check if we should exclude the current path
          bool exclude_start_conditon =
              (exclude_starting_path && (current_path == starting_path));

          // Check if the full type matches any of the given types
          if (types.find(full_type) != types.end() || types.empty()) {
            // Ignore the starting path if exclude_starting_path is true
            if (!exclude_start_conditon) {
              // Add the object's path and type to the found_types map
              found_types[current_path] = full_type;
            }
          }

          // If search_mode is CONTINUE_ON_TYPE, continue searching inside this
          // object or when the current path is the starting path and
          // exclude_starting_path is true
          if (search_mode == SearchMode::CONTINUE_ON_TYPE
              || exclude_start_conditon)
          {
            // Get the list of objects inside the current group to
            // continue the search
            std::vector<std::pair<std::string, StorageObjectType>> objects =
                getStorageObjects(current_path, StorageObjectType::Undefined);
            for (const auto& obj : objects) {
              if (obj.second == StorageObjectType::Group
                  || obj.second == StorageObjectType::Dataset)
              {
                // Recursively continue the search
                searchTypes(AQNWB::mergePaths(current_path, obj.first));
              }
            }
          }
        } catch (...) {
          // Handle any exceptions that occur while reading the attributes
          return;
        }
      }
      // If the object is not a neurodata type then try to continue the search
      else {
        // Get the list of objects inside the current group
        std::vector<std::pair<std::string, StorageObjectType>> objects =
            getStorageObjects(current_path, StorageObjectType::Undefined);
        for (const auto& obj : objects) {
          if (obj.second == StorageObjectType::Group
              || obj.second == StorageObjectType::Dataset)
          {
            searchTypes(AQNWB::mergePaths(current_path, obj.first));
          }
        }
      }
    }
  };

  // Start the recursive search from the starting path
  searchTypes(starting_path);

  return found_types;
}

std::shared_ptr<BaseRecordingData> BaseIO::getDataSet(const std::string& path,
                                                      bool reset)
{
  if (!reset) {
    auto it = m_recordingDataCache.find(path);
    if (it != m_recordingDataCache.end()) {
      return it->second;
    }
  }
  auto dataset = getDataSetImpl(path);
  if (dataset) {
    m_recordingDataCache[path] = dataset;
  }
  return dataset;
}

void BaseIO::clearRecordingDataCache()
{
  m_recordingDataCache.clear();
}

const std::unordered_map<std::string, std::shared_ptr<BaseRecordingData>>&
BaseIO::getRecordingDataCache() const
{
  return m_recordingDataCache;
}

std::string BaseIO::findObject(const std::string& name,
                               const std::string& starting_path) const
{
  // Helper function to check if a path ends with the given name.
  // This ensures we match the full last path component and not just a
  // substring, e.g., searching for "es" should not match "electrodes".
  auto pathEndsWithName = [&name](const std::string& path) -> bool
  {
    if (path.size() < name.size()) {
      return false;
    }
    // Check that the tail of path matches name
    if (path.compare(path.size() - name.size(), name.size(), name) != 0) {
      return false;
    }
    // Ensure that the match is a full path component, i.e., that the
    // character right before the match (if any) is a '/'
    size_t matchStart = path.size() - name.size();
    return (matchStart == 0) || (path[matchStart - 1] == '/');
  };

  // Declared as an internal function to encapsulate the depth-first search
  // logic.
  std::function<std::string(const std::string&)> searchObject =
      [&](const std::string& current_path) -> std::string
  {
    // Check if the current path matches the name we are looking for
    if (pathEndsWithName(current_path)) {
      return current_path;
    }

    // Otherwise, recurse into the children of the current path
    std::vector<std::pair<std::string, StorageObjectType>> objects =
        getStorageObjects(current_path, StorageObjectType::Undefined);
    std::sort(objects.begin(),
              objects.end(),
              [](const auto& lhs, const auto& rhs)
              { return lhs.first < rhs.first; });
    for (const auto& obj : objects) {
      if (obj.second == StorageObjectType::Group
          || obj.second == StorageObjectType::Dataset)
      {
        std::string result =
            searchObject(AQNWB::mergePaths(current_path, obj.first));
        if (!result.empty()) {
          return result;
        }
      }
    }
    return "";
  };

  // Check if the starting path exists before beginning the search.
  if (!objectExists(starting_path)) {
    return "";
  }
  // Start the recursive search from the starting path
  return searchObject(starting_path);
}

// BaseRecordingData

BaseRecordingData::BaseRecordingData() {}

BaseRecordingData::~BaseRecordingData() {}

Status BaseRecordingData::writeReferences(
    const SizeArray& dataShape,
    const SizeArray& positionOffset,
    const std::vector<std::string>& references)
{
  (void)dataShape;
  (void)positionOffset;
  (void)references;
  std::cerr << "BaseRecordingData::writeReferences is not supported by this "
               "IO backend."
            << std::endl;
  return Status::Failure;
}

Status BaseIO::startRecording()
{
  Status status = Status::Success;
  // Finalize all recording objects before starting recording
  auto recording_objects = getRecordingObjects();
  if (recording_objects) {
    Status finalizeStatus = m_recording_objects->finalize();
    status = status && finalizeStatus;
  }
  return status;
}

Status BaseIO::stopRecording()
{
  Status status = Status::Success;
  // Finalize all recording objects before stopping recording
  auto recording_objects = getRecordingObjects();
  if (recording_objects) {
    Status finalizeStatus = recording_objects->finalize();
    if (finalizeStatus != Status::Success) {
      // Log the error but continue with stopping recording
      std::cerr << "Warning: Failed to finalize some recording objects"
                << std::endl;
    }
    status = status && finalizeStatus;
  }
  return status;
}

Status BaseIO::close()
{
  auto recording_objects = getRecordingObjects();
  if (recording_objects) {
    m_recording_objects->clear();
  }
  this->clearRecordingDataCache();
  return Status::Success;
}

// Overload that uses the member variable position (works for simple data
// extension)
Status BaseRecordingData::writeDataBlock(const SizeArray& dataShape,
                                         const BaseDataType& type,
                                         const void* data)
{
  return writeDataBlock(dataShape, m_position, type, data);
}

void BaseRecordingData::initializePosition()
{
  m_position = SizeArray(m_shape.size(), 0);
}

Status BaseRecordingData::setPosition(SizeType position)
{
  // Scalar datasets have no position
  if (m_position.empty()) {
    return Status::Failure;
  }
  m_position[0] = position;
  return Status::Success;
}

Status BaseRecordingData::setPosition(const SizeArray& position)
{
  // The position has one index per dimension; scalar datasets have none
  if (m_position.empty() || position.size() != m_position.size()) {
    return Status::Failure;
  }
  m_position = position;
  return Status::Success;
}

void BaseRecordingData::updatePosition(const SizeArray& dataShape,
                                       const SizeArray& positionOffset)
{
  // Scalar datasets have no position
  if (m_position.empty() || dataShape.empty() || positionOffset.empty()) {
    return;
  }
  m_position[0] = std::max(m_position[0], positionOffset[0] + dataShape[0]);
}

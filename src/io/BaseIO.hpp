#pragma once

#include <algorithm>
#include <any>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#include "Types.hpp"

#define DEFAULT_STR_SIZE 256
#define DEFAULT_ARRAY_SIZE 1

using StorageObjectType = AQNWB::Types::StorageObjectType;
using Status = AQNWB::Types::Status;
using SizeArray = AQNWB::Types::SizeArray;
using SizeType = AQNWB::Types::SizeType;

/*!
 * \namespace AQNWB::IO
 * \brief The namespace for IO components of AqNWB
 */
namespace AQNWB::IO
{
class BaseRecordingData;
class RecordingObjects;
class BaseIO;
}  // namespace AQNWB::IO

namespace AQNWB::IO
{

/**
 * @brief Represents a base data type.
 *
 * This class provides an enumeration of different data types and their
 * corresponding sizes. It also includes handy accessors for commonly used data
 * types.
 */
class BaseDataType
{
public:
  /**
   * @brief Enumeration of different data types.
   */
  enum Type
  {
    T_U8,  ///< Unsigned 8-bit integer
    T_U16,  ///< Unsigned 16-bit integer
    T_U32,  ///< Unsigned 32-bit integer
    T_U64,  ///< Unsigned 64-bit integer
    T_I8,  ///< Signed 8-bit integer
    T_I16,  ///< Signed 16-bit integer
    T_I32,  ///< Signed 32-bit integer
    T_I64,  ///< Signed 64-bit integer
    T_F32,  ///< 32-bit floating point
    T_F64,  ///< 64-bit floating point
    T_STR,  ///< String
    V_STR,  ///< Variable length string
    T_COMPOUND,  ///< Compound (struct) type, see members
  };

  /**
   * @brief A member (field) of a compound data type.
   *
   * Members are scalar numeric types. The layout of a compound value in
   * memory is described by the offset of each member and the total size of
   * the compound type (see compoundSize), e.g., as given by `offsetof` and
   * `sizeof` of a corresponding C++ struct.
   */
  struct CompoundMember
  {
    std::string name;  ///< The name of the member.
    Type type = T_I32;  ///< The (scalar numeric) type of the member.
    SizeType offset = 0;  ///< The offset of the member in bytes.

    /// @brief Equality operator.
    bool operator==(const CompoundMember& other) const
    {
      return name == other.name && type == other.type && offset == other.offset;
    }
  };

  /**
   * @brief Constructs a BaseDataType object with the specified type and size.
   * @param t The data type.
   * @param s The size of the data type.
   */
  // cppcheck-suppress noExplicitConstructor
  BaseDataType(Type t = T_I32, SizeType s = 1);

  Type type;  ///< The data type.
  SizeType typeSize;  ///< The size of the data type.
  /// @brief The members of a compound type (only used for T_COMPOUND).
  std::vector<CompoundMember> members;
  /// @brief The size of a compound value in bytes (only used for T_COMPOUND).
  SizeType compoundSize = 0;

  // handy accessors
  static const BaseDataType U8;  ///< Accessor for unsigned 8-bit integer.
  static const BaseDataType U16;  ///< Accessor for unsigned 16-bit integer.
  static const BaseDataType U32;  ///< Accessor for unsigned 32-bit integer.
  static const BaseDataType U64;  ///< Accessor for unsigned 64-bit integer.
  static const BaseDataType I8;  ///< Accessor for signed 8-bit integer.
  static const BaseDataType I16;  ///< Accessor for signed 16-bit integer.
  static const BaseDataType I32;  ///< Accessor for signed 32-bit integer.
  static const BaseDataType I64;  ///< Accessor for signed 64-bit integer.
  static const BaseDataType F32;  ///< Accessor for 32-bit floating point.
  static const BaseDataType F64;  ///< Accessor for 64-bit floating point.
  static const BaseDataType DSTR;  ///< Accessor for dynamic string.
  static BaseDataType STR(
      SizeType size);  ///< Accessor for string with specified size.

  /**
   * @brief Create a compound data type.
   *
   * Example for a C++ struct:
   * \snippet examples/testCompoundExamples.cpp example_compound_type
   *
   * @param members The members of the compound type. Must be scalar numeric
   * types.
   * @param size The size of a compound value in bytes.
   * @return The compound data type.
   * @throws std::invalid_argument if the members are empty, not scalar
   * numeric types, have duplicate names, or do not fit into size bytes.
   */
  static BaseDataType Compound(const std::vector<CompoundMember>& members,
                               SizeType size);

  /**
   * @brief Check whether this is a compound data type.
   * @return True if the type is T_COMPOUND.
   */
  inline bool isCompound() const { return type == T_COMPOUND; }

  /**
   * @brief Get the number of bytes of a scalar numeric type.
   * @param type The scalar numeric type.
   * @return The number of bytes, or 0 for strings and compound types.
   */
  static SizeType getScalarNumBytes(Type type)
  {
    switch (type) {
      case T_U8:
      case T_I8:
        return 1;
      case T_U16:
      case T_I16:
        return 2;
      case T_U32:
      case T_I32:
      case T_F32:
        return 4;
      case T_U64:
      case T_I64:
      case T_F64:
        return 8;
      case T_STR:
      case V_STR:
      case T_COMPOUND:
        return 0;
    }
    return 0;
  }

  /**
   * @brief Get the number of bytes of a single element of this data type.
   *
   * Numeric types with a typeSize > 1 are arrays of typeSize values per
   * element (see HDF5IO::getH5Type). Variable-length strings are stored as
   * pointers.
   *
   * @return The number of bytes per element.
   */
  SizeType getNumBytes() const
  {
    const SizeType arrayLength = std::max<SizeType>(1, typeSize);
    switch (type) {
      case T_STR:
        return typeSize;
      case V_STR:
        return sizeof(void*);
      case T_COMPOUND:
        return compoundSize * arrayLength;
      default:
        return getScalarNumBytes(type) * arrayLength;
    }
  }

  // Define the equality operator
  bool operator==(const BaseDataType& other) const
  {
    return type == other.type && typeSize == other.typeSize
        && members == other.members && compoundSize == other.compoundSize;
  }

  // Variant data type for representing a single scalar with BaseDataType values
  using BaseDataVariant = AQNWB::Types::ScalarDataVariant;

  // Variant data type for representing any 1D vector with BaseDataType values
  using BaseDataVectorVariant = AQNWB::Types::VectorDataVariant;

  /**
   * @brief Create an empty BaseDataVectorVariant matching the given type.
   *
   * This helper is useful for code that needs to accumulate values for an
   * arbitrary runtime BaseDataType before writing them in batch.
   *
   * @param dataType The runtime data type to create an empty buffer for.
   * @return An empty vector variant matching the given type, or std::monostate
   *         if the type is unsupported.
   */
  static BaseDataVectorVariant createEmptyVectorVariant(
      const BaseDataType& dataType)
  {
    switch (dataType.type) {
      case T_U8:
        return std::vector<uint8_t> {};
      case T_U16:
        return std::vector<uint16_t> {};
      case T_U32:
        return std::vector<uint32_t> {};
      case T_U64:
        return std::vector<uint64_t> {};
      case T_I8:
        return std::vector<int8_t> {};
      case T_I16:
        return std::vector<int16_t> {};
      case T_I32:
        return std::vector<int32_t> {};
      case T_I64:
        return std::vector<int64_t> {};
      case T_F32:
        return std::vector<float> {};
      case T_F64:
        return std::vector<double> {};
      case T_STR:
      case V_STR:
        return std::vector<std::string> {};
      case T_COMPOUND:
        // Compound values are not supported by the vector variant
        break;
    }
    return std::monostate {};
  }

  /**
   * @brief Check whether a CellValue has a type compatible with this data type.
   *
   * Fixed- and variable-length string datasets both accept string values.
   *
   * @param value The cell value to check.
   * @return True if the value's scalar or vector type matches this data type.
   */
  bool isCompatibleCellValue(const Types::CellValue& value) const
  {
    const BaseDataVectorVariant expectedValues =
        createEmptyVectorVariant(*this);
    if (std::holds_alternative<std::monostate>(expectedValues)) {
      return false;
    }

    const SizeType expectedTypeIndex = expectedValues.index();
    return std::visit([expectedTypeIndex](const auto& values)
                      { return values.index() == expectedTypeIndex; },
                      value.value);
  }

  /**
   * @brief Check whether a vector buffer has a type compatible with this data
   * type.
   *
   * Fixed- and variable-length string datasets both accept string buffers.
   *
   * @param buffer The vector buffer to check.
   * @return True if the buffer's element type matches this data type.
   */
  bool isCompatibleVector(const BaseDataVectorVariant& buffer) const
  {
    const BaseDataVectorVariant expectedBuffer =
        createEmptyVectorVariant(*this);
    return !std::holds_alternative<std::monostate>(expectedBuffer)
        && buffer.index() == expectedBuffer.index();
  }

  /**
   * @brief Get the BaseDataType from a std::type_index
   *
   * @param typeIndex The type index for which to determine the BaseDataType
   * @return The corresponding BaseDataType
   * @throws std::runtime_error if the typeIndex does not correspond to a
   * supported data type.
   */
  static BaseDataType fromTypeId(const std::type_index& typeIndex)
  {
    if (typeIndex == typeid(uint8_t)) {
      return BaseDataType(U8);
    } else if (typeIndex == typeid(uint16_t)) {
      return BaseDataType(U16);
    } else if (typeIndex == typeid(uint32_t)) {
      return BaseDataType(U32);
    } else if (typeIndex == typeid(uint64_t)) {
      return BaseDataType(U64);
    } else if (typeIndex == typeid(int8_t)) {
      return BaseDataType(I8);
    } else if (typeIndex == typeid(int16_t)) {
      return BaseDataType(I16);
    } else if (typeIndex == typeid(int32_t)) {
      return BaseDataType(I32);
    } else if (typeIndex == typeid(int64_t)) {
      return BaseDataType(I64);
    } else if (typeIndex == typeid(float)) {
      return BaseDataType(F32);
    } else if (typeIndex == typeid(double)) {
      return BaseDataType(F64);
    } else {
      throw std::runtime_error("Unsupported data type");
    }
  }
};

class DataBlockGeneric;

/**
 * @enum SearchMode
 * @brief Enum class for specifying the search mode for findTypes
 */
enum class SearchMode
{
  /**
   * @brief Stop searching inside an object once a matching type is found.
   */
  STOP_ON_TYPE = 1,
  /**
   * @brief Continue searching inside an object even after a matching type is
   * found.
   */
  CONTINUE_ON_TYPE = 2,
};

/**
 * @brief The access mode for the file.
 */
enum class FileMode
{
  /**
   * @brief Opens the file and overwrites any existing file.
   */
  Overwrite,

  /**
   * @brief Opens the file with both read and write access.
   *
   * Note: This is similar to r+ mode, so the file will not be created if it
   * does not exist.
   */
  ReadWrite,

  /**
   * @brief Opens the file in read only mode.
   *
   * Note: This is similar to r+ mode, so the file will not be created if it
   * does not exist.
   */
  ReadOnly
};

/**
 * @brief Base class for array dataset configuration.
 *
 * This abstract base class serves as the interface for different types of
 * array dataset configurations. It allows for polymorphic handling of both
 * regular datasets (ArrayDataSetConfig) and linked datasets
 * (LinkArrayDataSetConfig).
 */
class BaseArrayDataSetConfig
{
public:
  /**
   * @brief Virtual destructor to ensure proper cleanup in derived classes.
   */
  virtual ~BaseArrayDataSetConfig() = default;

  /**
   * @brief Checks if this configuration represents a link.
   * @return True if this is a link configuration, false otherwise.
   */
  virtual bool isLink() const { return false; }

  /**
   * @brief Create a copy of the configuration with the same dynamic type.
   *
   * Used, e.g., by the setters of the specs (see DEFINE_SPEC_FIELD) to store
   * a copy of a configuration without slicing backend-specific settings
   * (e.g., the filters of an HDF5ArrayDataSetConfig). Every subclass must
   * override this method via `return cloneAs<MyConfig>();`, also if it
   * derives from another configuration class.
   *
   * @return The copy, or nullptr if a subclass does not override clone.
   */
  virtual std::shared_ptr<BaseArrayDataSetConfig> clone() const = 0;

  /**
   * @brief Gets the shape, chunking, and data type from the configuration.
   *
   * This method provides a unified interface to retrieve configuration
   * properties regardless of whether the config represents a regular dataset
   * or a link. For LinkArrayDataSetConfig, the io parameter is used to query
   * the target dataset.
   *
   * @param io Optional IO object for querying link targets. Required for
   *           LinkArrayDataSetConfig, unused for ArrayDataSetConfig.
   * @param[out] shape The dataset shape.
   * @param[out] chunking The dataset chunking configuration.
   * @param[out] dataType The dataset data type.
   * @return Status::Success if the properties were retrieved successfully,
   *         Status::Failure otherwise.
   */
  virtual Status getProperties(const BaseIO* io,
                               SizeArray& shape,
                               SizeArray& chunking,
                               BaseDataType& dataType) const = 0;

protected:
  /**
   * @brief Copy the configuration as type T.
   *
   * Used by the overrides of clone. Returns nullptr if the object is of a
   * subclass of T, since a copy as T would lose the settings of the subclass,
   * i.e., the subclass does not override clone.
   *
   * @tparam T The class whose clone method calls this method.
   * @return The copy, or nullptr if the object is not exactly of type T.
   */
  template<typename T>
  std::shared_ptr<BaseArrayDataSetConfig> cloneAs() const
  {
    // Compare the names, since the type_info objects of the same type can
    // differ across the boundary of the library (e.g., in optimized builds)
    if (std::strcmp(typeid(*this).name(), typeid(T).name()) != 0) {
      std::cerr << "BaseArrayDataSetConfig::clone: " << typeid(*this).name()
                << " does not override clone()." << std::endl;
      return nullptr;
    }
    return std::make_shared<T>(static_cast<const T&>(*this));
  }
};

/**
 * @brief The configuration for an array dataset
 *
 * This class defines basic properties of an n-Dimensional array dataset, e.g.,
 * to configure how the dataset should be created in the file. IO backends may
 * create their own subclass to add additional configuration options, e.g.,
 * compression, chunking, etc.
 */
class ArrayDataSetConfig : public BaseArrayDataSetConfig
{
public:
  /**
   * @brief Create a copy of the configuration.
   * @return The copy.
   */
  std::shared_ptr<BaseArrayDataSetConfig> clone() const override
  {
    return cloneAs<ArrayDataSetConfig>();
  }

  /**
   * @brief Constructs an ArrayDataSetConfig object with the specified type,
   * shape, and chunking.
   * @param type The data type of the dataset.
   * @param shape The shape of the dataset.
   * @param chunking The chunking of the dataset.
   */
  ArrayDataSetConfig(const BaseDataType& type,
                     const SizeArray& shape,
                     const SizeArray& chunking);

  /**
   * @brief Virtual destructor to ensure proper cleanup in derived classes.
   */
  virtual ~ArrayDataSetConfig() override = default;

  /**
   * @brief Returns the data type of the dataset.
   * @return The data type of the dataset.
   */
  inline const BaseDataType& getType() const { return m_type; }

  /**
   * @brief Returns the shape of the dataset.
   * @return The shape of the dataset.
   */
  inline const SizeArray& getShape() const { return m_shape; }

  /**
   * @brief Returns the chunking of the dataset.
   * @return The chunking of the dataset.
   */
  inline const SizeArray& getChunking() const { return m_chunking; }

  /**
   * @brief Gets the shape, chunking, and data type from the configuration.
   *
   * For ArrayDataSetConfig, this simply returns the stored values.
   * The io parameter is unused.
   *
   * @param io Unused for ArrayDataSetConfig (provided for interface
   * compatibility).
   * @param[out] shape The dataset shape.
   * @param[out] chunking The dataset chunking configuration.
   * @param[out] dataType The dataset data type.
   * @return Status::Success always.
   */
  Status getProperties(const BaseIO* io,
                       SizeArray& shape,
                       SizeArray& chunking,
                       BaseDataType& dataType) const override
  {
    (void)io;  // Unused parameter (not needed for ArrayDataSetConfig)
    shape = m_shape;
    chunking = m_chunking;
    dataType = m_type;
    return Status::Success;
  }

protected:
  // The data type of the dataset
  BaseDataType m_type;
  // The shape of the dataset
  SizeArray m_shape;
  // The chunking of the dataset
  SizeArray m_chunking;
};

/**
 * @brief Configuration for creating a soft-link to an existing dataset.
 *
 * This class allows configuration of a dataset as a soft-link (symbolic link)
 * to another dataset in the file, avoiding data duplication. This is useful
 * for scenarios like time-alignment where multiple TimeSeries share the same
 * data but have different timestamps.
 */
class LinkArrayDataSetConfig : public BaseArrayDataSetConfig
{
public:
  /**
   * @brief Create a copy of the configuration.
   * @return The copy.
   */
  std::shared_ptr<BaseArrayDataSetConfig> clone() const override
  {
    return cloneAs<LinkArrayDataSetConfig>();
  }

  /**
   * @brief Constructs a LinkArrayDataSetConfig object with the target path.
   * @param targetPath The path to the target dataset to link to.
   */
  explicit LinkArrayDataSetConfig(const std::string& targetPath);

  /**
   * @brief Virtual destructor.
   */
  virtual ~LinkArrayDataSetConfig() override = default;

  /**
   * @brief Returns the path to the target dataset.
   * @return The target path.
   */
  inline const std::string& getTargetPath() const { return m_targetPath; }

  /**
   * @brief Checks if this configuration represents a link.
   * @return True (always, for this class).
   */
  inline bool isLink() const override { return true; }

  /**
   * @brief Checks if the target path exists in the file.
   * This is a convenience method to check if the link target exists.
   * The function only validates existence of an object at the target
   * path, but does not verify that it is a dataset.
   *
   * @param io The IO object to use for checking the target path.
   * @return True if an object exists at the target path, false otherwise.
   */
  bool targetExists(const BaseIO& io) const;

  /**
   * @brief Queries and returns the shape of the linked target dataset.
   *
   * This convenience method queries the shape of the target dataset from the
   * file. This is useful when configuring related datasets that need to match
   * the dimensions of the linked data.
   *
   * @param io The IO object to use for querying the target dataset.
   * @return The shape of the target dataset, or an empty vector if the query
   * fails.
   */
  SizeArray getTargetShape(const BaseIO& io) const;

  /**
   * @brief Gets the actual chunking configuration of the target dataset.
   *
   * This convenience method queries the target dataset's chunking configuration
   * from the file. This ensures that related datasets (like timestamps) can use
   * the same chunking as the linked data.
   *
   * @param io The IO object to use for querying the target dataset.
   * @return The chunking configuration of the target dataset, or an empty
   * vector if the dataset is not chunked or the query fails.
   */
  SizeArray getTargetChunking(const BaseIO& io) const;

  /**
   * @brief Gets the BaseDataType of the target dataset.
   *
   * This convenience method queries the target dataset's data type from the
   * file. This allows TimeSeries and other classes to correctly set their
   * m_dataType member when using linked data.
   *
   * @param io The IO object to use for querying the target dataset.
   * @return The BaseDataType of the target dataset.
   * @throws std::runtime_error if the object is a Group (which has no data
   * type) or if the data type cannot be determined.
   */
  BaseDataType getTargetDataType(const BaseIO& io) const;

  /**
   * @brief Validates the target dataset against expected requirements.
   *
   * Checks that the target dataset exists, has an allowed data type,
   * an allowed number of dimensions, and that all required attributes
   * are present.
   *
   * An empty @p allowedTypes vector means any data type is accepted.
   * An empty @p allowedDimensionalities vector means any number of
   * dimensions is accepted.
   * An empty @p requiredAttributes vector means no attributes are checked.
   *
   * @param io The IO object used to access the file.
   * @param allowedTypes Allowed data types for the target dataset. Pass an
   *        empty vector to skip type validation.
   * @param allowedDimensionalities Allowed numbers of dimensions for the target
   *        dataset. Pass an empty vector to skip dimensionality validation.
   * @param requiredAttributes Names of attributes that must exist on the target
   *        dataset. Pass an empty vector to skip attribute validation.
   * @return Status::Success if the target satisfies all requirements,
   *         Status::Failure otherwise (including if the target does not exist).
   */
  Status validateTarget(
      const BaseIO& io,
      const std::vector<BaseDataType>& allowedTypes = {},
      const std::vector<SizeType>& allowedDimensionalities = {},
      const std::vector<std::string>& requiredAttributes = {}) const;

  /**
   * @brief Gets the shape, chunking, and data type from the linked target
   * dataset.
   *
   * For LinkArrayDataSetConfig, this queries the target dataset properties
   * from the file using the provided IO object.
   *
   * @param io IO object for querying the target dataset. Must not be nullptr.
   * @param[out] shape The target dataset shape.
   * @param[out] chunking The target dataset chunking configuration.
   * @param[out] dataType The target dataset data type.
   * @return Status::Success if properties were retrieved successfully,
   *         Status::Failure if io is nullptr or query fails.
   */
  Status getProperties(const BaseIO* io,
                       SizeArray& shape,
                       SizeArray& chunking,
                       BaseDataType& dataType) const override
  {
    if (!io) {
      return Status::Failure;
    }
    try {
      shape = getTargetShape(*io);
      chunking = getTargetChunking(*io);
      dataType = getTargetDataType(*io);
    } catch (const std::runtime_error&) {
      return Status::Failure;
    }
    return Status::Success;
  }

private:
  // The path to the target dataset to link to
  std::string m_targetPath;
};

/**
 * @brief The BaseIO class is an abstract base class that defines the interface
 * for input/output (IO) operations on a file.
 *
 * This class provides pure virtual methods that must be implemented by all IO
 * classes. It also includes other methods for common IO operations.
 *
 * @note This class cannot be instantiated directly as it is an abstract class.
 */
class BaseIO
{
public:
  /**
   * @brief Constructor for the BaseIO class.
   */
  BaseIO(const std::string& filename);

  /**
   * @brief Copy constructor is deleted to prevent construction-copying.
   */
  BaseIO(const BaseIO&) = delete;

  /**
   * @brief Assignment operator is deleted to prevent copying.
   */
  BaseIO& operator=(const BaseIO&) = delete;

  /**
   * @brief Destructor the BaseIO class.
   */
  virtual ~BaseIO();

  /**
   * @brief Returns the full path to the file.
   * @return The full path to the file.
   */
  virtual std::string getFileName() const { return m_filename; }

  /**
   * @brief  Get the storage type (Group, Dataset, Attribute) of the object at
   * path
   *
   * @param path The path of the object in the file
   * @return The StorageObjectType. May be Undefined if the object does not
   * exist.
   */
  virtual StorageObjectType getStorageObjectType(std::string path) const = 0;

  /**
   * @brief Opens the file for writing.
   * @return The status of the file opening operation.
   */
  virtual Status open() = 0;

  /**
   * @brief Opens an existing file or creates a new file for writing.
   * @param mode Access mode to use when opening the file.
   * @return The status of the file opening operation.
   */
  virtual Status open(FileMode mode) = 0;

  /**
   * @brief Closes the file.
   * @return The status of the file closing operation.
   */
  virtual Status close() = 0;

  /**
   * @brief Flush data to disk
   * @return The status of the flush operation.
   */
  virtual Status flush() = 0;

  /**
   * @brief Checks whether a Dataset, Group, or Link already exists at the
   * location in the file.
   * @param path The location of the object in the file.
   * @return Whether the object exists.
   */
  virtual bool objectExists(const std::string& path) const = 0;

  /**
   * @brief Checks whether the location in the file is a link (e.g., a soft
   * link created via createLink) rather than an object.
   *
   * @param path The location in the file.
   * @return Whether the location is a link.
   */
  virtual bool isLink(const std::string& path) const = 0;

  /**
   * @brief Checks whether an Attribute exists at the
   * location in the file.
   * @param path The location of the attribute in the file. I.e.,
   *             this is a combination of that parent object's
   *             path and the name of the attribute.
   * @return Whether the attribute exists.
   */
  virtual bool attributeExists(const std::string& path) const = 0;

  /**
   * @brief Gets the list of storage objects (groups, datasets, attributes)
   * inside a group.
   *
   * This function returns the relative paths and storage type of all objects
   * inside the specified group. If the input path is an attribute then an empty
   * list should be returned. If the input path is a dataset, then only the
   * attributes will be returned. Note, this function is not recursive, i.e.,
   * it only looks for storage objects associated directly with the given path.
   *
   * @param path The path to the group.
   * @param objectType Define which types of storage object to look for, i.e.,
   * only objects of this specified type will be returned.
   *
   * @return A vector of pairs of relative paths and their corresponding storage
   * object types.
   */
  virtual std::vector<std::pair<std::string, StorageObjectType>>
  getStorageObjects(const std::string& path,
                    const StorageObjectType& objectType =
                        StorageObjectType::Undefined) const = 0;

  /**
   * @brief Finds all datasets and groups of the given types in the HDF5 file.
   *
   * This function recursively searches for the given types in the HDF5 file,
   * starting from the specified path. It checks each object's attributes to
   * determine its type and matches it against the given types.
   *
   * @param starting_path The path in the HDF5 file to start the search from.
   * @param types The set of types to search for. If an empty set is provided,
   *              then all objects with an assigned type (i.e., object that have
   *              a neurodata_type and namespace attributed) will be returned.
   * @param search_mode The search mode to use.
   * @param exclude_starting_path If true, the starting path will not be
   * included in the search and the resutlting output, but only its children
   * will be searched. This also means, if the starting path is a typed object,
   * then STOP_ON_TYPE will stop if exclude_starting_path=false but if
   * exclude_starting_path=true then it will not stop the search at the
   * starting_path but will continue until the next matching typed object is
   * found. This is useful when we want to find all objects with a neurodata
   * type object, but we are not interested in the object itself (e.g., when we
   * have an unknown Container type and we want to find all registered fields
   * that is owns)
   * @return An unordered map where each key is the path to an object and its
   * corresponding value is the type of the object.
   */
  virtual std::unordered_map<std::string, std::string> findTypes(
      const std::string& starting_path,
      const std::unordered_set<std::string>& types,
      SearchMode search_mode,
      bool exclude_starting_path = false) const;

  /**
   * @brief Find the first object in the file whose path ends with the given
   * name.
   *
   * This function iterates through the storage objects (groups, datasets)
   * in the file, starting from the given path, using getStorageObjects, and
   * returns the full path of the first matching object in name-ordered,
   * depth-first traversal. This is a light-weight alternative to findTypes for
   * cases where the caller only needs to locate an object by its name (e.g.,
   * the name of a TimeSeries) rather than by its neurodata_type.
   *
   * Implementations may optimize this search differently. In particular,
   * HDF5IO::findObject does not return paths that are reachable only through
   * soft links; use the BaseIO implementation explicitly when those paths
   * must be searched.
   *
   * @param name The name (or path suffix) of the object to search for.
   * @param starting_path The path in the file to start the search from.
   *        Defaults to the root of the file ("/").
   * @return The full path to the first matching object in name-ordered,
   * depth-first traversal, or an empty string if no matching object was found.
   */
  virtual std::string findObject(const std::string& name,
                                 const std::string& starting_path = "/") const;

  /**
   * @brief Get the full name of the type from the attribute in the file
   *
   * Note, in NWB v2.9 the type for ElectrodesTable has changed from a basic
   * DynamicTable to the more specific ElectrodesTable. To ensure consistent
   * behavior of the API for reading older NWB <=2.8 files, this function
   * implements backward compatibility logic to return core::ElectrodesTable
   * for ElectrodesTable::electrodesTablePath even if the file indicated
   * DynamicTable.
   *
   * @param path The path of the registered type.
   * @exception The function will raise exception if the `neurodata_type` or
   * `namespace` attributes cannot be read. E.g., when requesting the typename
   * for a path that does not represent a neurodata_type. It is up to the caller
   * to handle these exceptions.
   * @return String with the full name of the type consisting of
   * `namespace::typename`
   */
  std::string getFullTypeName(const std::string& path) const;

  /**
   * @brief Reads a dataset and determines the data type
   *
   * We use DataBlockGeneric here, i.e., the subclass must determine the
   * data type. The user can then convert DataBlockGeneric to the
   * specific type via DataBlock::fromGeneric.
   *
   * @param dataPath The path to the dataset within the file.
   * @param start The starting indices for the slice (optional).
   * @param count The number of elements to read for each dimension (optional).
   * @param stride The stride for each dimension (optional).
   * @param block The block size for each dimension (optional).
   *
   * @return A DataGeneric structure containing the data and shape.
   */
  virtual DataBlockGeneric readDataset(const std::string& dataPath,
                                       const SizeArray& start = {},
                                       const SizeArray& count = {},
                                       const SizeArray& stride = {},
                                       const SizeArray& block = {}) = 0;

  /**
   * @brief Reads a compound dataset into the given memory type.
   *
   * The members of memoryType are matched by name with the members in the
   * file, and their values are converted to the member types of memoryType
   * (e.g., uint16 values in the file to uint32). Members of the file that are
   * not part of memoryType are not read. The result contains the raw bytes in
   * the layout of memoryType, i.e., use DataBlock::fromGeneric to convert them
   * to the C++ struct described by memoryType.
   *
   * The default implementation throws std::runtime_error. IO backends should
   * override it.
   *
   * @param dataPath The path to the dataset within the file.
   * @param memoryType The compound type to read the values into (see
   * BaseDataType::Compound).
   * @param start The starting indices for the slice (optional).
   * @param count The number of elements to read for each dimension (optional).
   * @param stride The stride for each dimension (optional).
   * @param block The block size for each dimension (optional).
   * @return The data, with memoryType as baseDataType.
   * @throws std::invalid_argument if memoryType or the dataset is not a
   * compound type, or if a member of memoryType is not in the file.
   */
  virtual DataBlockGeneric readCompoundDataset(const std::string& dataPath,
                                               const BaseDataType& memoryType,
                                               const SizeArray& start = {},
                                               const SizeArray& count = {},
                                               const SizeArray& stride = {},
                                               const SizeArray& block = {});

  /**
   * @brief Reads a attribute  and determines the data type
   *
   * We use DataBlockGeneric here, i.e., the subclass must determine the
   * data type. The user can then convert DataBlockGeneric to the
   * specific type via DataBlock::fromGeneric.
   *
   * @param dataPath The path to the attribute within the file.
   *
   * @return A DataGeneric structure containing the data and shape.
   */
  virtual DataBlockGeneric readAttribute(const std::string& dataPath) const = 0;

  /**
   * @brief Reads a reference attribute and returns the path to the referenced
   * object.
   * @param dataPath The path to the reference attribute within the file.
   * @return The path to the referenced object.
   */
  virtual std::string readReferenceAttribute(
      const std::string& dataPath) const = 0;

  /**
   * @brief Creates an attribute at a given location in the file.
   * @param type The base data type of the attribute.
   * @param data Pointer to the attribute data.
   * @param path The location in the file to set the attribute.
   * @param name The name of the attribute.
   * @param size The size of the attribute (default is 1).
   * @return The status of the attribute creation operation.
   */
  virtual Status createAttribute(const BaseDataType& type,
                                 const void* data,
                                 const std::string& path,
                                 const std::string& name,
                                 const SizeType& size = 1) = 0;

  /**
   * @brief Creates a string attribute at a given location in the file.
   * @param data The string attribute data.
   * @param path The location in the file to set the attribute.
   * @param name The name of the attribute.
   * @param overwrite Overwrite the attribute if it already exists.
   * @return The status of the attribute creation operation.
   */
  virtual Status createAttribute(const std::string& data,
                                 const std::string& path,
                                 const std::string& name,
                                 const bool overwrite = false) = 0;

  /**
   * @brief Creates an array of variable length strings attribute at a given
   * location in the file.
   *
   * @param data The string array attribute data.
   * @param path The location in the file to set the attribute.
   * @param name The name of the attribute.
   * @param overwrite Overwrite the attribute if it already exists.
   * @return The status of the attribute creation operation.
   */
  virtual Status createAttribute(const std::vector<std::string>& data,
                                 const std::string& path,
                                 const std::string& name,
                                 const bool overwrite = false) = 0;

  /**
   * @brief Sets an object reference attribute for a given location in the file.
   * @param referencePath The full path to the referenced group / dataset.
   * @param path The location in the file to set the attribute.
   * @param name The name of the attribute.
   * @return The status of the attribute creation operation.
   */
  virtual Status createReferenceAttribute(const std::string& referencePath,
                                          const std::string& path,
                                          const std::string& name) = 0;

  /**
   * @brief Creates a new group in the file.
   * @param path The location in the file of the new group.
   * @return The status of the group creation operation.
   */
  virtual Status createGroup(const std::string& path) = 0;

  /**
   * @brief Creates a soft link to another location in the file.
   * @param path The location in the file to the new link.
   * @param reference The location in the file of the object that is being
   * linked to.
   * @return The status of the link creation operation. Link creation may fail
   * if the reference path does not exist or if the path for the new link
   * already exists.
   */
  virtual Status createLink(const std::string& path,
                            const std::string& reference) = 0;

  /**
   * @brief Creates a non-modifiable dataset with a string value.
   * @param path The location in the file of the dataset.
   * @param value The string value of the dataset.
   * @return The status of the dataset creation operation.
   */
  virtual Status createStringDataSet(const std::string& path,
                                     const std::string& value) = 0;

  /**
   * @brief Creates a dataset that holds an array of string values.
   * @param path The location in the file of the dataset.
   * @param values The vector of string values of the dataset.
   * @return The status of the dataset creation operation.
   */
  virtual Status createStringDataSet(
      const std::string& path, const std::vector<std::string>& values) = 0;

  /**
   * @brief Creates a non-modifiable scalar dataset with a numeric value.
   *
   * Use createStringDataSet for scalar string datasets. The default
   * implementation returns Status::Failure. IO backends should override it.
   *
   * @param type The numeric data type of the dataset.
   * @param data Pointer to the value of the dataset (of the given type).
   * @param path The location in the file of the dataset.
   * @return The status of the dataset creation operation.
   */
  virtual Status createScalarDataSet(const BaseDataType& type,
                                     const void* data,
                                     const std::string& path)
  {
    (void)type;
    (void)data;
    std::cerr << "BaseIO::createScalarDataSet is not supported by this IO "
                 "backend: "
              << path << std::endl;
    return Status::Failure;
  }

  /**
   * @brief Creates a dataset that holds an array of references to groups within
   * the file.
   *
   * With a chunk size > 0, the dataset is chunked and has an unlimited size,
   * such that references can be appended via
   * BaseRecordingData::writeReferences.
   *
   * @param path The location in the file of the new dataset.
   * @param references The array of references.
   * @param chunkSize The chunk size of an extendable dataset, or 0 (default)
   * for a dataset with a fixed size.
   * @return The status of the dataset creation operation.
   */
  virtual Status createReferenceDataSet(
      const std::string& path,
      const std::vector<std::string>& references,
      const SizeType& chunkSize = 0) = 0;

  /**
   * @brief Starts the recording process.
   * @return The status of the operation.
   */
  virtual Status startRecording();

  /**
   * @brief Stops the recording process.
   * @return The status of the operation.
   */
  virtual Status stopRecording();

  /**
   * @brief Returns true if the file is in a mode where objects can
   * be added or deleted. Note, this does not apply to the modification
   * of raw data on already existing objects. Derived classes should
   * override this function to check if objects can be modified.
   * @return True if the file is in a modification mode, false otherwise.
   */
  virtual bool canModifyObjects() { return true; }

  /**
   * @brief Creates an extendable dataset with the given configuration and path.
   * @param config The configuration for the dataset, including type, shape, and
   * chunking. Can also be a LinkArrayDataSetConfig to create a soft-link.
   * @param path The location in the file of the new dataset.
   * @return A pointer to the created dataset. Returns nullptr for links.
   * @throws std::runtime_error if dataset or link creation fails.
   */
  virtual std::unique_ptr<BaseRecordingData> createArrayDataSet(
      const BaseArrayDataSetConfig& config, const std::string& path) = 0;

  /**
   * @brief Returns a cached pointer to a BaseRecordingData dataset at a given
   * path.
   * @param path The location in the file of the dataset.
   * @param reset If true, bypasses the cache and fetches a new dataset via
   * getDataSetImpl and updates the cache. If false, returns the cached dataset
   * if it exists.
   * @return A shared pointer to the dataset.
   */
  std::shared_ptr<BaseRecordingData> getDataSet(const std::string& path,
                                                bool reset = false);

  /**
   * @brief Clears the recording data cache.
   */
  void clearRecordingDataCache();

  /**
   * @brief Gets the recording data cache.
   * @return A const reference to the recording data cache.
   */
  const std::unordered_map<std::string, std::shared_ptr<BaseRecordingData>>&
  getRecordingDataCache() const;

  /**
   * @brief Returns the size of the dataset or attribute for each dimension.
   * @param path The location of the dataset or attribute in the file
   * @return The shape of the dataset or attribute.
   * @throws std::runtime_error if the object does not exist or if the shape
   * cannot be determined (e.g., for Groups or untyped objects).
   */
  virtual SizeArray getStorageObjectShape(const std::string& path) const = 0;

  /**
   * @brief Gets the chunking configuration of a dataset.
   * @param path The path to the dataset.
   * @return The chunking configuration of the dataset, or an empty SizeArray if
   * the dataset is not chunked, doesn't exist, or if the path points to a Group
   * or Attribute (which cannot be chunked).
   */
  virtual SizeArray getStorageObjectChunking(const std::string& path) const = 0;

  /**
   * @brief Gets the BaseDataType of a dataset or attribute.
   * @param path The path to the dataset or attribute.
   * @return The BaseDataType of the dataset or attribute.
   * @throws std::runtime_error if the object is a Group (which has no data
   * type) or if the data type cannot be determined.
   */
  virtual BaseDataType getStorageObjectDataType(
      const std::string& path) const = 0;

  /**
   * @brief Convenience function for creating NWB related attributes.
   * @param path The location of the object in the file.
   * @param objectNamespace The namespace of the object.
   * @param neurodataType The neurodata type of the object.
   * @return The status of the operation.
   */
  Status createCommonNWBAttributes(const std::string& path,
                                   const std::string& objectNamespace,
                                   const std::string& neurodataType = "");

  /**
   * @brief Returns true if the file is open.
   * @return True if the file is open, false otherwise.
   */
  inline bool isOpen() const { return m_opened; }

  /**
   * @brief Returns true if the file is able to be opened.
   * @return True if the file is able to be opened, false otherwise.
   */
  inline bool isReadyToOpen() const { return m_readyToOpen; }

  /**
   * @brief Returns the recording objects container for this IO object.
   * @return A shared pointer to the RecordingObjects container.
   */
  inline std::shared_ptr<RecordingObjects> getRecordingObjects() const
  {
    return m_recording_objects;
  }

protected:
  /**
   * @brief The name of the file.
   */
  const std::string m_filename;

  /**
   * @brief Creates a new group if it does not already exist.
   * @param path The location of the group in the file.
   * @return The status of the operation.
   */
  virtual Status createGroupIfDoesNotExist(const std::string& path) = 0;

  /**
   * @brief Whether the file is ready to be opened.
   */
  bool m_readyToOpen;

  /**
   * @brief Whether the file is currently open.
   */
  bool m_opened;

  /**
   * @brief Implementation of getDataSet to be provided by derived classes.
   * @param path The location in the file of the dataset.
   * @return A shared pointer to the dataset.
   */
  virtual std::shared_ptr<BaseRecordingData> getDataSetImpl(
      const std::string& path) = 0;

  /**
   * @brief The recording objects collection to manage the recording state
   * for recording associated with this IO object.
   */
  std::shared_ptr<RecordingObjects> m_recording_objects;

  /**
   * @brief Cache of BaseRecordingData objects to retain recording state.
   */
  std::unordered_map<std::string, std::shared_ptr<BaseRecordingData>>
      m_recordingDataCache;
};

/**
 * @brief The base class to represent recording data that can be extended.
 *
 * This class provides functionality for writing 1D and 2D blocks of data.
 */
class BaseRecordingData
{
public:
  /**
   * @brief Default constructor.
   */
  BaseRecordingData();

  /**
   * @brief Deleted copy constructor to prevent construction-copying.
   */
  BaseRecordingData(const BaseRecordingData&) = delete;

  /**
   * @brief Deleted copy assignment operator to prevent copying.
   */
  BaseRecordingData& operator=(const BaseRecordingData&) = delete;

  /**
   * @brief Destructor.
   */
  virtual ~BaseRecordingData();

  /**
   * @brief Appends a block of data at the stored position (see getPosition).
   * This is not intended to be overwritten by derived classes, but is a
   * convenience function for appending data along the first dimension.
   * @param dataShape The size of the data block.
   * @param type The data type of the elements in the data block.
   * @param data A pointer to the data block.
   * @return The status of the write operation.
   */
  Status writeDataBlock(const SizeArray& dataShape,
                        const BaseDataType& type,
                        const void* data);

  /**
   * @brief Writes a block of data (any number of dimensions).
   * @param dataShape The size of the data block.
   * @param positionOffset The position of the data block to write to.
   * @param type The data type of the elements in the data block.
   * @param data A pointer to the data block.
   * @return The status of the write operation.
   */
  virtual Status writeDataBlock(const SizeArray& dataShape,
                                const SizeArray& positionOffset,
                                const BaseDataType& type,
                                const void* data) = 0;

  /**
   * @brief Writes a block of string data (any number of dimensions).
   * @param dataShape The size of the data block.
   * @param positionOffset The position of the data block to write to.
   * @param type The data type of the elements in the data block. Either
   *             BaseDataType::Type::V_STR or BaseDataType::Type::T_STR
   *             for variable and fixed-length strings repsetively.
   * @param data Vector with the string data
   * @return The status of the write operation.
   */
  virtual Status writeDataBlock(const SizeArray& dataShape,
                                const SizeArray& positionOffset,
                                const BaseDataType& type,
                                const std::vector<std::string>& data) = 0;

  /**
   * @brief Writes a block of object references into a dataset of object
   * references.
   *
   * Like writeDataBlock, the dataset is extended if needed, e.g., to append
   * references to a dataset created via BaseIO::createReferenceDataSet with a
   * chunk size. The default implementation returns Status::Failure. IO
   * backends should override it.
   *
   * @param dataShape The size of the data block.
   * @param positionOffset The position of the data block to write to.
   * @param references The paths of the referenced objects in the file.
   * @return The status of the write operation.
   */
  virtual Status writeReferences(const SizeArray& dataShape,
                                 const SizeArray& positionOffset,
                                 const std::vector<std::string>& references);

  /**
   * @brief Get the number of dimensions in the dataset.
   * @return The number of dimensions.
   */
  inline SizeType getNumDimensions() const { return m_shape.size(); }

  /**
   * @brief Get the size of the dataset.
   * @return Vector containing the size in each dimension.
   */
  inline const SizeArray& getShape() const { return m_shape; }

  /**
   * @brief Get the position where the next append along the first dimension
   * starts.
   *
   * The position starts at 0 in all dimensions when the recording object is
   * created, also for a dataset that already contains data (e.g., after
   * reopening a file); use setPosition to continue after existing data.
   * After each write, the first dimension moves to the end of the written
   * block if that is further along the first dimension, also for writes at
   * an explicit offset. The other dimensions only change via setPosition.
   *
   * The writers of the neurodata types that append along the first dimension
   * (e.g., TimeSeries::appendSamples) write at this position.
   *
   * @return Vector containing the position in each dimension.
   */
  inline const SizeArray& getPosition() const { return m_position; }

  /**
   * @brief Set the position along the first dimension where the next append
   * starts.
   *
   * E.g., to continue writing after the data of a dataset that already
   * contains data (e.g., after reopening a file), set the position to the
   * extent of the dataset: `setPosition(getShape()[0])`.
   *
   * @param position The index along the first dimension.
   * @return Status::Failure for a scalar dataset, otherwise Status::Success.
   */
  Status setPosition(SizeType position);

  /**
   * @brief Set the complete position where the next append starts.
   *
   * Sets the index in every dimension, e.g., to append a block that covers
   * only some of the columns of a 2D dataset via
   * writeDataBlock(dataShape, type, data). Appends move only the first
   * dimension, so the other dimensions keep the set value.
   *
   * @param position The index in each dimension of the dataset.
   * @return Status::Failure for a scalar dataset or if the number of indices
   * does not match the number of dimensions, otherwise Status::Success.
   */
  Status setPosition(const SizeArray& position);

protected:
  /**
   * @brief Initialize the position to 0 for the dimensions of the dataset.
   *
   * Backends call this method once m_shape is set.
   */
  void initializePosition();

  /**
   * @brief Update the position after a successful write.
   *
   * Backends call this method after each successful write.
   *
   * @param dataShape The size of the written block.
   * @param positionOffset The position of the written block.
   */
  void updatePosition(const SizeArray& dataShape,
                      const SizeArray& positionOffset);

  /**
   * @brief The size of the dataset in each dimension.
   */
  SizeArray m_shape;

  /**
   * @brief The position where the next append starts (see getPosition).
   */
  SizeArray m_position;
};

}  // namespace AQNWB::IO

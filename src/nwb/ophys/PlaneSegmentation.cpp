#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <numeric>
#include <type_traits>
#include <variant>

#include "nwb/ophys/PlaneSegmentation.hpp"

#include "Utils.hpp"

using namespace AQNWB::NWB;

// PlaneSegmentation
// Initialize the static registered_ member to trigger registration
REGISTER_SUBCLASS_IMPL(PlaneSegmentation)

/** Constructor */
PlaneSegmentation::PlaneSegmentation(const std::string& path,
                                     std::shared_ptr<IO::BaseIO> io)
    : DynamicTable(path, io)
{
}

/** Destructor */
PlaneSegmentation::~PlaneSegmentation() {}

Status PlaneSegmentation::Spec::validate() const
{
  Status status = DynamicTable::Spec::validate();
  if (description.empty()) {
    std::cerr << "PlaneSegmentation::Spec::validate: description must not be "
                 "empty."
              << std::endl;
    status = Status::Failure;
  }
  if (imagingPlane == nullptr) {
    std::cerr << "PlaneSegmentation::Spec::validate: imagingPlane must be set."
              << std::endl;
    status = Status::Failure;
  }
  // The schema requires at least one of the mask columns
  const bool hasMaskColumn = pixelMask || voxelMask
      || std::any_of(columns.begin(),
                     columns.end(),
                     [](const ColumnSpecPtr& column)
                     {
                       return column != nullptr
                           && (column->name == "image_mask"
                               || column->name == "pixel_mask"
                               || column->name == "voxel_mask");
                     });
  if (!hasMaskColumn) {
    std::cerr << "PlaneSegmentation::Spec::validate: At least one of the "
                 "image_mask, pixel_mask, or voxel_mask columns is required."
              << std::endl;
    status = Status::Failure;
  }
  return status;
}

std::vector<PlaneSegmentation::ColumnSpecPtr>
PlaneSegmentation::createDefaultColumnSpecs(const SizeType rowChunkSize)
{
  return DynamicTable::createDefaultColumnSpecs(rowChunkSize);
}

PlaneSegmentation::ColumnSpecPtr PlaneSegmentation::createImageMaskColumnSpec(
    const SizeArray& maskShape)
{
  SizeArray shape = {0};
  shape.insert(shape.end(), maskShape.begin(), maskShape.end());
  SizeArray chunking = {1};
  chunking.insert(chunking.end(), maskShape.begin(), maskShape.end());
  return ColumnSpec<VectorData>::create(
      "image_mask",
      VectorData::Spec()
          .withData(
              IO::ArrayDataSetConfig(IO::BaseDataType::F32, shape, chunking))
          .withDescription(
              "ROI masks for each ROI. Each image mask is the size of the "
              "original imaging plane (or volume) and members of the ROI are "
              "finite non-zero."));
}

AQNWB::IO::BaseDataType PlaneSegmentation::getPixelMaskType()
{
  return IO::BaseDataType::Compound(
      {{"x", IO::BaseDataType::T_U32, offsetof(PixelMaskEntry, x)},
       {"y", IO::BaseDataType::T_U32, offsetof(PixelMaskEntry, y)},
       {"weight", IO::BaseDataType::T_F32, offsetof(PixelMaskEntry, weight)}},
      sizeof(PixelMaskEntry));
}

AQNWB::IO::BaseDataType PlaneSegmentation::getVoxelMaskType()
{
  return IO::BaseDataType::Compound(
      {{"x", IO::BaseDataType::T_U32, offsetof(VoxelMaskEntry, x)},
       {"y", IO::BaseDataType::T_U32, offsetof(VoxelMaskEntry, y)},
       {"z", IO::BaseDataType::T_U32, offsetof(VoxelMaskEntry, z)},
       {"weight", IO::BaseDataType::T_F32, offsetof(VoxelMaskEntry, weight)}},
      sizeof(VoxelMaskEntry));
}

namespace
{
/**
 * @brief Create the specs of a ragged mask column and its index column.
 */
std::vector<PlaneSegmentation::ColumnSpecPtr> createRaggedMaskColumnSpecs(
    const std::string& tablePath,
    const std::string& maskName,
    const AQNWB::IO::BaseDataType& type,
    const std::string& description,
    const SizeType chunkSize)
{
  return {
      ColumnSpec<VectorData>::create(
          maskName,
          VectorData::Spec()
              .withData(AQNWB::IO::ArrayDataSetConfig(type, {0}, {chunkSize}))
              .withDescription(description)),
      ColumnSpec<VectorIndex>::create(
          maskName + "_index",
          VectorIndex::Spec()
              .withData(AQNWB::IO::ArrayDataSetConfig(
                  AQNWB::IO::BaseDataType::U32, {0}, {100}))
              .withDescription("Index into " + maskName + ".")
              .withTargetPath(AQNWB::mergePaths(tablePath, maskName)))};
}
}  // namespace

std::vector<PlaneSegmentation::ColumnSpecPtr>
PlaneSegmentation::createPixelMaskColumnSpecs(const std::string& tablePath,
                                              const SizeType chunkSize)
{
  return createRaggedMaskColumnSpecs(
      tablePath,
      "pixel_mask",
      getPixelMaskType(),
      "Pixel masks for each ROI: a list of indices and weights for the ROI.",
      chunkSize);
}

std::vector<PlaneSegmentation::ColumnSpecPtr>
PlaneSegmentation::createVoxelMaskColumnSpecs(const std::string& tablePath,
                                              const SizeType chunkSize)
{
  return createRaggedMaskColumnSpecs(
      tablePath,
      "voxel_mask",
      getVoxelMaskType(),
      "Voxel masks for each ROI: a list of indices and weights for the ROI.",
      chunkSize);
}

Status PlaneSegmentation::validateColumnSpecs(
    const std::vector<ColumnSpecPtr>& columnSpecs, bool isSubset) const
{
  Status status = DynamicTable::validateColumnSpecs(columnSpecs, isSubset);
  for (const auto& columnSpec : columnSpecs) {
    if (columnSpec != nullptr
        && (columnSpec->name == "pixel_mask"
            || columnSpec->name == "voxel_mask"))
    {
      const IO::BaseDataType expectedType = columnSpec->name == "pixel_mask"
          ? getPixelMaskType()
          : getVoxelMaskType();
      const IO::ArrayDataSetConfig* dataConfig = columnSpec->getDataConfig();
      if (dataConfig == nullptr || !(dataConfig->getType() == expectedType)
          || dataConfig->getShape().size() != 1)
      {
        std::cerr << "PlaneSegmentation::validateColumnSpecs: "
                  << columnSpec->name
                  << " must be a 1D column of the compound type of "
                     "getPixelMaskType() or getVoxelMaskType()."
                  << std::endl;
        status = Status::Failure;
      }
      continue;
    }
    if (columnSpec == nullptr || columnSpec->name != "image_mask") {
      continue;
    }
    const IO::ArrayDataSetConfig* dataConfig = columnSpec->getDataConfig();
    if (std::dynamic_pointer_cast<ColumnSpec<VectorData>>(columnSpec) == nullptr
        || dataConfig == nullptr
        || (dataConfig->getShape().size() != 3
            && dataConfig->getShape().size() != 4)
        || dataConfig->getType().type != IO::BaseDataType::Type::T_F32)
    {
      std::cerr
          << "PlaneSegmentation::validateColumnSpecs: image_mask must be a "
             "3D or 4D float32 VectorData column."
          << std::endl;
      status = Status::Failure;
    }
  }
  return status;
}

Status PlaneSegmentation::initialize(const Spec& spec)
{
  auto ioPtr = getIO();
  if (!ioPtr) {
    std::cerr << "PlaneSegmentation::initialize: IO object is not valid."
              << std::endl;
    return Status::Failure;
  }

  // Validate the spec and initialize the table with the default columns if no
  // columns are specified
  Spec tableSpec = spec;
  if (tableSpec.columns.empty()) {
    tableSpec.columns = createDefaultColumnSpecs();
  }
  // Add the pixel_mask and voxel_mask columns if requested
  auto hasColumn = [&tableSpec](const std::string& name)
  {
    return std::any_of(tableSpec.columns.begin(),
                       tableSpec.columns.end(),
                       [&name](const ColumnSpecPtr& column)
                       { return column != nullptr && column->name == name; });
  };
  if (spec.pixelMask && !hasColumn("pixel_mask")) {
    auto maskSpecs = createPixelMaskColumnSpecs(m_path);
    tableSpec.columns.insert(
        tableSpec.columns.end(), maskSpecs.begin(), maskSpecs.end());
  }
  if (spec.voxelMask && !hasColumn("voxel_mask")) {
    auto maskSpecs = createVoxelMaskColumnSpecs(m_path);
    tableSpec.columns.insert(
        tableSpec.columns.end(), maskSpecs.begin(), maskSpecs.end());
  }
  // Check the link targets before anything is written
  if (checkLinkTarget(spec.imagingPlane, "imagingPlane") != Status::Success) {
    return Status::Failure;
  }
  Status status = DynamicTable::initialize(tableSpec);
  if (status != Status::Success) {
    return Status::Failure;
  }

  // The reference_images group is required by the schema. It stores the
  // ImageSeries used as references for segmentation (if any).
  status = status
      && ioPtr->createGroup(AQNWB::mergePaths(m_path, "reference_images"));
  status = status
      && ioPtr->createLink(
          AQNWB::mergePaths("/" + m_path, "imaging_plane"),
          AQNWB::mergePaths("/", spec.imagingPlane->getPath()));
  return status;
}

Status PlaneSegmentation::addImageMasks(const SizeType& numRois,
                                        const float* masks,
                                        const std::vector<int>& ids)
{
  if (numRois > 0 && masks == nullptr) {
    std::cerr << "PlaneSegmentation::addImageMasks: masks must not be null."
              << std::endl;
    return Status::Failure;
  }
  auto imageMask = getConfiguredColumn("image_mask");
  if (imageMask == nullptr) {
    std::cerr << "PlaneSegmentation::addImageMasks: The table has no "
                 "image_mask column."
              << std::endl;
    return Status::Failure;
  }
  // Number of weights of a mask, i.e., the product of the mask shape
  const SizeArray maskShape = imageMask->recordData()->getShape();
  const SizeType maskSize = std::accumulate(maskShape.begin() + 1,
                                            maskShape.end(),
                                            SizeType(1),
                                            std::multiplies<SizeType>());
  std::vector<RoiData> rois(numRois);
  for (SizeType i = 0; i < numRois; ++i) {
    rois[i].imageMask = masks + i * maskSize;
  }
  return addRois(rois, ids);
}

Status PlaneSegmentation::addPixelMasks(
    const std::vector<std::vector<PixelMaskEntry>>& masks,
    const std::vector<int>& ids)
{
  std::vector<RoiData> rois(masks.size());
  for (size_t i = 0; i < masks.size(); ++i) {
    rois[i].pixelMask = masks[i];
  }
  return addRois(rois, ids);
}

Status PlaneSegmentation::addVoxelMasks(
    const std::vector<std::vector<VoxelMaskEntry>>& masks,
    const std::vector<int>& ids)
{
  std::vector<RoiData> rois(masks.size());
  for (size_t i = 0; i < masks.size(); ++i) {
    rois[i].voxelMask = masks[i];
  }
  return addRois(rois, ids);
}

namespace
{
/**
 * @brief Get the number of entries of a ragged mask column (or 0 if the table
 * has no such column).
 */
AQNWB::Types::SizeType getNumMaskEntries(
    const std::shared_ptr<AQNWB::NWB::VectorData>& maskColumn)
{
  if (maskColumn == nullptr) {
    return 0;
  }
  const auto shape = maskColumn->recordData()->getShape();
  return shape.empty() ? 0 : shape[0];
}
}  // namespace

Status PlaneSegmentation::addRois(const std::vector<RoiData>& rois,
                                  const std::vector<int>& ids)
{
  if (rois.empty()) {
    return Status::Success;
  }
  if (!ids.empty() && ids.size() != rois.size()) {
    std::cerr << "PlaneSegmentation::addRois: The number of ids must match "
                 "the number of ROIs."
              << std::endl;
    return Status::Failure;
  }

  // Check the masks of all ROIs before anything is written. Each ROI must have
  // a mask for each mask column of the table, so that all columns keep the
  // same number of rows.
  auto imageMask = getConfiguredColumn("image_mask");
  auto pixelMask = getConfiguredColumn("pixel_mask");
  auto voxelMask = getConfiguredColumn("voxel_mask");
  SizeType numPixelEntries = 0;
  SizeType numVoxelEntries = 0;
  for (const auto& roi : rois) {
    if ((imageMask != nullptr) != (roi.imageMask != nullptr)
        || (pixelMask != nullptr) != roi.pixelMask.has_value()
        || (voxelMask != nullptr) != roi.voxelMask.has_value())
    {
      std::cerr << "PlaneSegmentation::addRois: Each ROI must have a mask for "
                   "each mask column of the table (image_mask, pixel_mask, "
                   "voxel_mask), and no other masks."
                << std::endl;
      return Status::Failure;
    }
    numPixelEntries += roi.pixelMask.has_value() ? roi.pixelMask->size() : 0;
    numVoxelEntries += roi.voxelMask.has_value() ? roi.voxelMask->size() : 0;
  }
  // The index of the ragged masks is uint32
  const SizeType maxEntries = std::numeric_limits<uint32_t>::max();
  if (getNumMaskEntries(pixelMask) + numPixelEntries > maxEntries
      || getNumMaskEntries(voxelMask) + numVoxelEntries > maxEntries)
  {
    std::cerr << "PlaneSegmentation::addRois: The number of mask entries "
                 "exceeds the range of the uint32 index."
              << std::endl;
    return Status::Failure;
  }
  SizeArray maskShape;
  if (imageMask != nullptr) {
    maskShape = imageMask->recordData()->getShape();
    if (maskShape.empty()) {
      return Status::Failure;
    }
  }

  // Write the ids and the other columns (which also checks their values), and
  // then the masks after the existing rows
  const SizeType numRows = getNumberOfRows();
  std::vector<Types::RowData> rows(rois.size());
  std::transform(rois.begin(),
                 rois.end(),
                 rows.begin(),
                 [](const RoiData& roi) { return roi.columns; });
  if (addRowsExcept(rows,
                    ids,
                    {"image_mask",
                     "pixel_mask",
                     "pixel_mask_index",
                     "voxel_mask",
                     "voxel_mask_index"})
      != Status::Success)
  {
    return Status::Failure;
  }
  Status status = Status::Success;
  if (imageMask != nullptr) {
    // The masks may not be contiguous, so write them one ROI at a time
    auto maskRecorder = imageMask->recordData();
    SizeArray blockShape = maskShape;
    blockShape[0] = 1;
    SizeArray positionOffset(maskShape.size(), 0);
    for (size_t i = 0; i < rois.size(); ++i) {
      positionOffset[0] = numRows + i;
      status = status
          && maskRecorder->writeDataBlock(blockShape,
                                          positionOffset,
                                          IO::BaseDataType::F32,
                                          rois[i].imageMask);
    }
  }
  if (pixelMask != nullptr) {
    std::vector<PixelMaskEntry> entries;
    std::vector<SizeType> maskSizes;
    for (const auto& roi : rois) {
      entries.insert(
          entries.end(), roi.pixelMask->begin(), roi.pixelMask->end());
      maskSizes.push_back(roi.pixelMask->size());
    }
    status = status
        && writeRaggedMasks(
                 "pixel_mask", getPixelMaskType(), entries.data(), maskSizes);
  }
  if (voxelMask != nullptr) {
    std::vector<VoxelMaskEntry> entries;
    std::vector<SizeType> maskSizes;
    for (const auto& roi : rois) {
      entries.insert(
          entries.end(), roi.voxelMask->begin(), roi.voxelMask->end());
      maskSizes.push_back(roi.voxelMask->size());
    }
    status = status
        && writeRaggedMasks(
                 "voxel_mask", getVoxelMaskType(), entries.data(), maskSizes);
  }
  return status;
}

Status PlaneSegmentation::writeRaggedMasks(
    const std::string& maskName,
    const IO::BaseDataType& type,
    const void* entries,
    const std::vector<SizeType>& maskSizes)
{
  auto maskColumn = getConfiguredColumn(maskName);
  auto indexColumn = getConfiguredColumn(maskName + "_index");
  if (maskColumn == nullptr || indexColumn == nullptr) {
    std::cerr << "PlaneSegmentation: The table has no " << maskName
              << " column." << std::endl;
    return Status::Failure;
  }
  const SizeType numRois = maskSizes.size();
  if (numRois == 0) {
    return Status::Success;
  }

  // Append the entries of the masks
  auto maskRecorder = maskColumn->recordData();
  const SizeArray maskShape = maskRecorder->getShape();
  const SizeType numEntries = maskShape.empty() ? 0 : maskShape[0];
  const SizeType numNewEntries =
      std::accumulate(maskSizes.begin(), maskSizes.end(), SizeType {0});
  Status status = Status::Success;
  if (numNewEntries > 0) {
    status = maskRecorder->writeDataBlock(
        {numNewEntries}, {numEntries}, type, entries);
  }

  // Append the index, i.e., the end of each mask in the mask column (the
  // range of the uint32 index is checked by addRois)
  std::vector<uint32_t> indexValues(numRois);
  SizeType end = numEntries;
  for (SizeType i = 0; i < numRois; ++i) {
    end += maskSizes[i];
    indexValues[i] = static_cast<uint32_t>(end);
  }
  auto indexRecorder = indexColumn->recordData();
  const SizeArray indexShape = indexRecorder->getShape();
  const SizeType numIndexRows = indexShape.empty() ? 0 : indexShape[0];
  status = status
      && indexRecorder->writeDataBlock(
          {numRois}, {numIndexRows}, IO::BaseDataType::U32, indexValues.data());
  return status;
}

namespace
{
/**
 * @brief Read a ragged compound mask column and split it into one list of
 * entries per ROI.
 */
template<typename EntryT>
std::vector<std::vector<EntryT>> readRaggedMasks(
    const std::shared_ptr<AQNWB::IO::BaseIO>& io,
    const std::string& tablePath,
    const std::string& maskName,
    const AQNWB::IO::BaseDataType& entryType)
{
  std::vector<std::vector<EntryT>> masks;
  const std::string maskPath = AQNWB::mergePaths(tablePath, maskName);
  const std::string indexPath = maskPath + "_index";
  if (io == nullptr || !io->objectExists(maskPath)
      || !io->objectExists(indexPath))
  {
    return masks;
  }
  // Read the entries into the layout of EntryT. HDF5 matches the members by
  // name and converts their types (e.g., uint16 coordinates in the file).
  auto entries = AQNWB::IO::DataBlock<EntryT>::fromGeneric(
      io->readCompoundDataset(maskPath, entryType));
  // The index may use any unsigned integer type (e.g., uint8 in files
  // written by hdmf), so convert it to SizeType
  std::vector<SizeType> ends;
  std::visit(
      [&ends](const auto& values)
      {
        using VectorT = std::decay_t<decltype(values)>;
        if constexpr (std::is_same_v<VectorT, std::monostate>) {
          throw std::invalid_argument(
              "PlaneSegmentation: unsupported data type of the mask index");
        } else if constexpr (std::is_integral_v<typename VectorT::value_type>) {
          ends.resize(values.size());
          std::transform(values.begin(),
                         values.end(),
                         ends.begin(),
                         [](const auto& value)
                         { return static_cast<SizeType>(value); });
        } else {
          throw std::invalid_argument(
              "PlaneSegmentation: the mask index must "
              "use an integer data type");
        }
      },
      io->readDataset(indexPath).as_variant());
  SizeType start = 0;
  for (const SizeType end : ends) {
    if (end < start || end > entries.data.size()) {
      throw std::invalid_argument("PlaneSegmentation: invalid " + maskName
                                  + "_index");
    }
    masks.emplace_back(
        entries.data.begin() + static_cast<std::ptrdiff_t>(start),
        entries.data.begin() + static_cast<std::ptrdiff_t>(end));
    start = end;
  }
  return masks;
}
}  // namespace

std::vector<std::vector<PlaneSegmentation::PixelMaskEntry>>
PlaneSegmentation::readPixelMasks() const
{
  return readRaggedMasks<PixelMaskEntry>(
      getIO(), m_path, "pixel_mask", getPixelMaskType());
}

std::vector<std::vector<PlaneSegmentation::VoxelMaskEntry>>
PlaneSegmentation::readVoxelMasks() const
{
  return readRaggedMasks<VoxelMaskEntry>(
      getIO(), m_path, "voxel_mask", getVoxelMaskType());
}

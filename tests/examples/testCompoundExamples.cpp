#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Types.hpp"
#include "Utils.hpp"
#include "io/BaseIO.hpp"
#include "io/ReadIO.hpp"
#include "testUtils.hpp"

using namespace AQNWB;
using namespace AQNWB::IO;

TEST_CASE("Compound data type examples", "[compound]")
{
  // [example_compound_type]
  struct PixelMask
  {
    uint32_t x;
    uint32_t y;
    float weight;
  };
  auto type = BaseDataType::Compound(
      {{"x", BaseDataType::T_U32, offsetof(PixelMask, x)},
       {"y", BaseDataType::T_U32, offsetof(PixelMask, y)},
       {"weight", BaseDataType::T_F32, offsetof(PixelMask, weight)}},
      sizeof(PixelMask));
  // [example_compound_type]
  REQUIRE(type.isCompound());

  std::string path = getTestFilePath("ExampleCompound.h5");
  std::string datasetPath = "/pixel_mask";
  std::shared_ptr<BaseIO> io = createIO("HDF5", path);
  io->open();
  auto recorder =
      io->createArrayDataSet(ArrayDataSetConfig(type, {0}, {10}), datasetPath);
  REQUIRE(recorder != nullptr);
  std::vector<PixelMask> masks = {{1, 2, 0.5f}, {3, 4, 1.0f}};
  REQUIRE(recorder->writeDataBlock({2}, {0}, type, masks.data())
          == Status::Success);
  io->close();

  io->open(FileMode::ReadOnly);
  // [example_compound_read]
  // Read the compound data as an array of PixelMask. The type describes the
  // layout of PixelMask, so the members are matched by name.
  auto block =
      DataBlock<PixelMask>::fromCompound(io->readDataset(datasetPath), type);
  // [example_compound_read]
  REQUIRE(block.shape == SizeArray {2});
  REQUIRE(block.data[1].x == 3);
  REQUIRE(block.data[1].y == 4);
  REQUIRE(block.data[0].weight == Catch::Approx(0.5f));
  io->close();
}

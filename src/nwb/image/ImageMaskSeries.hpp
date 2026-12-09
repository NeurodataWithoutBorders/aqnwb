#pragma once

#include <memory>
#include <string>

#include "io/BaseIO.hpp"
#include "nwb/image/ImageSeries.hpp"
#include "spec/core.hpp"

namespace AQNWB::NWB
{
/**
 * @brief An alpha mask that is applied to a presented visual stimulus.
 *
 * The data are the masks (0 means transparent, 1 means opaque) for the frames
 * of the masked ImageSeries.
 *
 * @note ImageMaskSeries is DEPRECATED in the NWB schema.
 */
class ImageMaskSeries : public ImageSeries
{
public:
  // Register the ImageMaskSeries as a subclass of ImageSeries
  REGISTER_SUBCLASS(ImageMaskSeries,
                    ImageSeries,
                    AQNWB::SPEC::CORE::namespaceName)

  /**
   * @brief Specification for initializing an ImageMaskSeries.
   */
  struct Spec : public ImageSeries::Spec
  {
    /// @brief Link to the ImageSeries that the mask is applied to. Required.
    DEFINE_SPEC_FIELD(Spec,
                      std::shared_ptr<ImageSeries>,
                      maskedImageSeries,
                      withMaskedImageSeries,
                      nullptr)

    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, data, withData)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, unit, withUnit)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, description, withDescription)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, comments, withComments)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, conversion, withConversion)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, resolution, withResolution)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, offset, withOffset)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, continuity, withContinuity)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, startingTime, withStartingTime)
    INHERIT_SPEC_SETTER(Spec,
                        ImageSeries::Spec,
                        startingTimeRate,
                        withStartingTimeRate)
    INHERIT_SPEC_SETTER(Spec,
                        ImageSeries::Spec,
                        controlDescription,
                        withControlDescription)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, format, withFormat)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, dimension, withDimension)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, externalFile, withExternalFile)
    INHERIT_SPEC_SETTER(Spec,
                        ImageSeries::Spec,
                        externalFileStartingFrame,
                        withExternalFileStartingFrame)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, numSamples, withNumSamples)
    INHERIT_SPEC_SETTER(Spec, ImageSeries::Spec, device, withDevice)

    /**
     * @brief Validate the spec.
     *
     * In addition to the checks of ImageSeries::Spec::validate(), checks that
     * the maskedImageSeries is set.
     *
     * @return Status::Success if the spec is valid, otherwise Status::Failure.
     */
    Status validate() const override;
  };

  /**
   * @brief Destructor
   */
  ~ImageMaskSeries() override;

  /**
   * @brief Initializes the ImageMaskSeries from a spec.
   * @param spec The specification of the ImageMaskSeries.
   * @return Status::Success if successful, otherwise Status::Failure.
   */
  Status initialize(const Spec& spec);

  DEFINE_REGISTERED_FIELD(readMaskedImageSeries,
                          ImageSeries,
                          "masked_imageseries",
                          The ImageSeries that the mask is applied to)

protected:
  /**
   * @brief Constructor.
   * @param path The location of the ImageMaskSeries in the file.
   * @param io A shared pointer to the IO object.
   */
  ImageMaskSeries(const std::string& path, std::shared_ptr<IO::BaseIO> io);
};
}  // namespace AQNWB::NWB

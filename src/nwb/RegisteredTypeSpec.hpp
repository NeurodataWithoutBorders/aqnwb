#pragma once

#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include "Types.hpp"
#include "io/BaseIO.hpp"

namespace AQNWB::NWB
{

/**
 * @brief Base class for the specification of a neurodata_type instance.
 *
 * A spec bundles all the values needed to initialize an instance of a
 * RegisteredType (e.g., attributes, dataset configurations, and links to other
 * objects). Each RegisteredType subclass `T` defines a nested `T::Spec` struct
 * that inherits from the spec of its parent type (mirroring the inheritance
 * defined in the schema) and is passed to `T::initialize(const T::Spec&)`.
 *
 * Separating the specification from the initialization makes it possible to
 * create, inspect, modify, and validate the configuration of an object before
 * any data is written to the file. Objects are created and initialized in two
 * steps:
 *
 * \snippet examples/test_RegisteredTypeSpec_example.cpp example_spec_usage
 *
 * The `initialize(const Spec&)` methods follow this contract:
 * - All checks run before anything is written to the file, i.e., the
 *   validate() method of the spec and the checks that depend on the file
 *   (e.g., that a link target or the electrodes table exists). If a check
 *   fails, initialize returns Status::Failure and writes nothing.
 * - Failures after the checks are I/O errors. In this case, the object may be
 *   partially written to the file. Changes are not rolled back.
 *
 * To follow the contract, types that check the file do so before calling the
 * initialize method of their parent, which creates the object in the file.
 * The spec itself is validated once by Container::initialize, which calls the
 * virtual validate() method of the spec, i.e., derived types do not need to
 * call validate() themselves.
 *
 * Specs are defined using the macros `DEFINE_SPEC_FIELD` and
 * `INHERIT_SPEC_SETTER`, e.g.:
 *
 * \snippet examples/test_RegisteredTypeSpec_example.cpp example_spec_class
 */
struct RegisteredTypeSpec
{
  /**
   * @brief Virtual destructor.
   */
  virtual ~RegisteredTypeSpec() = default;

  /**
   * @brief Validate the values of the spec against the schema.
   *
   * Validation checks that are possible without access to the file, e.g.,
   * that required values are set or that a link target is not null.
   * Overrides must call the `validate` method of their base spec first.
   *
   * @return Status::Success if the spec is valid, otherwise Status::Failure.
   */
  virtual Types::Status validate() const { return Types::Status::Success; }
};

namespace detail
{
/**
 * @brief Parameter type of the typed setter of a spec field.
 *
 * `T` for a field of type `std::optional<T>`, so that the setter accepts
 * braced initializer lists (e.g., `withKeywords({"a", "b"})`), otherwise the
 * type of the field.
 */
template<typename T>
struct SpecSetterParam
{
  /// @brief The parameter type.
  using type = T;
};

/// @brief Specialization for optional fields.
template<typename T>
struct SpecSetterParam<std::optional<T>>
{
  /// @brief The parameter type.
  using type = T;
};

/// @brief Parameter type of the typed setter of a spec field.
template<typename T>
using SpecSetterParamT = typename SpecSetterParam<T>::type;

/**
 * @brief Whether an argument of type `U` sets an optional field directly.
 *
 * True if the field is a `std::optional<T>` and `U` is `std::optional<T>` or
 * `std::nullopt_t`, e.g., to unset the field via `std::nullopt`.
 */
template<typename Field, typename U>
struct IsOptionalSpecArg : std::false_type
{
};

/// @brief Specialization for optional fields.
template<typename T, typename U>
struct IsOptionalSpecArg<std::optional<T>, U>
    : std::bool_constant<std::is_same_v<std::decay_t<U>, std::optional<T>>
                         || std::is_same_v<std::decay_t<U>, std::nullopt_t>>
{
};

/**
 * @brief Whether `T` has a `clone()` method that returns a copy as
 * `std::shared_ptr<const T>` (e.g., IO::BaseArrayDataSetConfig).
 */
template<typename T, typename = void>
struct IsClonable : std::false_type
{
};

/// @brief Specialization for types with a matching `clone()` method.
template<typename T>
struct IsClonable<T,
                  std::enable_if_t<std::is_convertible_v<
                      decltype(std::declval<const T&>().clone()),
                      std::shared_ptr<const T>>>> : std::true_type
{
};

/**
 * @brief Whether an argument of type `U` sets a field of type `Field` via a
 * copy of the argument.
 *
 * True if the field is a `std::shared_ptr<const T>` of a clonable type `T`
 * (see IsClonable) and `U` is `T` or a subclass of `T`, e.g., to pass an
 * IO::ArrayDataSetConfig for a field of type
 * `std::shared_ptr<const IO::BaseArrayDataSetConfig>`.
 */
template<typename Field, typename U>
struct IsCloneSpecArg : std::false_type
{
};

/// @brief Specialization for shared pointers to const values.
template<typename T, typename U>
struct IsCloneSpecArg<std::shared_ptr<const T>, U>
    : std::bool_constant<IsClonable<T>::value
                         && std::is_base_of_v<T, std::decay_t<U>>>
{
};

/**
 * @brief Copy a value via its `clone()` method for a spec field.
 * @tparam Field The type of the field, i.e., `std::shared_ptr<const T>`.
 * @param value The value to copy, of type `T` or a subclass of `T`.
 * @param setter The name of the setter, used in the error message.
 * @return The copy, or nullptr if the value could not be copied.
 */
template<typename Field, typename U>
Field cloneSpecValue(const U& value, const char* setter)
{
  Field copy = value.clone();
  if (copy == nullptr) {
    std::cerr << setter << ": The value could not be copied." << std::endl;
  }
  return copy;
}

/**
 * @brief Whether `T` has a nested `T::Spec` that derives from
 * RegisteredTypeSpec.
 *
 * `T::Spec` may be the spec of the parent type (e.g.,
 * `using Spec = DynamicTable::Spec;`) if `T` adds no fields.
 */
template<typename T, typename = void>
struct HasRegisteredTypeSpec : std::false_type
{
};

/// @brief Specialization for types with a nested `Spec`.
template<typename T>
struct HasRegisteredTypeSpec<T, std::void_t<typename T::Spec>>
    : std::is_base_of<RegisteredTypeSpec, typename T::Spec>
{
};

/**
 * @brief Whether `T` has a public `Status initialize(const T::Spec&)`.
 *
 * The parameter type must be exactly `const T::Spec&`. The `initialize` of a
 * parent type only counts if `T::Spec` is the spec of the parent type, so a
 * type that defines its own `Spec` must also define its own `initialize`.
 */
template<typename T, typename = void>
struct HasSpecInitialize : std::false_type
{
};

/// @brief Specialization for types with a matching `initialize`.
template<typename T>
struct HasSpecInitialize<
    T,
    std::void_t<decltype(static_cast<Types::Status (T::*)(
                             const typename T::Spec&)>(&T::initialize))>>
    : std::true_type
{
};
}  // namespace detail

}  // namespace AQNWB::NWB

/**
 * @brief Macro to define a field of a spec along with a setter method.
 *
 * The setter returns a reference to the spec to allow chaining of setters,
 * e.g., `MyType::Spec().withDescription("...").withLocation("...")`.
 *
 * Required fields should use a plain type. Optional fields should use
 * `std::optional<T>` with `std::nullopt` as the default value, so that the
 * `initialize` method only writes the field if it has been set.
 *
 * The setter of an optional field takes a `T`, so it also accepts braced
 * initializer lists (e.g., `withKeywords({"a", "b"})`). A second overload
 * takes a `std::optional<T>` or `std::nullopt` (to unset the field). For other
 * fields, the setter takes the type of the field.
 *
 * The setter of a field of type `std::shared_ptr<const T>`, where `T` has a
 * `clone()` method (e.g., IO::BaseArrayDataSetConfig), also takes a `T` or a
 * subclass of `T` by reference and stores a copy via `clone()`, so that the
 * settings of the subclass are kept (e.g., `withData(IO::ArrayDataSetConfig(
 * ...))`). If the copy fails, the field is set to nullptr, which `validate()`
 * reports for required fields. Links to other objects (e.g.,
 * `std::shared_ptr<Device>`) have no `clone()` method and are shared.
 *
 * The field is documented via a regular Doxygen comment block preceding the
 * macro, e.g.:
 *
 * \snippet examples/test_RegisteredTypeSpec_example.cpp example_spec_derived
 *
 * @note
 * The Doxyfile.in defines a simplified expansion of this macro for generating
 * the documentation. It also generates the documentation of the setters, which
 * have no doc comment in the code. Changes to the macro (e.g., to the overloads
 * of the setters) should be reflected there as well.
 *
 * @param SPEC The spec type that the field is defined in.
 * @param TYPE The type of the field. Types that contain commas must be
 * defined via a type alias first.
 * @param MEMBER The name of the member variable.
 * @param SETTER The name of the setter method, e.g., `withDescription`.
 * @param ... The default value of the field, e.g., `""`, `std::nullopt`,
 * or `{1, 2}`.
 */
#define DEFINE_SPEC_FIELD(SPEC, TYPE, MEMBER, SETTER, ...) \
  TYPE MEMBER = __VA_ARGS__; \
  SPEC& SETTER(::AQNWB::NWB::detail::SpecSetterParamT<TYPE> value) \
  { \
    MEMBER = std::move(value); \
    return *this; \
  } \
  template<typename U, \
           std::enable_if_t< \
               ::AQNWB::NWB::detail::IsOptionalSpecArg<TYPE, U>::value, \
               int> = 0> \
  SPEC& SETTER(U&& value) \
  { \
    MEMBER = std::forward<U>(value); \
    return *this; \
  } \
  template< \
      typename U, \
      std::enable_if_t<::AQNWB::NWB::detail::IsCloneSpecArg<TYPE, U>::value, \
                       int> = 0> \
  SPEC& SETTER(const U& value) \
  { \
    MEMBER = \
        ::AQNWB::NWB::detail::cloneSpecValue<TYPE>(value, #SPEC "::" #SETTER); \
    return *this; \
  }

/**
 * @brief Macro to re-expose a setter of a base spec with the derived spec as
 * return type.
 *
 * Setters defined via `DEFINE_SPEC_FIELD` return a reference to the spec they
 * are defined in. To be able to chain setters of a derived spec with the
 * setters inherited from a base spec, the derived spec re-exposes the
 * inherited setters via this macro, e.g.:
 *
 * \snippet examples/test_RegisteredTypeSpec_example.cpp example_spec_derived
 *
 * The macro defines two overloads, which both call the setter of the base
 * spec:
 * - A setter that takes the type of the field (`decltype(BASE_SPEC::MEMBER)`),
 *   or `T` for a field of type `std::optional<T>`, as the setters defined via
 *   `DEFINE_SPEC_FIELD`. It accepts braced initializer lists (e.g.,
 *   `withChannelVector({ch0, ch1})`) and documents the type of the field.
 * - A template that forwards any other arguments to the overloads of the base
 *   setter (e.g., the overload of `withData` that copies a configuration).
 *   A declaration in the derived spec hides all base overloads with the same
 *   name, so the template keeps them available.
 *
 * @note
 * The Doxyfile.in defines a simplified expansion of this macro for generating
 * the documentation. It also generates the documentation of the setters, which
 * have no doc comment in the code. Changes to the macro (e.g., to the overloads
 * of the setters) should be reflected there as well.
 *
 * @param SPEC The derived spec type.
 * @param BASE_SPEC The base spec type that defines the setter.
 * @param MEMBER The member of the base spec that the setter sets.
 * @param SETTER The name of the setter method.
 */
#define INHERIT_SPEC_SETTER(SPEC, BASE_SPEC, MEMBER, SETTER) \
  SPEC& SETTER( \
      ::AQNWB::NWB::detail::SpecSetterParamT<decltype(BASE_SPEC::MEMBER)> \
          value) \
  { \
    BASE_SPEC::SETTER(std::move(value)); \
    return *this; \
  } \
  template<typename... Args> \
  SPEC& SETTER(Args&&... args) \
  { \
    BASE_SPEC::SETTER(std::forward<Args>(args)...); \
    return *this; \
  }

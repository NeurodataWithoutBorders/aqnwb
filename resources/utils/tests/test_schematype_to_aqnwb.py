"""
Tests for the schematype_to_aqnwb utility.

The tests generate code for a small test extension and check the generated Spec structs,
initialize methods, and AQNWB-TODO markers. Run via:

    uv run --with pytest --with hdmf --with pynwb --with ruamel.yaml pytest resources/utils/tests
"""

import argparse
import re
import sys
from pathlib import Path

import pytest

UTILS_DIR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(UTILS_DIR))

import schematype_to_aqnwb as generator  # noqa: E402

AQNWB_SRC_DIR = UTILS_DIR.parent.parent / "src"

NAMESPACE_YAML = """namespaces:
- author:
  - Test Author
  contact:
  - test@example.com
  doc: Test extension for the schematype_to_aqnwb utility
  name: ndx-test
  schema:
  - namespace: core
    neurodata_types:
    - Device
    - TimeSeries
    - DynamicTable
    - NWBContainer
  - source: ndx-test.extensions.yaml
  version: 0.1.0
"""

EXTENSIONS_YAML = """groups:
- neurodata_type_def: TestDevice
  neurodata_type_inc: Device
  doc: A test device
  attributes:
  - name: asset_tag
    dtype: text
    doc: The asset tag
  - name: gain
    dtype: float32
    doc: The gain
    required: false
  - name: fixed_label
    dtype: text
    value: fixed
    doc: A fixed label
  - name: channels
    dtype: int32
    shape:
    - null
    default_value:
    - 1
    - 2
    doc: The channels
    required: false
  datasets:
  - name: firmware
    dtype: text
    doc: The firmware version
  - name: calibration
    dtype: float32
    shape:
    - null
    doc: Calibration values
    quantity: '?'
    attributes:
    - name: unit
      dtype: text
      default_value: volts
      doc: The unit
      required: false
  groups:
  - neurodata_type_inc: NWBContainer
    doc: Components of the device
    quantity: '*'
  links:
  - name: parent_device
    target_type: Device
    doc: The parent device
- neurodata_type_def: TestSeries
  neurodata_type_inc: TimeSeries
  doc: A test time series
  attributes:
  - name: exposure_time
    dtype: float32
    doc: The exposure time
    required: false
  links:
  - name: device
    target_type: TestDevice
    doc: The device used
    quantity: '?'
- neurodata_type_def: TestTable
  neurodata_type_inc: DynamicTable
  doc: A test table
  datasets:
  - name: value
    neurodata_type_inc: VectorData
    dtype: float32
    doc: The values
datasets:
- neurodata_type_def: TestPairs
  neurodata_type_inc: VectorData
  dtype: float64
  dims:
  - num_rows
  - start|end
  shape:
  - null
  - 2
  doc: Pairs of values
"""


def run_generator(tmp_path: Path, extra_args=None) -> Path:
    """Write the test extension, run the generator, and return the output directory."""
    schema_dir = tmp_path / "schema"
    schema_dir.mkdir()
    (schema_dir / "ndx-test.namespace.yaml").write_text(NAMESPACE_YAML)
    (schema_dir / "ndx-test.extensions.yaml").write_text(EXTENSIONS_YAML)
    output_dir = tmp_path / "output"
    parser = argparse.ArgumentParser()
    generator.setup_parser(parser)
    args = parser.parse_args(
        [str(schema_dir / "ndx-test.namespace.yaml"), str(output_dir), "--generate-test-app",
         "--aqnwb-src-dir", str(AQNWB_SRC_DIR)] + (extra_args or []))
    generator.main(args)
    return output_dir


@pytest.fixture(scope="module")
def generated(tmp_path_factory) -> Path:
    return run_generator(tmp_path_factory.mktemp("generated"))


def read(output_dir: Path, type_name: str, ext: str) -> str:
    matches = list(output_dir.rglob(f"{type_name}.{ext}"))
    assert len(matches) == 1, f"Expected one {type_name}.{ext} but found {matches}"
    return matches[0].read_text()


def test_scan_aqnwb_types():
    aqnwb_types = generator.scan_aqnwb_types(AQNWB_SRC_DIR)
    time_series = aqnwb_types[("core", "TimeSeries")]
    assert time_series["cpp_class"] == "AQNWB::NWB::TimeSeries"
    assert time_series["include"] == "nwb/base/TimeSeries.hpp"
    assert time_series["has_spec"]
    assert "withData" in time_series["setters"]
    assert "withUnit" in time_series["setters"]
    assert ("hdmf-common", "DynamicTable") in aqnwb_types
    # The setters map to the members they set, including re-exposed setters of a derived spec
    assert time_series["setters"]["withData"] == "data"
    assert time_series["setters"]["withUnit"] == "unit"
    assert aqnwb_types[("core", "ElectricalSeries")]["setters"]["withData"] == "data"
    assert aqnwb_types[("core", "SpikeEventSeries")]["setters"]["withChannelVector"] == "channelVector"


def test_existing_aqnwb_types_are_reused(generated):
    # Types implemented in AqNWB are not generated
    assert not list(generated.rglob("Device.hpp"))
    assert not list(generated.rglob("TimeSeries.hpp"))
    header = read(generated, "TestDevice", "hpp")
    assert '#include "nwb/device/Device.hpp"' in header
    assert "class TestDevice : public AQNWB::NWB::Device" in header
    assert "struct Spec : public AQNWB::NWB::Device::Spec" in header
    # The test app only includes the generated types
    main_cpp = (generated / "test_app" / "main.cpp").read_text()
    assert "NDX_TEST::TestDevice::Spec" in main_cpp
    assert "AQNWB::NWB::Device>" not in main_cpp


def test_spec_fields(generated):
    header = read(generated, "TestDevice", "hpp")
    assert "struct Spec : public AQNWB::NWB::Device::Spec" in header
    # Required attribute, optional attribute, and array attribute with a default value
    assert "DEFINE_SPEC_FIELD(Spec, std::string, assetTag, withAssetTag, \"\")" in header
    assert "DEFINE_SPEC_FIELD(Spec, std::optional<float>, gain, withGain, std::nullopt)" in header
    assert "DEFINE_SPEC_FIELD(Spec, std::vector<int32_t>, channels, withChannels, {1, 2})" in header
    # Fixed values are not part of the Spec
    assert "fixedLabel" not in header
    # Scalar text dataset and optional array dataset
    assert "DEFINE_SPEC_FIELD(Spec, std::string, firmware, withFirmware, \"\")" in header
    assert ("DEFINE_SPEC_FIELD(Spec, std::shared_ptr<const AQNWB::IO::BaseArrayDataSetConfig>, "
            "calibration, withCalibration, nullptr)") in header
    # Link
    assert ("DEFINE_SPEC_FIELD(Spec, std::shared_ptr<AQNWB::NWB::Device>, parentDevice, "
            "withParentDevice, nullptr)") in header
    assert "readParentDevice" in header
    # Inherited setters of the AqNWB Device::Spec
    assert "INHERIT_SPEC_SETTER(Spec, AQNWB::NWB::Device::Spec, description, withDescription)" in header
    assert "INHERIT_SPEC_SETTER(Spec, AQNWB::NWB::Device::Spec, manufacturer, withManufacturer)" in header
    assert "Status initialize(const Spec& spec);" in header


def test_initialize_and_validate(generated):
    impl = read(generated, "TestDevice", "cpp")
    assert "Status status = AQNWB::NWB::Device::Spec::validate();" in impl
    assert "if (assetTag.empty())" in impl
    assert "if (parentDevice == nullptr)" in impl
    assert "Status status = AQNWB::NWB::Device::initialize(spec);" in impl
    assert 'ioPtr->createAttribute(spec.assetTag, m_path, "asset_tag")' in impl
    assert "if (spec.gain.has_value())" in impl
    assert 'ioPtr->createAttribute(fixedLabelValue, m_path, "fixed_label")' in impl
    assert 'spec.channels.data(), m_path, "channels", spec.channels.size()' in impl
    assert 'ioPtr->createStringDataSet(AQNWB::mergePaths(m_path, "firmware"), spec.firmware)' in impl
    # The attribute of the optional dataset is only created if the dataset is created
    assert re.search(r"if \(spec\.calibration != nullptr\) \{\s*status = status && "
                     r"ioPtr->createAttribute\(spec\.calibrationUnit", impl)
    assert 'ioPtr->createLink(AQNWB::mergePaths("/" + m_path, "parent_device")' in impl
    assert "AQNWB-TODO(child): Optional unnamed NWBContainer children" in impl
    assert '#include "nwb/device/Device.hpp"' in impl
    # The shape of a dataset is checked as defined in the schema
    assert "AQNWB::isShapeAllowed(config->getShape(), AQNWB::Types::VECTOR_SHAPE)" in impl
    assert 'calibration has an invalid shape.' in impl


def test_dataset_type_shape(generated):
    impl = read(generated, "TestPairs", "cpp")
    assert "std::dynamic_pointer_cast<const AQNWB::IO::ArrayDataSetConfig>(data)" in impl
    assert "std::vector<AQNWB::Types::SchemaShape> {{std::nullopt, 2}}" in impl


def test_timeseries_subtype(generated):
    header = read(generated, "TestSeries", "hpp")
    assert "struct Spec : public AQNWB::NWB::TimeSeries::Spec" in header
    assert "INHERIT_SPEC_SETTER(Spec, AQNWB::NWB::TimeSeries::Spec, data, withData)" in header
    assert "std::shared_ptr<NDX_TEST::TestDevice>, device, withDevice, nullptr" in header
    for category in ("nwbfile-helper", "write-helper", "chunking"):
        assert f"AQNWB-TODO({category})" in header
    impl = read(generated, "TestSeries", "cpp")
    # The link is optional and therefore not validated
    assert "device == nullptr" not in impl


def test_dynamic_table_subtype(generated):
    header = read(generated, "TestTable", "hpp")
    assert "struct Spec : public AQNWB::NWB::DynamicTable::Spec" in header
    assert "static std::vector<AQNWB::NWB::ColumnSpecPtr> createDefaultColumnSpecs();" in header
    assert "validateColumnSpecs(" in header
    impl = read(generated, "TestTable", "cpp")
    assert "tableSpec.columns = createDefaultColumnSpecs();" in impl
    assert "AQNWB-TODO(table-columns): Add the specs of the required columns via ColumnSpec<T>::create: value (VectorData" in impl
    # The columns are checked with the class, data types, and shapes of the schema
    assert re.search(r'checkColumnSpec<AQNWB::NWB::VectorData>\(\s*"value", columnSpecs, '
                     r'\{AQNWB::IO::BaseDataType::F32, AQNWB::IO::BaseDataType::F64\}, .*, !isSubset\);', impl)
    # Columns are not reported as children
    assert "AQNWB-TODO(child)" not in impl


def test_todo_markers_use_known_categories(generated):
    pattern = re.compile(r"AQNWB-TODO\(([\w-]+)\): .* -- see ")
    found = set()
    for path in generated.rglob("*.?pp"):
        for line in path.read_text().splitlines():
            if "AQNWB-TODO(" in line:
                match = pattern.search(line)
                assert match, f"Malformed AQNWB-TODO in {path}: {line}"
                found.add(match.group(1))
    assert found
    assert found <= set(generator.AQNWB_TODO_REFERENCES)


def test_no_reuse_aqnwb_types(tmp_path):
    output_dir = run_generator(tmp_path, ["--no-reuse-aqnwb-types"])
    assert list(output_dir.rglob("Device.hpp"))
    header = read(output_dir, "TestDevice", "hpp")
    assert "class TestDevice : public CORE::Device" in header
    assert "struct Spec : public CORE::Device::Spec" in header
    # The generated Data has no data in its Spec, so the shape of data is only a TODO
    impl = read(output_dir, "TestPairs", "cpp")
    assert "dynamic_pointer_cast<const AQNWB::IO::ArrayDataSetConfig>(data)" not in impl
    assert "AQNWB-TODO(parent-spec): Check the shape of data" in impl


# Extension with edge cases for the generator. The CI also compiles the generated code (see
# .github/workflows/generate-classes.yml).
EDGE_SCHEMA_DIR = Path(__file__).parent / "data" / "ndx-edge"


@pytest.fixture(scope="module")
def generated_edge(tmp_path_factory) -> Path:
    tmp_path = tmp_path_factory.mktemp("edge")
    schema_dir = EDGE_SCHEMA_DIR
    output_dir = tmp_path / "output"
    parser = argparse.ArgumentParser()
    generator.setup_parser(parser)
    args = parser.parse_args(
        [str(schema_dir / "ndx-edge.namespace.yaml"), str(output_dir),
         "--aqnwb-src-dir", str(AQNWB_SRC_DIR)])
    generator.main(args)
    return output_dir


def test_scan_is_per_class():
    aqnwb_types = generator.scan_aqnwb_types(AQNWB_SRC_DIR)
    # A Spec alias (`using Spec = DynamicTable::Spec;`) counts as the type's own Spec
    time_intervals = aqnwb_types[("core", "TimeIntervals")]
    assert time_intervals["has_spec"]
    assert time_intervals["spec_class"] == "AQNWB::NWB::TimeIntervals"
    # Setters of other structs in the same class (NWBFile::GeneralMetadataSpec) are not included
    nwbfile = aqnwb_types[("core", "NWBFile")]
    assert nwbfile["spec_class"] == "AQNWB::NWB::NWBFile"
    assert "withIdentifier" in nwbfile["setters"]
    assert not any(s.startswith("withExperiment") for s in nwbfile["setters"])
    assert "withDataCollection" not in nwbfile["setters"]


def test_scan_inherits_the_spec_of_the_base_class(tmp_path):
    # Types without their own Spec use the Spec of their nearest base class with a Spec
    header = tmp_path / "nwb" / "test" / "Types.hpp"
    header.parent.mkdir(parents=True)
    header.write_text(
        "class Base : public NWBContainer\n"
        "{\n"
        "public:\n"
        '  REGISTER_SUBCLASS(Base, NWBContainer, "test")\n'
        "  struct Spec : public NWBContainer::Spec\n"
        "  {\n"
        '    DEFINE_SPEC_FIELD(Spec, std::string, description, withDescription, "")\n'
        "  };\n"
        "};\n"
        "class Derived : public Base\n"
        "{\n"
        "public:\n"
        '  REGISTER_SUBCLASS(Derived, Base, "test")\n'
        "};\n"
    )
    aqnwb_types = generator.scan_aqnwb_types(tmp_path)
    assert aqnwb_types[("test", "Base")]["has_spec"]
    derived = aqnwb_types[("test", "Derived")]
    # has_spec means that a Spec is available, also an inherited one
    assert derived["has_spec"]
    assert derived["spec_class"] == "AQNWB::NWB::Base"
    assert "withDescription" in derived["setters"]


def test_parent_that_uses_the_spec_of_its_parent(tmp_path, monkeypatch):
    # A parent that uses the Spec of its own parent (e.g., a subtype of Image without its own Spec)
    # still has initialize(const Spec&), which REGISTER_SUBCLASS_IMPL checks. So the generated type
    # calls the initialize method of its direct parent, without a parent-spec TODO.
    scan = generator.scan_aqnwb_types

    def scan_with_inherited_spec(src_dir):
        aqnwb_types = scan(src_dir)
        aqnwb_types[("core", "TimeIntervals")]["spec_class"] = "AQNWB::NWB::DynamicTable"
        return aqnwb_types

    monkeypatch.setattr(generator, "scan_aqnwb_types", scan_with_inherited_spec)
    output_dir = tmp_path / "output"
    parser = argparse.ArgumentParser()
    generator.setup_parser(parser)
    generator.main(parser.parse_args(
        [str(EDGE_SCHEMA_DIR / "ndx-edge.namespace.yaml"), str(output_dir),
         "--aqnwb-src-dir", str(AQNWB_SRC_DIR)]))
    impl = read(output_dir, "EdgeTrials", "cpp")
    assert "Status status = AQNWB::NWB::TimeIntervals::initialize(spec);" in impl
    assert "AQNWB::NWB::DynamicTable::initialize" not in impl
    assert "AQNWB-TODO(parent-spec)" not in impl


def test_untyped_groups_and_names(generated_edge):
    header = read(generated_edge, "EdgeContainer", "hpp")
    impl = read(generated_edge, "EdgeContainer", "cpp")
    # Required untyped groups are created before their attributes
    assert 'ioPtr->createGroup(AQNWB::mergePaths(m_path, "meta"))' in impl
    assert impl.index('createGroup(AQNWB::mergePaths(m_path, "meta"))') < impl.index('"info")')
    # Attributes of optional untyped groups are not part of the Spec
    assert "extraNote" not in header
    assert "AQNWB-TODO(child): Optional group 'extra'" in impl
    # C++ keywords and name collisions are renamed
    assert "DEFINE_SPEC_FIELD(Spec, std::string, classValue, withClassValue" in header
    assert header.count("DEFINE_SPEC_FIELD(Spec, std::string, metaInfo,") == 1
    assert "metaInfo2" in header or "metaInfo" in header
    # bool defaults and required numeric scalars
    assert "DEFINE_SPEC_FIELD(Spec, bool, enabled, withEnabled, true)" in header
    assert "DEFINE_SPEC_FIELD(Spec, std::optional<int32_t>, count, withCount, std::nullopt)" in header
    assert "if (!count.has_value())" in impl
    # Reference attributes
    assert "std::shared_ptr<AQNWB::NWB::Device>, device, withDevice, nullptr" in header
    assert 'ioPtr->createReferenceAttribute(spec.device->getPath(), m_path, "device")' in impl
    # Link and reference targets are checked before anything is written
    assert impl.index('checkLinkTarget(spec.device, "device")') < impl.index("NWBContainer::initialize(spec)")
    assert "} // namespace NDX_EDGE" in header


def test_subtype_of_aqnwb_table(generated_edge):
    header = read(generated_edge, "EdgeTrials", "hpp")
    impl = read(generated_edge, "EdgeTrials", "cpp")
    assert "struct Spec : public AQNWB::NWB::TimeIntervals::Spec" in header
    assert "Status status = AQNWB::NWB::TimeIntervals::initialize(spec);" in impl
    assert "AQNWB-TODO(parent-spec)" not in impl
    assert "AQNWB-TODO(table-columns)" in impl
    # No stubs that would call TimeIntervals::createDefaultColumnSpecs without arguments
    assert "createDefaultColumnSpecs();" not in header


def test_overrides_and_dataset_types(generated_edge):
    impl = read(generated_edge, "EdgeSeries", "cpp")
    assert "AQNWB-TODO(override): data is inherited and redefined by this type" in impl
    # Dataset types get a Spec and initialize(const Spec&) like group types, with the setters
    # of the parent Spec (e.g., VectorData::Spec) and no positional initialize method
    header = read(generated_edge, "EdgeColumn", "hpp")
    assert "struct Spec : public AQNWB::NWB::VectorData::Spec" in header
    assert "INHERIT_SPEC_SETTER(Spec, AQNWB::NWB::VectorData::Spec, data, withData)" in header
    assert "INHERIT_SPEC_SETTER(Spec, AQNWB::NWB::VectorData::Spec, description, withDescription)" in header
    assert "Status initialize(const Spec& spec);" in header
    impl = read(generated_edge, "EdgeColumn", "cpp")
    assert "AQNWB::NWB::VectorData::initialize(spec)" in impl

"""Parameter companions for compiled L-Py models, without a Qt dependency."""

import copy
from dataclasses import dataclass
import json
import math
import os
from pathlib import Path
import stat
import sys
from tempfile import NamedTemporaryFile

from openalea.plantgl import all as pgl

from . import LsystemParameters, default_lpyjson_version
from .scalar import BoolScalar, FloatScalar, IntegerScalar, StringScalar, scalar_from_json_rep


_SIGNED_MIN = -(2 ** 63)
_SIGNED_MAX = 2 ** 63 - 1
_UNSIGNED_MAX = 2 ** 64 - 1
_REAL_MAX = sys.float_info.max
_INTEGER_LIMITS = {"signed": (_SIGNED_MIN, _SIGNED_MAX), "unsigned": (0, _UNSIGNED_MAX)}
_DOCUMENT_FIELDS = {"schema", "version", "options", "materials", "credits", "parameters"}
_DEFAULT_COMPANION = object()
_SCALAR_TYPES = {"boolean": BoolScalar, "signed": IntegerScalar, "unsigned": IntegerScalar,
                 "real": FloatScalar, "text": StringScalar}
_GRAPHIC_TYPES = {"appearance": pgl.Appearance, "curve2d": pgl.Curve2D,
                  "function": pgl.Curve2D, "geometry": pgl.Geometry}
_CURVE_TYPES = {"BezierCurve2D", "NurbsCurve2D", "Polyline2D"}
_JSON_VALUE_TYPES = {
    "Instance", "Point2Array", "Point3Array", "Point4Array", "Color3Array", "Color4Array",
    "IndexArray", "Index3Array", "Index4Array", "GeometryArray", "RealArray", "Transform4Array",
    "Point2Matrix", "Point3Matrix", "Point4Matrix", "RealArray2", "Matrix2", "Matrix3", "Matrix4",
    "Transform4",
}


@dataclass(frozen=True)
class _GraphicSlot:
    """Keep the declared name and kind outside the mutable PlantGL object."""

    name: str
    kind: str

    def getName(self, value):
        return self.name

    def validate(self, value):
        expected = _GRAPHIC_TYPES.get(self.kind)
        if expected is None:
            raise ValueError(f"Unknown graphic kind {self.kind!r} for parameter {self.name!r}")
        if value is not None and (not isinstance(value, expected) or not value.isValid()):
            raise ValueError(f"Parameter {self.name!r} requires a valid PlantGL {self.kind} value")

    def to_json(self, value):
        from openalea.plantgl.algo.jsonrep import to_json_rep

        self.validate(value)
        return {"type": "NativeGraphic", "name": self.name, "kind": self.kind,
                "value": to_json_rep(value)}

    def getObjectForLsysContext(self, value):
        if self.kind == "function" and value is not None:
            return pgl.QuantisedFunction(value)
        return value


def graphic_parameters(parameters):
    """Return each graphic slot's category, declared kind and current editor value."""
    result = {}
    if parameters is not None:
        for category_name, category in parameters.categories.items():
            for name, (slot, value) in category.items.items():
                if not isinstance(slot, _GraphicSlot):
                    raise ValueError(f"Object {name!r} is missing a native graphic kind")
                if name in result:
                    raise ValueError(f"Duplicate parameter {name!r}")
                slot.validate(value)
                result[name] = (category_name, slot.kind, value)
    return result


def set_graphic_parameter(parameters, category_name, name, kind, value):
    """Insert a native graphic value, or replace its value in the same category."""
    slot = _GraphicSlot(name, kind)
    slot.validate(value)
    for existing_name, category in parameters.categories.items():
        if name in category.scalars or (name in category.items and existing_name != category_name):
            raise ValueError(f"Duplicate parameter {name!r}")
        if name in category.items:
            old_slot, _ = category.items[name]
            if not isinstance(old_slot, _GraphicSlot) or old_slot.kind != kind:
                raise ValueError(f"Cannot change the kind of parameter {name!r}")
    parameters.get_category(category_name).add_item(slot, value)


def _scene_type(name):
    from openalea.plantgl import scenegraph as sg

    value_type = getattr(sg, name, None)
    return value_type if isinstance(value_type, type) and issubclass(value_type, pgl.SceneObject) else None


def _prepare_graphic_json(value, directory):
    """Validate constructors and rebase external resources before loading."""
    if isinstance(value, list):
        return [_prepare_graphic_json(item, directory) for item in value]
    if not isinstance(value, dict):
        return value
    kind = value.get("type")
    if not isinstance(kind, str) or (_scene_type(kind) is None and kind not in _JSON_VALUE_TYPES):
        raise ValueError(f"Unsupported PlantGL JSON type {kind!r}")
    prepared = {key: _prepare_graphic_json(item, directory) for key, item in value.items()}
    if kind == "ImageTexture" and directory is not None:
        filename = prepared.get("filename")
        if isinstance(filename, str) and filename and not Path(filename).is_absolute():
            prepared["filename"] = str(directory / filename)
    return prepared


def _graphic_from_json(raw, slot, directory=None):
    from openalea.plantgl.algo.jsonrep import from_json_rep

    if raw is None:
        slot.validate(None)
        return None
    kind = raw.get("type") if isinstance(raw, dict) else None
    expected = _GRAPHIC_TYPES.get(slot.kind)
    value_type = _scene_type(kind) if isinstance(kind, str) else None
    if expected is None or value_type is None or not issubclass(value_type, expected):
        raise ValueError(f"Parameter {slot.name!r} requires PlantGL {slot.kind}, got {kind!r}")
    try:
        value = from_json_rep(_prepare_graphic_json(raw, directory))
    except Exception as error:
        raise ValueError(f"Invalid PlantGL object for parameter {slot.name!r}: {error}") from error
    slot.validate(value)
    return value


def _decode_graphic_parameter(item, directory=None):
    if item["type"] == "NativeGraphic":
        slot = _GraphicSlot(item["name"], item["kind"])
        raw = item["value"]
    else:
        kind = "geometry"
        if item["type"] in _CURVE_TYPES:
            kind = "function" if item.get("is_function") else "curve2d"
        slot = _GraphicSlot(item["name"], kind)
        raw = {key: value for key, value in item.items() if key != "is_function"}
    return slot, _graphic_from_json(raw, slot, directory)


def sidecar_path(filename):
    """Return the companion for this source path (for example, 'tree.lcpp.json')."""
    source = Path(filename)
    return source.with_name(source.name + ".json")


def _number(value):
    return type(value) in (int, float) and abs(value) <= _REAL_MAX


def _validate_scalar(scalar, native_type=None):
    value = scalar.value
    if isinstance(scalar, BoolScalar):
        valid = type(value) is bool
    elif isinstance(scalar, IntegerScalar):
        low, high = _INTEGER_LIMITS.get(native_type, (_SIGNED_MIN, _UNSIGNED_MAX))
        valid = type(value) is int and low <= value <= high
        if not (type(scalar.minvalue) is int and type(scalar.maxvalue) is int
                and _SIGNED_MIN <= scalar.minvalue <= scalar.maxvalue <= _UNSIGNED_MAX):
            raise ValueError(f"Invalid integer range for parameter {scalar.name!r}")
    elif isinstance(scalar, FloatScalar):
        valid = type(value) is float and math.isfinite(value)
        if not (_number(scalar.minvalue) and _number(scalar.maxvalue)
                and scalar.minvalue <= scalar.maxvalue):
            raise ValueError(f"Invalid real range for parameter {scalar.name!r}")
        if type(scalar.precision) is not int or scalar.precision < 0:
            raise ValueError(f"Invalid precision for parameter {scalar.name!r}")
    elif isinstance(scalar, StringScalar):
        valid = type(value) is str
        if valid:
            try:
                value.encode("utf-8")
            except UnicodeEncodeError as error:
                raise ValueError(f"Invalid UTF-8 text for parameter {scalar.name!r}") from error
    else:
        raise ValueError(f"Unsupported scalar type for parameter {scalar.name!r}")
    if not valid:
        raise ValueError(f"Invalid type or value for parameter {scalar.name!r}")
    if isinstance(scalar, (IntegerScalar, FloatScalar)) and not scalar.minvalue <= value <= scalar.maxvalue:
        raise ValueError(f"Value of parameter {scalar.name!r} is outside its range")


def parameter_overrides(parameters):
    """Validate the companion and return values for a native model update."""
    if parameters is None:
        return {}
    if (parameters.color_list or parameters.execOptions or parameters.animation_timestep is not None
            or any(parameters.credits.values())):
        raise ValueError("A C++ parameter companion only supports named parameters in categories")
    overrides = {}
    for scalar in parameters.get_scalars():
        if scalar.name in overrides:
            raise ValueError(f"Duplicate parameter {scalar.name!r}")
        _validate_scalar(scalar)
        overrides[scalar.name] = scalar.value
    for name, (_, _, value) in graphic_parameters(parameters).items():
        if name in overrides:
            raise ValueError(f"Duplicate parameter {name!r}")
        overrides[name] = value
    return overrides


def validate_parameters(metadata, parameters):
    """Validate a companion against declarations reported by the model."""
    overrides = parameter_overrides(parameters)
    if parameters is not None:
        for name in overrides:
            if name not in metadata:
                raise ValueError(f"Unknown parameter {name!r}")
        for scalar in parameters.get_scalars():
            native_type = metadata[scalar.name]["type"]
            if not isinstance(scalar, _SCALAR_TYPES.get(native_type, ())):
                raise ValueError(f"Parameter {scalar.name!r} requires a {native_type} value")
            _validate_scalar(scalar, native_type)
        for name, (_, kind, _) in graphic_parameters(parameters).items():
            native_type = metadata[name]["type"]
            if native_type != kind:
                raise ValueError(f"Parameter {name!r} requires a {native_type} value, got {kind}")
    return overrides


def _default_scalar(name, description):
    native_type, value = description["type"], description["value"]
    scalar_type = _SCALAR_TYPES[native_type]
    if native_type == "signed":
        return scalar_type(name, value, _SIGNED_MIN, _SIGNED_MAX)
    if native_type == "unsigned":
        return scalar_type(name, value, 0, _UNSIGNED_MAX)
    if native_type == "real":
        return scalar_type(name, value, -_REAL_MAX, _REAL_MAX)
    return scalar_type(name, value)


def _copy_graphic(value):
    # SceneObject.deepcopy() preserves fields that the Python copy protocol
    # can omit on objects such as Sphere.
    return None if value is None else value.deepcopy()


def parameters_from_runtime(metadata, existing=None):
    """Snapshot current native values, keeping existing categories and presentation metadata."""
    validate_parameters(metadata, existing)
    parameters = LsystemParameters()
    remaining = dict(metadata)
    if existing is not None:
        parameters.default_category_name = existing.default_category_name
        for category_name, category in existing.categories.items():
            refreshed = parameters.get_category(category_name)
            refreshed.info = copy.deepcopy(category.info)
            for name, scalar in category.scalars.items():
                description = remaining.pop(name)
                update = scalar_from_json_rep(scalar.todict())
                update.category = category_name
                update.value = description["value"]
                _validate_scalar(update, description["type"])
                refreshed.add_scalar(update)
            for name, (slot, _) in category.items.items():
                description = remaining.pop(name)
                value = _copy_graphic(description["value"])
                slot.validate(value)
                refreshed.add_item(slot, value)
    for name, description in remaining.items():
        kind = description["type"]
        if kind in _GRAPHIC_TYPES:
            set_graphic_parameter(parameters, parameters.default_category_name,
                                  name, kind, _copy_graphic(description["value"]))
        else:
            scalar = _default_scalar(name, description)
            scalar.category = parameters.default_category_name
            parameters.get_category().add_scalar(scalar)
    return parameters


def _unique_json_object(items):
    result = {}
    for key, value in items:
        if key in result:
            raise ValueError(f"Duplicate JSON key {key!r}")
        result[key] = value
    return result


def _finite_json_float(token):
    value = float(token)
    if not math.isfinite(value):
        raise ValueError(f"Non-finite JSON number {token!r}")
    return value


def _validate_document_contents(document):
    unknown = document.keys() - _DOCUMENT_FIELDS
    if unknown:
        raise ValueError(f"Unknown parameter document field {min(unknown)!r}")
    if document["version"] != str(default_lpyjson_version):
        raise ValueError(f"Unsupported L-Py JSON version {document['version']!r}")
    if document.get("materials") or document.get("options") or document.get("credits"):
        raise ValueError("A C++ parameter companion only supports named parameters in categories")
    categories, names = set(), set()
    for group in document.get("parameters", []):
        name = group["name"]
        if name in categories:
            raise ValueError(f"Duplicate parameter category {name!r}")
        categories.add(name)
        for scalar in group["scalars"]:
            name = scalar["name"]
            if name in names:
                raise ValueError(f"Duplicate parameter {name!r}")
            names.add(name)
            bounds = scalar.get("min"), scalar.get("max")
            if None not in bounds and not bounds[0] <= scalar["value"] <= bounds[1]:
                raise ValueError(f"Value of parameter {name!r} is outside its range")
        for item in group["items"]:
            name = item["name"]
            if name in names:
                raise ValueError(f"Duplicate parameter {name!r}")
            names.add(name)


def _load_json(stream):
    return json.load(stream, object_pairs_hook=_unique_json_object,
                     parse_float=_finite_json_float, parse_constant=_finite_json_float)


def read_graphic_object(filename, kind):
    """Read one PlantGL JSON object for a declared graphic kind."""
    path = Path(filename).absolute()
    try:
        with path.open(encoding="utf-8-sig") as stream:
            return _graphic_from_json(_load_json(stream), _GraphicSlot(path.stem, kind), path.parent)
    except (OSError, ValueError) as error:
        raise ValueError(f"{path}: {error}") from error


def read_parameters(filename):
    """Read the L-Py JSON companion, or return None for an absent file."""
    from jsonschema.exceptions import ValidationError

    path = sidecar_path(filename).absolute()
    try:
        try:
            stream = path.open(encoding="utf-8-sig")
        except FileNotFoundError:
            if path.is_symlink():
                raise
            return None
        with stream:
            document = _load_json(stream)
        LsystemParameters.validate_json_schema(document)
        _validate_document_contents(document)
        parameters = LsystemParameters()
        parameters.retrieve_from_json_dict(
            document, validate=False, item_decoder=lambda item: _decode_graphic_parameter(item, path.parent))
        parameter_overrides(parameters)
        return parameters
    except ValidationError as error:
        raise ValueError(f"{path}: {error.json_path}: {error.message}") from error
    except (OSError, ValueError) as error:
        raise ValueError(f"{path}: {error}") from error


def write_parameters(filename, parameters):
    """Write the companion in the L-Py JSON format via an atomic replacement."""
    from jsonschema.exceptions import ValidationError

    path = sidecar_path(filename)
    temporary = None
    try:
        parameter_overrides(parameters)
        document = parameters.generate_json_parameter_dict(validate=False)
        LsystemParameters.validate_json_schema(document)
        content = json.dumps(document, indent=4, ensure_ascii=False, allow_nan=False) + "\n"
        with NamedTemporaryFile(mode="w", encoding="utf-8", newline="\n", dir=path.parent,
                                prefix=path.name + ".", delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(content)
        if path.exists():
            temporary.chmod(stat.S_IMODE(path.stat().st_mode))
        os.replace(temporary, path)
        temporary = None
        return path
    except ValidationError as error:
        raise ValueError(f"{path}: {error.json_path}: {error.message}") from error
    except (OSError, ValueError) as error:
        raise ValueError(f"{path}: {error}") from error
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def load_cpp_model(filename, *, parameters=_DEFAULT_COMPANION):
    """Compile and load using the companion by default, or explicit parameters (None for defaults)."""
    from .. import CppCompilation

    path = Path(filename).absolute()
    use_companion = parameters is _DEFAULT_COMPANION
    if use_companion:
        parameters = read_parameters(path)
    compilation = CppCompilation(path.read_text(encoding="utf-8-sig"), str(path))
    compilation.compile()
    if parameters is None:
        return compilation.load()
    try:
        model = compilation.load(parameter_overrides(parameters))
        parameters_from_runtime(model.runtimeParameters(), parameters)
        return model
    except (RuntimeError, ValueError) as error:
        if use_companion:
            raise ValueError(f"{sidecar_path(path)}: {error}") from error
        raise

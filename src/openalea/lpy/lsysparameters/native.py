"""Scalar parameter companions for compiled L-Py models, without a Qt dependency."""

import copy
import json
import math
import os
from pathlib import Path
import stat
import sys
from tempfile import NamedTemporaryFile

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
    """Validate the scalar-only companion and return owning values for the engine."""
    if parameters is None:
        return {}
    if (parameters.color_list or parameters.execOptions or parameters.animation_timestep is not None
            or any(parameters.credits.values()) or any(cat.items for cat in parameters.categories.values())):
        raise ValueError("A C++ parameter companion can only contain scalar categories")
    overrides = {}
    for scalar in parameters.get_scalars():
        if scalar.name in overrides:
            raise ValueError(f"Duplicate parameter {scalar.name!r}")
        _validate_scalar(scalar)
        overrides[scalar.name] = scalar.value
    return overrides


def validate_parameters(metadata, parameters):
    """Validate a companion against declarations reported by the model."""
    overrides = parameter_overrides(parameters)
    if parameters is not None:
        for scalar in parameters.get_scalars():
            if scalar.name not in metadata:
                raise ValueError(f"Unknown parameter {scalar.name!r}")
            native_type = metadata[scalar.name]["type"]
            if not isinstance(scalar, _SCALAR_TYPES[native_type]):
                raise ValueError(f"Parameter {scalar.name!r} requires a {native_type} value")
            _validate_scalar(scalar, native_type)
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
    for name, description in remaining.items():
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
    if (document.get("materials") or document.get("options") or document.get("credits")
            or any(group["items"] for group in document.get("parameters", []))):
        raise ValueError("A C++ parameter companion can only contain scalar categories")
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


def read_parameters(filename):
    """Read the scalar L-Py JSON companion, or return None for an absent file."""
    from jsonschema.exceptions import ValidationError

    path = sidecar_path(filename)
    try:
        try:
            stream = path.open(encoding="utf-8-sig")
        except FileNotFoundError:
            if path.is_symlink():
                raise
            return None
        with stream:
            document = json.load(stream, object_pairs_hook=_unique_json_object,
                                 parse_float=_finite_json_float, parse_constant=_finite_json_float)
        LsystemParameters.validate_json_schema(document)
        _validate_document_contents(document)
        parameters = LsystemParameters()
        parameters.retrieve_from_json_dict(document, validate=False)
        parameter_overrides(parameters)
        return parameters
    except ValidationError as error:
        raise ValueError(f"{path}: {error.json_path}: {error.message}") from error
    except (OSError, ValueError) as error:
        raise ValueError(f"{path}: {error}") from error


def write_parameters(filename, parameters):
    """Write the scalar companion in the L-Py JSON format via an atomic replacement."""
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

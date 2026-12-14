// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "codegen/source_generator.h"
#include "nativearguments.h"
#include "model_source.h"
#include <QLibrary>
#include <QTemporaryDir>

namespace lpy::cpp::detail {

using CompiledBody = int (*)(const CaptureView*, void*, Emit, Query, BindKeywords) noexcept;
using CompiledAxiom = int (*)(void*, Emit, BindKeywords) noexcept;
using CompiledConstraint = int (*)(const CaptureView*) noexcept;

class CompiledModel {
public:
    CompiledModel(const SourceModel& model, std::string_view sourceLabel);
    ~CompiledModel();

    CompiledBody body(std::size_t index)
    {
        return resolve<CompiledBody>(ruleSymbol(index));
    }

    using ExternalFactory = int (*)(void*, Emit, const char*, std::size_t, const ScalarView*, std::size_t) noexcept;
    ExternalFactory moduleFactory(std::size_t index) {
        return resolve<ExternalFactory>(detail::typedModuleSymbol(index) + "_external");
    }

    CompiledHook hook(const char* name) {
        const auto function = resolve<CompiledHook>(std::string("lpy_hook_") + name);
        return function(nullptr, 0, nullptr) ? function : nullptr;
    }

    CompiledAxiom axiom() { return resolve<CompiledAxiom>("lpy_axiom"); }

    ParameterValue fixedValue(std::size_t index, std::size_t line)
    {
        struct Result {
            std::optional<ParameterValue> value;
            std::exception_ptr error;
        } result;
        const auto receive = [](void* output, ScalarView scalar) noexcept {
            auto& target = *static_cast<Result*>(output);
            try {
                if (scalar.kind == ScalarKind::Object)
                    throw std::invalid_argument("Fixed .lcpp pattern values must be scalar");
                target.value = readScalar(scalar);
            }
            catch (...) { target.error = std::current_exception(); }
        };
        using ReadValue = int (*)(void*, EmitScalar) noexcept;
        const auto status = resolve<ReadValue>(fixedValueSymbol(index))(&result, receive);
        if (result.error) std::rethrow_exception(result.error);
        if (status != 0 || !result.value)
            throw std::runtime_error("line " + std::to_string(line) + ": invalid C++ fixed pattern value");
        return std::move(*result.value);
    }

    CompiledConstraint constraint(std::size_t index)
    {
        return resolve<CompiledConstraint>(constraintSymbol(index));
    }

    bool matches(CompiledConstraint predicate, const CaptureView& value, const std::string& location) const
    {
        const auto result = predicate(&value);
        if (result < 0) throw std::runtime_error(location + ": exception in C++ pattern constraint");
        return result != 0;
    }

    template<class Integer = int>
    Integer directiveInteger(const std::string& symbol, std::size_t line, std::string_view directive)
    {
        using ReadInteger = int (*)(Integer*) noexcept;
        Integer value;
        if (resolve<ReadInteger>(symbol)(&value) != 0)
            throw std::runtime_error("line " + std::to_string(line) + ": invalid C++ " + std::string(directive) + " value");
        return value;
    }

private:
    template<class Function>
    Function resolve(const std::string& symbol)
    {
        auto address = library_.resolve(symbol.c_str());
        if (!address) throw std::runtime_error(library_.errorString().toStdString());
        return reinterpret_cast<Function>(address);
    }

    QTemporaryDir directory_;
    QLibrary library_;
};

} // namespace lpy::cpp::detail

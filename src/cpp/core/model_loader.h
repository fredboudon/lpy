// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "parsing/lexical.h"
#include "parsing/model_language.h"
#include "parsing/syntax_tree.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace lpy::core {

class Lsystem;

// Result defaults to an owned core model. A language binding can register
// the same backends with a wrapper that preserves their concrete host types.
template<class Result = std::unique_ptr<Lsystem>>
class ModelLoaderRegistry {
public:
    using Loader = std::function<Result(std::string, const std::string&)>;

    void registerLoader(std::string language, Loader loader) {
        if (!syntax::isIdentifier(language) || !loader)
            throw std::invalid_argument("a model loader needs a language identifier and a loading function");
        if (!loaders_.try_emplace(language, std::move(loader)).second)
            throw std::invalid_argument("duplicate model loader for language '" + language + "'");
    }

    template<class Backend, class Wrap>
    void registerBackend(Wrap wrap) {
        registerLoader(std::string(Backend::modelLanguage),
            [wrap = std::move(wrap)](std::string source, const std::string& filename) {
                return wrap(Backend::loadModelSource(std::move(source), filename));
            });
    }

    template<class Backend>
    void registerBackend() {
        registerBackend<Backend>([](std::unique_ptr<Backend> model) -> Result { return model; });
    }

    Result load(const std::string& filename) const {
        std::string source;
        try {
            source = syntax::readSourceFile(filename);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(filename + ": " + error.what());
        }
        return loadSource(std::move(source), filename);
    }

    Result loadSource(std::string source, const std::string& filename) const {
        const auto label = filename.empty() ? std::string("<string>") : filename;
        const auto declaration = syntax::takeModelLanguage(source, filename);
        const auto extension = std::filesystem::u8path(filename).extension();
        const auto language = declaration ? declaration->name
                             : extension == ".lpy" ? "python"
                             : extension == ".lcpp" ? "cpp"
                             : "";
        if (language.empty())
            throw std::invalid_argument(label + ": cannot determine the model language; add %language: <backend>");

        const auto loader = loaders_.find(language);
        if (loader == loaders_.end()) {
            const auto location = declaration ? label + ": line " + std::to_string(declaration->line) : label;
            const auto status = language == "python" || language == "cpp" ? "unavailable" : "unknown";
            throw std::invalid_argument(location + ": " + status + " model backend '" + language + "'");
        }
        return loader->second(std::move(source), filename);
    }

private:
    std::unordered_map<std::string, Loader> loaders_;
};

} // namespace lpy::core

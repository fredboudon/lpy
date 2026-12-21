// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "parsing/lexical.h"
#include "parsing/model_language.h"
#include "parsing/syntax_tree.h"
#include <algorithm>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lpy::core {

class Lsystem;

// Result defaults to an owned core model. A language binding can register
// the same backends with a wrapper that preserves their concrete host types.
template<class Result = std::unique_ptr<Lsystem>>
class ModelLoaderRegistry {
public:
    using Loader = std::function<Result(std::string, const std::string&)>;

    using Extensions = std::vector<std::string>;

    void registerLoader(std::string language, Loader loader, Extensions extensions = {}) {
        if (!loader)
            throw std::invalid_argument("a model loader needs a language identifier and a loading function");
        add(std::move(language), std::move(loader), std::move(extensions));
    }

    // Reserve a known language even when the application cannot link its backend.
    void registerUnavailable(std::string language, Extensions extensions = {}) {
        add(std::move(language), {}, std::move(extensions));
    }

    template<class Backend, class Wrap>
    void registerBackend(Wrap wrap) {
        registerLoader(std::string(Backend::modelLanguage),
            [wrap = std::move(wrap)](std::string source, const std::string& filename) {
                return wrap(Backend::loadModelSource(std::move(source), filename));
            }, backendExtensions<Backend>(0));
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
        const auto backend = resolveBackend(source, filename, {});
        return backend->second.loader(std::move(source), filename);
    }

    // Resolve an editor buffer without invoking the loader or modifying the caller's source.
    // A fallback only applies when neither a declaration nor a registered suffix is present.
    std::string resolveLanguage(std::string source, const std::string& filename,
                                const std::string& fallback = {}) const {
        return resolveBackend(source, filename, fallback)->first;
    }

private:
    struct Entry {
        Loader loader;
        Extensions extensions;
    };
    std::unordered_map<std::string, Entry> loaders_;

    auto resolveBackend(std::string& source, const std::string& filename, const std::string& fallback) const {
        const auto label = filename.empty() ? std::string("<string>") : filename;
        const auto declaration = syntax::takeModelLanguage(source, filename);
        auto backend = declaration ? loaders_.find(declaration->name)
                                   : byExtension(std::filesystem::u8path(filename).extension());
        if (!declaration && backend == loaders_.end()) {
            if (fallback.empty())
                throw std::invalid_argument(label + ": cannot determine the model language; add %language: <backend>");
            backend = loaders_.find(fallback);
        }

        if (backend == loaders_.end() || !backend->second.loader) {
            const auto location = declaration ? label + ": line " + std::to_string(declaration->line) : label;
            if (backend == loaders_.end())
                throw std::invalid_argument(location + ": unknown model backend '" +
                                            (declaration ? declaration->name : fallback) + "'");
            throw std::invalid_argument(location + ": unavailable model backend '" + backend->first + "'");
        }
        return backend;
    }

    // Backends predating extension registration still support explicit headers.
    template<class Backend>
    static auto backendExtensions(int) -> decltype(Backend::modelExtensions, Extensions{}) {
        return Extensions(std::begin(Backend::modelExtensions), std::end(Backend::modelExtensions));
    }
    template<class Backend>
    static Extensions backendExtensions(...) { return {}; }

    auto byExtension(const std::filesystem::path& extension) const {
        return std::find_if(loaders_.begin(), loaders_.end(), [&](const auto& pair) {
            const auto& suffixes = pair.second.extensions;
            return std::any_of(suffixes.begin(), suffixes.end(), [&](const auto& suffix) {
                return std::filesystem::u8path(suffix) == extension;
            });
        });
    }

    // Validate the entire registration before publishing any of its suffixes.
    void add(std::string language, Loader loader, Extensions extensions) {
        if (!syntax::isIdentifier(language))
            throw std::invalid_argument("a model loader needs a language identifier and a loading function");
        if (loaders_.count(language))
            throw std::invalid_argument("duplicate model loader for language '" + language + "'");
        for (auto it = extensions.begin(); it != extensions.end(); ++it) {
            if (it->size() < 2 || it->front() != '.' || it->find_first_of("./\\", 1) != std::string::npos)
                throw std::invalid_argument("invalid model extension '" + *it + "'");
            if (std::find(extensions.begin(), it, *it) != it || byExtension(std::filesystem::u8path(*it)) != loaders_.end())
                throw std::invalid_argument("duplicate model extension '" + *it + "'");
        }
        loaders_.emplace(std::move(language), Entry{std::move(loader), std::move(extensions)});
    }
};

} // namespace lpy::core

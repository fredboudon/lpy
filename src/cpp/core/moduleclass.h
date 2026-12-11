// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <optional>

#include "lpy_config.h"
#include "tracker.h"
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lpy::core {

using ParameterNameDict = std::unordered_map<std::string, std::size_t>;

enum class ModuleKind {
    Symbol, LeftBracket, RightBracket, ExactRightBracket, Request,
    Cut, None, Star, Repetition, Alternative, IteratorCapture, ModuleCapture
};

class ModuleClass;
using ModuleClassPtr = std::shared_ptr<ModuleClass>;
using ModuleClassList = std::vector<ModuleClassPtr>;

#define PREDEFINED_MODULE_APPLY(MACRO) \
	MACRO(None) \
	MACRO(LeftBracket) \
	MACRO(RightBracket) \
	MACRO(ExactRightBracket) \
	MACRO(Cut) \
	MACRO(Star) \
	MACRO(RepExp) \
	MACRO(Or) \
	MACRO(QueryPosition) \
	MACRO(QueryHeading) \
	MACRO(QueryUp) \
	MACRO(QueryLeft) \
	MACRO(QueryRigth) \
	MACRO(QueryFrame) \
	MACRO(F) \
	MACRO(f) \
	MACRO(nF) \
	MACRO(X) \
	MACRO(StartGC) \
	MACRO(EndGC) \
	MACRO(StartPolygon) \
	MACRO(EndPolygon) \
	MACRO(PointPolygon) \
	MACRO(SetPosition) \
	MACRO(SetPositionRel) \
	MACRO(LineTo) \
	MACRO(LineOrientedTo) \
	MACRO(PinPoint) \
	MACRO(LineRel) \
	MACRO(LineOrientedRel) \
	MACRO(PinPointRel) \
    MACRO(SetHeading) \
    MACRO(EulerAngles) \
	MACRO(Left) \
	MACRO(Right) \
	MACRO(Up) \
	MACRO(Down) \
	MACRO(RollL) \
	MACRO(RollR) \
	MACRO(iRollL) \
	MACRO(iRollR) \
	MACRO(TurnAround) \
    MACRO(RollToVert) \
    MACRO(RollToHorizontal) \
    MACRO(Sphere) \
    MACRO(Box) \
    MACRO(Quad) \
	MACRO(Circle) \
	MACRO(Label) \
    MACRO(Frame) \
    MACRO(Arrow) \
	MACRO(IncWidth) \
	MACRO(DecWidth) \
	MACRO(SetWidth) \
	MACRO(IncColor) \
	MACRO(DecColor) \
    MACRO(SetColor) \
    MACRO(InterpolateColors) \
	MACRO(DivScale) \
	MACRO(MultScale) \
	MACRO(SetScale) \
	MACRO(Surface) \
	MACRO(CpfgSurface) \
	MACRO(PglShape) \
	MACRO(Elasticity) \
	MACRO(ElasticityPerLengthUnit) \
	MACRO(Tropism) \
	MACRO(SetContour) \
	MACRO(SectionResolution) \
	MACRO(SetGuide) \
	MACRO(EndGuide) \
	MACRO(Sweep) \
	MACRO(PositionOnGuide) \
	MACRO(TextureScale) \
	MACRO(TextureUScale) \
	MACRO(TextureVScale) \
	MACRO(TextureTranslation) \
	MACRO(TextureRotation) \
    MACRO(TextureTransformation) \
    MACRO(TextureBaseColor) \
    MACRO(InterpolateTextureBaseColors) \
	MACRO(GetIterator) \
	MACRO(GetModule) \
	MACRO(New) \
	MACRO(LeftReflection) \
	MACRO(UpReflection) \
	MACRO(HeadingReflection) \
	MACRO(StartScreenProjection) \
	MACRO(EndScreenProjection) \

class ModuleClassAttributes;
class ModuleClassTable;

class ModuleClass final : public std::enable_shared_from_this<ModuleClass> {
public:
    static constexpr std::size_t NOPOS = std::string::npos;
    static constexpr int DEFAULT_SCALE = std::numeric_limits<int>::max();

    enum eCategory {
        eNone, eStructure, eRotation, ePosition, eScale, ePrimitive, eWidth, eColor,
        eTropism, eRequest, eTexture, eStringManipulation, ePatternMatching, eUserDefined,
        eLastCategory = eUserDefined
    };

    ModuleClass(const ModuleClass&) = delete;
    ModuleClass& operator=(const ModuleClass&) = delete;
    ~ModuleClass() { DecTracker(ModuleClass) }

#define LPY_DECLARE_PREDEFINED(Name) static LPY_API ModuleClassPtr Name;
    PREDEFINED_MODULE_APPLY(LPY_DECLARE_PREDEFINED)
#undef LPY_DECLARE_PREDEFINED
    static LPY_API ModuleClassList& getPredefinedClasses();
    static std::size_t getMaxId();
    static std::string getCategoryName(eCategory category) {
        static const char* names[] = {"None", "Structure", "Rotation", "Position", "Scale",
            "Primitive", "Width", "Color", "Tropism", "Request", "Texture",
            "String Manipulation", "Pattern Matching", "User Defined"};
        return names[category];
    }

    std::string name;
    std::vector<std::string> aliases;

    std::size_t getId() const { return id_; }
    bool isActive() const { return active_; }
    bool isOnlyInPattern() const { return predefined_ && category_ == ePatternMatching; }
    ModuleKind kind() const { return kind_; }
    bool isLeftBracket() const { return kind_ == ModuleKind::LeftBracket; }
    bool isRightBracket() const { return kind_ == ModuleKind::RightBracket; }
    bool isExactRightBracket() const { return kind_ == ModuleKind::ExactRightBracket; }
    bool isBracket() const { return isLeftBracket() || isRightBracket() || isExactRightBracket(); }
    void activate(bool active = true) {
        active_ = active;
        if (!active) contextAttributes_.reset();
    }
    void desactivate() { activate(false); }
    bool isPredefined() const { return predefined_; }
    std::string getDocumentation() const { return documentation_; }
    eCategory getCategory() const { return category_; }

    void markPredefined(std::string documentation, eCategory category) {
        documentation_ = std::move(documentation);
        category_ = category;
        predefined_ = true;
    }

    int getScale() const;
    void setScale(int scale);
    ModuleClassAttributes& mutableAttributes();
    ModuleClassList getBases() const;
    void setBases(ModuleClassList bases);
    bool hasBaseClasses() const;
    bool issubclass(const ModuleClassPtr& other) const;
    std::vector<std::size_t> getAllBaseIds() const;

    const std::shared_ptr<ModuleClassAttributes>& contextAttributes() const { return contextAttributes_; }
    void setContextAttributes(std::shared_ptr<ModuleClassAttributes> attributes) {
        contextAttributes_ = std::move(attributes);
    }

    void setParameterNames(const std::vector<std::string>& names) {
        ParameterNameDict parameters;
        for (std::size_t index = 0; index < names.size(); ++index)
            parameters[names[index]] = index;
        parameters_ = std::move(parameters);
    }

    const ParameterNameDict& declaredParameterNames() const { return parameters_; }
    void swapParameterNames(ParameterNameDict& names) noexcept { parameters_.swap(names); }

    std::vector<std::string> getParameterNames() const {
        std::vector<std::string> names;
        const auto& parameters = getParameterNameDict();
        names.reserve(parameters.size());
        for (const auto& entry : parameters) names.push_back(entry.first);
        std::sort(names.begin(), names.end(), [&](const auto& a, const auto& b) {
            return parameters.at(a) < parameters.at(b);
        });
        return names;
    }

    const ParameterNameDict& getParameterNameDict() const;
    std::size_t getNamedParameterNb() const { return getParameterNameDict().size(); }
    std::size_t getParameterPosition(const std::string& name) const {
        const auto& parameters = getParameterNameDict();
        const auto found = parameters.find(name);
        return found == parameters.end() ? NOPOS : found->second;
    }
    bool hasParameter(const std::string& name) const { return getParameterPosition(name) != NOPOS; }

private:
    friend class ModuleClassTable;
    ModuleClass(std::string name, std::size_t id, ModuleKind kind, std::weak_ptr<int> registry)
        : name(std::move(name)), id_(id), kind_(kind), registry_(std::move(registry)) {
        IncTracker(ModuleClass)
    }
    const ModuleClassAttributes* attributes() const {
        return contextAttributes_ ? contextAttributes_.get() : nativeAttributes_.get();
    }

    std::size_t id_;
    ModuleKind kind_;
    std::weak_ptr<int> registry_;
    bool active_ = true;
    bool predefined_ = false;
    eCategory category_ = eUserDefined;
    std::string documentation_;
    ParameterNameDict parameters_;
    std::shared_ptr<ModuleClassAttributes> nativeAttributes_, contextAttributes_;
};

// Python attaches these attributes to its active context. A native class
// holds them directly. The inheritance order and parameter merge are common.
class ModuleClassAttributes {
public:
    virtual ~ModuleClassAttributes() = default;

    std::optional<ParameterNameDict> scopedParameterNames;
    int scale = ModuleClass::DEFAULT_SCALE;
    const ModuleClassList& bases() const { return bases_; }
    bool hasBaseClasses() const { return !bases_.empty(); }
    bool hasBase(const ModuleClass* type) const { return baseIds_.count(type) != 0; }
    std::vector<std::size_t> getAllBaseIds() const {
        std::vector<std::size_t> ids;
        ids.reserve(baseIds_.size());
        for (const auto& entry : baseIds_) ids.push_back(entry.second);
        return ids;
    }

    void setBases(ModuleClass& owner, ModuleClassList bases) {
        auto parameters = bases.empty() ? std::vector<std::string>{} : owner.getParameterNames();
        const bool mergeParameters = !bases.empty();
        setBases(owner, std::move(bases), parameters,
                 [](const ModuleClass&) -> const ModuleClassAttributes* { return nullptr; },
                 [](const ModuleClass& base) { return base.getParameterNames(); });
        if (mergeParameters) owner.setParameterNames(parameters);
    }

    // Loaders can resolve against staged declarations before publishing them.
    template<class AttributesOf, class ParametersOf>
    void setBases(const ModuleClass& owner, ModuleClassList bases, std::vector<std::string>& parameters,
                  AttributesOf attributesOf, ParametersOf parametersOf) {
        std::unordered_map<const ModuleClass*, std::size_t> ids;
        std::vector<const ModuleClass*> pending;
        for (auto it = bases.rbegin(); it != bases.rend(); ++it)
            pending.push_back(it->get());
        int inheritedScale = scale;
        while (!pending.empty()) {
            const auto* base = pending.back();
            pending.pop_back();
            if (!base) throw std::invalid_argument("Invalid base module");
            if (base == &owner) throw std::invalid_argument("Cyclic inheritance");
            if (!ids.emplace(base, base->getId()).second) continue;
            const auto* attributes = attributesOf(*base);
            if (inheritedScale == ModuleClass::DEFAULT_SCALE)
                inheritedScale = attributes ? attributes->scale : base->getScale();
            const auto inherited = attributes ? attributes->bases() : base->getBases();
            for (auto it = inherited.rbegin(); it != inherited.rend(); ++it)
                pending.push_back(it->get());
        }

        for (const auto& base : bases) {
            const auto inherited = parametersOf(*base);
            parameters.insert(parameters.end(), inherited.begin(), inherited.end());
        }
        scale = inheritedScale;
        bases_ = std::move(bases);
        baseIds_ = std::move(ids);
    }

private:
    ModuleClassList bases_;
    std::unordered_map<const ModuleClass*, std::size_t> baseIds_;
};

inline const ParameterNameDict& ModuleClass::getParameterNameDict() const {
    if (contextAttributes_ && contextAttributes_->scopedParameterNames)
        return *contextAttributes_->scopedParameterNames;
    return parameters_;
}

inline ModuleClassAttributes& ModuleClass::mutableAttributes()
{
    if (contextAttributes_) return *contextAttributes_;
    if (!nativeAttributes_) nativeAttributes_ = std::make_shared<ModuleClassAttributes>();
    return *nativeAttributes_;
}

inline int ModuleClass::getScale() const { return attributes() ? attributes()->scale : DEFAULT_SCALE; }
inline void ModuleClass::setScale(int scale) { mutableAttributes().scale = scale; }
inline ModuleClassList ModuleClass::getBases() const {
    return attributes() ? attributes()->bases() : ModuleClassList{};
}
inline void ModuleClass::setBases(ModuleClassList bases) {
    mutableAttributes().setBases(*this, std::move(bases));
}
inline bool ModuleClass::hasBaseClasses() const {
    return attributes() && attributes()->hasBaseClasses();
}
inline bool ModuleClass::issubclass(const ModuleClassPtr& other) const {
    return other.get() == this || (attributes() && attributes()->hasBase(other.get()));
}
inline std::vector<std::size_t> ModuleClass::getAllBaseIds() const {
    return attributes() ? attributes()->getAllBaseIds() : std::vector<std::size_t>{};
}

class ModuleClassTable final {
    friend class LsysContext;

public:
    using Warning = void (*)(const std::string&);

    ~ModuleClassTable() {
        lifetime_.reset();
        DecTracker(ModuleClassTable)
    }
    ModuleClassTable(const ModuleClassTable&) = delete;
    ModuleClassTable& operator=(const ModuleClassTable&) = delete;

    static LPY_API ModuleClassTable& get();

    bool mandatory_declaration = false;
    static void setMandatoryDeclaration(bool value) { get().mandatory_declaration = value; }
    void setWarningHandler(Warning handler) { warning_ = handler; }
    void retainDeclarations(bool retain) { retain_ = retain; }

    std::size_t size() const {
        const std::lock_guard lock(mutex_);
        std::size_t count = 0;
        for (const auto& entry : ids_) if (!entry.second.expired()) ++count;
        return count;
    }
    bool empty() const { return size() == 0; }

    ModuleClassPtr declare(const std::string& name) { return declare(name, kindForName(name)); }
    ModuleClassPtr declare(const std::string& name, ModuleKind kind) {
        const std::lock_guard lock(mutex_);
        if (auto existing = findRegistered(name)) {
            if (existing->isActive()) warn("Redeclaration of module '" + name + "'.");
            else activate(existing);
            return existing;
        }

        auto release = [this, lifetime = std::weak_ptr<int>(lifetime_)](ModuleClass* type) {
            if (!lifetime.expired()) forgetClass(*type);
            delete type;
        };
        ModuleClassPtr type(new ModuleClass(name, nextId_++, kind, lifetime_), release);
        declare(type.get());
        if (retain_) retained_.emplace(type->getId(), type);
        return type;
    }
    bool declare(ModuleClass* type);
    void activate(const ModuleClassPtr& type, bool active = true) {
        const std::lock_guard lock(mutex_);
        type->activate(active);
        if (active && !isDeclared(type.get())) declare(type.get());
    }

    ModuleClassPtr getClass(const std::string& name) {
        const std::lock_guard lock(mutex_);
        if (auto type = find(name)) return type;
        if (mandatory_declaration) throw std::invalid_argument("Undefined module '" + name + "'.");
        return declare(name);
    }
    ModuleClassPtr getClass(const std::string& name, ModuleKind kind) {
        const std::lock_guard lock(mutex_);
        if (auto type = findRegistered(name)) {
            if (type->kind() != kind) throw std::invalid_argument("Conflicting kind for module '" + name + "'.");
            if (type->isActive()) return type;
        }
        if (mandatory_declaration) throw std::invalid_argument("Undefined module '" + name + "'.");
        return declare(name, kind);
    }
    ModuleClassPtr getClass(std::size_t id) const {
        if (auto type = find(id)) return type;
        throw std::invalid_argument("Undefined module with id " + std::to_string(id) + ".");
    }
    ModuleClassPtr find(const std::string& name) const { return active(findRegistered(name)); }
    ModuleClassPtr find(std::size_t id) const {
        const std::lock_guard lock(mutex_);
        const auto found = ids_.find(id);
        return found == ids_.end() ? ModuleClassPtr{} : active(found->second.lock());
    }
    bool isDeclared(const ModuleClass* type) const {
        const std::lock_guard lock(mutex_);
        const auto found = ids_.find(type->getId());
        return found != ids_.end() && found->second.lock().get() == type;
    }

    ModuleClassPtr alias(const std::string& aliasName, const std::string& name) {
        const std::lock_guard lock(mutex_);
        auto type = findRegistered(name);
        if (!type) throw std::invalid_argument("Undefined module '" + name + "' for alias.");
        if (aliasName == name && type->isActive()) {
            warn("Redeclaration of alias '" + aliasName + "'.");
            return type;
        }
        alias(aliasName, type);
        return type;
    }
    void alias(const std::string& aliasName, const ModuleClassPtr& type) {
        const std::lock_guard lock(mutex_);
        if (!type || type->registry_.lock() != lifetime_)
            throw std::invalid_argument("Module class belongs to a different registry");
        if (!type->isActive()) throw std::invalid_argument("Inactive module '" + type->name + "' for alias.");
        if (!isDeclared(type.get())) throw std::invalid_argument("Undefined module '" + type->name + "' for alias.");
        if (const auto existing = findRegistered(aliasName))
            throw std::invalid_argument("Redeclaration of alias '" + aliasName + "' as '" + type->name +
                                        "' (previously '" + existing->name + "').");
        type->aliases.push_back(aliasName);
        setName(aliasName, type);
    }

    ModuleClassList getClasses(bool includeInactive = false) const {
        const std::lock_guard lock(mutex_);
        ModuleClassList classes;
        for (const auto& entry : ids_) {
            if (auto type = entry.second.lock(); type && (includeInactive || type->isActive()))
                classes.push_back(std::move(type));
        }
        return classes;
    }
    std::vector<std::string> getNames() const {
        const std::lock_guard lock(mutex_);
        std::vector<std::string> names;
        for (const auto& entry : names_)
            if (active(entry.second.lock())) names.push_back(entry.first);
        return names;
    }

    bool remove(const std::string& name) {
        const std::lock_guard lock(mutex_);
        const auto found = names_.find(name);
        if (found == names_.end()) return false;
        const auto type = active(found->second.lock());
        if (!type) return false;
        if (type->name == name) {
            if (type->aliases.empty()) {
                ids_.erase(type->getId());
                retained_.erase(type->getId());
            }
            else {
                type->name = type->aliases.front();
                type->aliases.erase(type->aliases.begin());
            }
        }
        else {
            const auto alias = std::find(type->aliases.begin(), type->aliases.end(), name);
            if (alias != type->aliases.end()) type->aliases.erase(alias);
        }
        names_.erase(found);
        return true;
    }

    bool remove(const ModuleClass* type) {
        const std::lock_guard lock(mutex_);
        if (!isDeclared(type)) return false;
        const auto id = type->getId();
        for (auto it = names_.begin(); it != names_.end();) {
            if (it->second.lock().get() == type) it = names_.erase(it);
            else ++it;
        }
        ids_.erase(id);
        retained_.erase(id);
        return true;
    }

    template<class Iterator>
    ModuleClassPtr findPrefix(Iterator begin, Iterator end, std::size_t& length) const {
        const std::lock_guard lock(mutex_);
        length = 0;
        for (auto size = std::min(maxNameLength_, static_cast<std::size_t>(std::distance(begin, end)));
             size > 0; --size) {
            if (auto type = find(std::string(begin, begin + size))) {
                length = size;
                return type;
            }
        }
        return {};
    }

    void clear() {
        const std::lock_guard lock(mutex_);
        names_.clear();
        ids_.clear();
        retained_.clear();
        maxNameLength_ = 0;
    }
    std::size_t maxId() const {
        const std::lock_guard lock(mutex_);
        return nextId_;
    }

private:
    ModuleClassTable() { IncTracker(ModuleClassTable) }

    void forgetClass(const ModuleClass& type) {
        const std::lock_guard lock(mutex_);
        const auto forgetName = [&](const std::string& name) {
            const auto found = names_.find(name);
            if (found != names_.end() && found->second.expired()) names_.erase(found);
        };
        forgetName(type.name);
        for (const auto& alias : type.aliases) forgetName(alias);
        const auto found = ids_.find(type.getId());
        if (found != ids_.end() && found->second.expired()) ids_.erase(found);
        if (type.getId() + 1 == nextId_) --nextId_;
    }

    static ModuleKind kindForName(const std::string& name) {
        if (name.empty()) return ModuleKind::None;
        if (name == "[") return ModuleKind::LeftBracket;
        if (name == "]") return ModuleKind::RightBracket;
        if (name == "=]") return ModuleKind::ExactRightBracket;
        if (name == "%") return ModuleKind::Cut;
        if (name == "*") return ModuleKind::Star;
        if (name == "x") return ModuleKind::Repetition;
        if (name == "or") return ModuleKind::Alternative;
        if (name == "?I") return ModuleKind::IteratorCapture;
        if (name == "$") return ModuleKind::ModuleCapture;
        if (name.front() == '?') return ModuleKind::Request;
        return ModuleKind::Symbol;
    }
    static ModuleClassPtr active(ModuleClassPtr type) {
        return type && type->isActive() ? type : ModuleClassPtr{};
    }
    ModuleClassPtr findRegistered(const std::string& name) const {
        const std::lock_guard lock(mutex_);
        const auto found = names_.find(name);
        return found == names_.end() ? ModuleClassPtr{} : found->second.lock();
    }
    void warn(const std::string& message) const { if (warning_) warning_(message); }
    void setName(const std::string& name, const ModuleClassPtr& type) {
        names_[name] = type;
        maxNameLength_ = std::max(maxNameLength_, name.size());
    }

    mutable std::recursive_mutex mutex_;
    std::unordered_map<std::string, std::weak_ptr<ModuleClass>> names_;
    std::unordered_map<std::size_t, std::weak_ptr<ModuleClass>> ids_;
    std::unordered_map<std::size_t, ModuleClassPtr> retained_;
    std::size_t maxNameLength_ = 0;
    std::size_t nextId_ = 0;
    Warning warning_ = nullptr;
    bool retain_ = true;
    std::shared_ptr<int> lifetime_ = std::make_shared<int>(0);
};

inline bool ModuleClassTable::declare(ModuleClass* type)
{
    const std::lock_guard lock(mutex_);
    if (!type || type->registry_.lock() != lifetime_)
        throw std::invalid_argument("Module class belongs to a different registry");
    if (isDeclared(type)) {
        warn("Redeclaration of predefined module '" + type->name + "'.");
        return false;
    }
    const auto owner = type->shared_from_this();
    ids_[type->getId()] = owner;
    setName(type->name, owner);
    for (const auto& alias : type->aliases) setName(alias, owner);
    return true;
}

inline std::size_t ModuleClass::getMaxId() { return ModuleClassTable::get().maxId(); }

} // namespace core

// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/axialtree.h"
#include "core/axialtree_manip.h"
#include "core/parameterrecord.h"
#include "cpp/patternmodule.h"

#include <cassert>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <variant>

namespace {

using namespace lpy;
using core::AxialTree;
using core::ParamModule;

void checkTreeOperations()
{
    const AxialTree empty;
    assert(empty.getRange<AxialTree>(0, 0).empty());
    assert(empty.replaceMatches(empty, [](auto, auto&) { return true; }).empty());

    auto a = cpp::ParamModule("A");
    a.append(2.0);
    const ParamModule open("["), close("]"), b("B"), c("C");
    const AxialTree branch{open, a, open, b, close, close};
    assert(core::endBracket(branch.cbegin(), branch.cend(), false) == branch.cend() - 1);
    assert(core::beginBracket(branch.cend() - 1, branch.cbegin(), branch.cend(), false) == branch.cbegin());
    const auto [first, stop] = branch.iterators(1, -1);
    const AxialTree sliced(first, stop);
    assert((sliced == AxialTree{a, open, b, close}));

    AxialTree combined = branch;
    combined.appendInDirection(a, core::eForward);
    combined.appendInDirection(c, core::eBackward);
    combined.appendInDirection(sliced, core::eBackward);
    assert((combined == AxialTree{a, open, b, close, c, open, a, open, b, close, close, a}));
    combined = branch;
    combined.appendInDirection(branch, core::eForward);
    assert(combined.size() == 2 * branch.size());
    assert(combined.getRange<AxialTree>(branch.size(), combined.size()) == branch);

    const auto replaced = branch.replaceMatches(AxialTree{c, a}, [&](auto pos, auto& next) {
        if (*pos != a) return false;
        next = pos + 1;
        return true;
    });
    assert((replaced == AxialTree{open, c, a, open, b, close, close}));
    assert(branch[1] == a);
}

void checkTreeOwnership()
{
    using Token = std::shared_ptr<std::string>;
    using Module = core::ParamModuleWithArguments<Token>;
    std::weak_ptr<std::string> lifetime;
    std::shared_ptr<ParamModule> borrowed;
    {
        auto token = std::make_shared<std::string>("leaf");
        lifetime = token;
        Module module("Owned");
        module.append(token);
        AxialTree tree{module};
        auto copy = tree;
        borrowed = tree.borrowModule(0);
        const auto snapshot = tree;
        borrowed->editArguments<Module::ParameterList>().at(0) = std::make_shared<std::string>("other");
        assert(tree != copy && copy == snapshot);
        AxialTree moved = std::move(copy);
        assert(moved == snapshot);
        tree.clear();
        assert(*borrowed->readArguments<Module::ParameterList>().front() == "other");
        std::string converted = "untouched";
        assert(!moved[0].convertArgument(0, converted) && converted == "untouched");
        try {
            moved[0].readArguments<cpp::NativeArguments>();
            assert(false);
        } catch (const std::bad_cast&) {}
        borrowed = moved.borrowModule(0);
    }
    assert(!lifetime.expired());
    borrowed.reset();
    assert(lifetime.expired());
}

void checkAdoptedRecord()
{
    struct Record {
        std::weak_ptr<int> library;
        int* destructions;
        std::string text;
        ~Record() {
            assert(!library.expired());
            ++*destructions;
        }
    };
    struct Descriptor {
        void (*destroy)(void*) = [](void* value) { delete static_cast<Record*>(value); };
        std::shared_ptr<void> clone(const void* value) const {
            return std::make_shared<Record>(*static_cast<const Record*>(value));
        }
    } descriptor;
    int destructions = 0;
    auto library = std::make_shared<int>();
    const std::weak_ptr<int> pin = library;
    using ParameterRecord = core::ParameterRecord<Descriptor>;
    auto record = ParameterRecord::adopt(descriptor, new Record{pin, &destructions, "original"}, library);
    library.reset();
    auto copy = record;
    auto field = std::shared_ptr<const std::string>(record.owner(), &static_cast<const Record*>(record.data())->text);
    static_cast<Record*>(copy.writable())->text = "copy";
    assert(*field == "original");
    record = {};
    assert(destructions == 0);
    copy = {};
    assert(destructions == 1 && !pin.expired());
    field.reset();
    assert(destructions == 2 && pin.expired());
}

} // namespace

int main()
{
    checkTreeOperations();
    checkTreeOwnership();
    checkAdoptedRecord();

    struct Record { double length; std::string label; };
    struct Descriptor {
        std::shared_ptr<void> clone(const void* value) const {
            return std::make_shared<Record>(*static_cast<const Record*>(value));
        }
    } descriptor;
    auto library = std::make_shared<int>(0);
    std::weak_ptr<int> lifetime = library;
    lpy::core::ParameterRecord<Descriptor> record(descriptor,
        std::make_shared<Record>(Record{2, "leaf"}), library);
    library.reset();
    auto other = record;
    auto field = std::shared_ptr<const std::string>(record.owner(),
        &static_cast<const Record*>(record.data())->label);
    static_cast<Record*>(other.writable())->label = "stem";
    assert(*field == "leaf" && other.data() != record.data());
    record = {};
    other = {};
    assert(!lifetime.expired());
    field.reset();
    assert(lifetime.expired());

    using LPY(core::ModuleKind);
    using LPY(cpp::Module);
    using LPY(cpp::ParamModule);
    static_assert(std::is_same_v<Module, LPY(core::Module)>);
    static_assert(std::is_base_of_v<LPY(core::ParamModule), ParamModule>);

    using Tree = LPY(core::AxialTree);
    static_assert(std::is_same_v<Tree::value_type, LPY(core::ParamModule)>);
    static_assert(!std::is_base_of_v<Tree, LPY(cpp::PatternString)>);

    const Module open("[", ModuleKind::LeftBracket);
    const Module close("=]", ModuleKind::ExactRightBracket);
    assert(open.isBracket() && open.isLeftBracket());
    assert(close.isBracket() && close.isExactRightBracket() && !close.isRightBracket());
    assert(Module("?Position").isRequest());
    assert(Module("None", ModuleKind::None).isNull());

    ParamModule original("A");
    original.append(2.0);
    auto copy = original;
    assert(copy == original && &copy.getParameterList() == &original.getParameterList());
    copy.prepend(1.0);
    copy.getAt(1) = 3.0;
    assert(copy.sameName(original) && copy != original);
    assert(original.size() == 1 && std::get<double>(original.getParameterList().front()) == 2.0);
    assert(copy.size() == 2 && std::get<double>(copy.getParameterList().front()) == 1.0);
    copy.delAt(0);
    copy.setAt(0, 2.0);
    assert(copy == original);

    LPY(core::ParamModule) shared = original;
    assert(shared == original);
    shared.delAt(0);
    assert(shared.empty() && original.size() == 1);

    using Argument = std::variant<std::int64_t, double, std::string>;
    using MixedModule = LPY(cpp::BasicParamModule)<Argument>;
    constexpr std::int64_t largeInteger = 9007199254740993;
    MixedModule mixed("Segment");
    mixed.append(largeInteger);
    mixed.append(1.5);
    mixed.append(std::string("stem"));
    auto mixedCopy = mixed;
    assert(mixedCopy == mixed);
    mixedCopy.setAt(2, std::string("leaf"));
    assert(mixedCopy != mixed);
    assert(std::get<std::int64_t>(mixed.getParameterList()[0]) == largeInteger);
    assert(std::get<double>(mixed.getParameterList()[1]) == 1.5);
    assert(std::get<std::string>(mixed.getParameterList()[2]) == "stem");
    assert(std::get<std::string>(mixedCopy.getParameterList()[2]) == "leaf");

    original.getClass()->setParameterNames({"length", "weight"});
    assert(original.getParameterPosition("length") == 0);
    try {
        original.getParameter("weight");
        assert(false);
    } catch (const std::out_of_range&) {}

    original.append(4.0);
    original.prepend(99.0);
    assert(original.hasParameter("weight"));
    assert(original.getParameterPosition("length") == 1);
    assert(original.getParameterPosition("unknown") == LPY(core::ModuleClass)::NOPOS);
    original.setParameter("weight", 5.0);
    assert(std::get<double>(original.getParameter("weight")) == 5.0);
    std::size_t visited = 0;
    original.forEachNamedParameter([&](const std::string& name, const ParamModule::ParameterType& value) {
        assert(name == "weight" && std::get<double>(value) == 5.0);
        ++visited;
    }, 1);
    assert(visited == 1);
}

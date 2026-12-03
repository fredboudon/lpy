// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../global.h"
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <vector>

LPY_BEGIN_NAMESPACE
namespace core {

template<class Rule>
class Debugger {
public:
    using String = typename Rule::String;
    using Iterator = typename Rule::Iterator;
    using Arguments = typename Rule::Arguments;

    virtual ~Debugger() = default;
    virtual void begin(const String&, eDirection) {}
    virtual void end(const String&) {}
    virtual void total_match(Iterator, Iterator, const String&, std::size_t, const Rule*, Arguments) {}
    virtual void partial_match(Iterator, Iterator, const String&, const Rule*, Arguments) {}
    virtual bool error_match(Iterator, Iterator, const String&, const Rule*, Arguments) { return false; }
    virtual void identity(Iterator, const String&) {}

    bool alwaysStop = true;

    virtual bool shouldStop(Iterator first, Iterator last, const Rule* rule) const {
        return alwaysStop || codeHasBreakPointAt(rule) || lstringHasBreakPointAt(first, last);
    }
    virtual bool shouldStop(Iterator position) const {
        return alwaysStop || (source_ && hasLstringBreakPointAt(sourcePosition(position)));
    }

    void insertCodeBreakPointAt(std::uint32_t line) { lines_.push_back(line); }
    bool removeCodeBreakPointAt(std::uint32_t line) { return erase(lines_, line); }
    bool hasCodeBreakPointAt(std::uint32_t line) const {
        return std::find(lines_.begin(), lines_.end(), line) != lines_.end();
    }
    void insertLstringBreakPointAt(std::size_t position) { positions_.push_back(position); }
    bool removeLstringBreakPointAt(std::size_t position) { return erase(positions_, position); }
    bool hasLstringBreakPointAt(std::size_t position) const {
        return std::find(positions_.begin(), positions_.end(), position) != positions_.end();
    }
    void clearCodeBreakPoints() { lines_.clear(); }
    void clearLstringBreakPoints() { positions_.clear(); }
    void clearBreakPoints() { clearCodeBreakPoints(); clearLstringBreakPoints(); }

    class StepScope {
    public:
        StepScope(Debugger& debugger, const String& source) : debugger_(debugger), previous_(debugger.source_) {
            debugger_.source_ = &source;
        }
        StepScope(const StepScope&) = delete;
        StepScope& operator=(const StepScope&) = delete;
        ~StepScope() { debugger_.source_ = previous_; }
    private:
        Debugger& debugger_;
        const String* previous_;
    };

protected:
    virtual bool codeHasBreakPointAt(const Rule*) const { return false; }
    bool lineBreaksIn(std::int64_t first, std::uint32_t length) const {
        return std::any_of(lines_.begin(), lines_.end(), [&](std::int64_t line) {
            return line >= first && line - first < length;
        });
    }
    std::size_t sourcePosition(Iterator position) const {
        if (!source_) throw std::logic_error("No active derivation step");
        return std::distance(source_->begin(), position);
    }
    bool lstringHasBreakPointAt(Iterator first, Iterator last) const {
        if (!source_ || positions_.empty()) return false;
        const auto begin = sourcePosition(first);
        const auto end = sourcePosition(last);
        return std::any_of(positions_.begin(), positions_.end(), [&](auto position) {
            return begin <= position && position < end;
        });
    }

private:
    template<class Value>
    static bool erase(std::vector<Value>& values, Value value) {
        const auto found = std::find(values.begin(), values.end(), value);
        if (found == values.end()) return false;
        values.erase(found);
        return true;
    }

    const String* source_ = nullptr;
    std::vector<std::uint32_t> lines_;
    std::vector<std::size_t> positions_;
};

} // namespace core
LPY_END_NAMESPACE

// SPDX-License-Identifier: GPL-2.0-or-later
// Included in the engine and in generated .lcpp translation units.
// Own a dynamically typed field; ScalarView only borrows it during a call.
LPY_DYNAMIC_SCALAR(
    class DynamicScalar {
    public:
        DynamicScalar() : DynamicScalar(0.0) {}
        template<class T, class Value = std::decay_t<T>,
                 std::enable_if_t<!std::is_same_v<Value, DynamicScalar>, int> = 0>
        explicit DynamicScalar(T&& value)
            : value_(std::forward<T>(value)), read_([](const std::any& storage) noexcept {
                return scalarViewOf(std::any_cast<const Value&>(storage));
            }) {}

        template<class T> const T& get() const { return std::any_cast<const T&>(value_); }
        ScalarView view() const noexcept { return read_(value_); }
        static DynamicScalar fromView(ScalarView view) {
            switch (view.kind) {
            case ScalarKind::Boolean: return DynamicScalar(view.boolean);
            case ScalarKind::Signed: return DynamicScalar(view.signedInteger);
            case ScalarKind::Unsigned: return DynamicScalar(view.unsignedInteger);
            case ScalarKind::Real: return DynamicScalar(view.real);
            case ScalarKind::Text: return DynamicScalar(std::string(view.text, view.textSize));
            case ScalarKind::Object:
                if (view.object) return DynamicScalar(ObjectValue::share(*view.object));
                break;
            }
            throw std::invalid_argument("Invalid LPy scalar kind");
        }

    private:
        std::any value_;
        ScalarView (*read_)(const std::any&) noexcept;
    };
)

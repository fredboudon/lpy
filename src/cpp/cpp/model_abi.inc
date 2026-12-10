// SPDX-License-Identifier: GPL-2.0-or-later
// Included as C++ declarations in LPy and as source text in the generated model.
LPY_MODEL_ABI(
    enum class ScalarKind : std::uint8_t { Boolean, Signed, Unsigned, Real, Text, Object };

    struct ScalarView {
        ScalarKind kind = ScalarKind::Real;
        union {
            bool boolean;
            std::int64_t signedInteger;
            std::uint64_t unsignedInteger;
            double real = 0;
            const char* text;
            const ObjectView* object;
        };
        std::size_t textSize = 0;
    };

    struct FieldView {
        ScalarView scalar;
        const void* address = nullptr;
        const void* type = nullptr;
        const CoordinateAccess* coordinates = nullptr;
    };
    struct RecordOps {
        std::size_t count;
        FieldView (*field)(const void*, std::size_t);
        void* (*copy)(const void*);
        void (*destroy)(void*) noexcept;
        void (*write)(void*, std::size_t, ScalarView);
        std::shared_ptr<void> clone(const void* value) const {
            return std::shared_ptr<void>(copy(value), destroy);
        }
    };
    struct RecordView {
        const RecordOps* ops;
        const ObjectView* owner;
        void* transfer = nullptr;
    };

    using Emit = void (*)(void*, const char*, std::size_t, const ScalarView*, std::size_t, const void*, const RecordView*) noexcept;
    using EmitScalar = void (*)(void*, ScalarView) noexcept;

    enum class CaptureKind : std::uint8_t { Missing, Scalar, List, Keywords, Module, Iterator };

    struct CaptureView {
        CaptureKind kind = CaptureKind::Missing;
        ScalarView scalar;
        const CaptureView* items = nullptr;
        std::size_t count = 0;
        const char* text = nullptr;
        std::size_t textSize = 0;
        const char* key = nullptr;
        std::size_t keySize = 0;
        const void* payload = nullptr;
        const void* (*copyPayload)(const void*) noexcept = nullptr;
        void (*deletePayload)(const void*) noexcept = nullptr;
        void (*argumentAt)(const void*, std::size_t, void*, void (*)(void*, ScalarView)) = nullptr;
        std::size_t position = 0;
        bool (*readIterator)(const void*, std::size_t, CaptureView*) noexcept = nullptr;
    };

    using Capture = bool (*)(void*, const char*, std::size_t, const CaptureView*) noexcept;
    using Query = int (*)(void*, bool, std::size_t, void*, Capture) noexcept;

    struct KeywordName {
        const char* text;
        std::size_t size;
    };

    using BindKeywords = bool (*)(void*, const char*, std::size_t, std::size_t,
                                  const KeywordName*, std::size_t, std::size_t*) noexcept;

    using ScalarValue = std::variant<bool, std::int64_t, std::uint64_t, double, std::string, ObjectValue>;

    inline ScalarView viewScalar(const ScalarValue& value) noexcept {
        return std::visit([](const auto& scalar) {
            ScalarView view;
            using Type = std::decay_t<decltype(scalar)>;
            if constexpr (std::is_same_v<Type, bool>) {
                view.kind = ScalarKind::Boolean;
                view.boolean = scalar;
            } else if constexpr (std::is_same_v<Type, std::int64_t>) {
                view.kind = ScalarKind::Signed;
                view.signedInteger = scalar;
            } else if constexpr (std::is_same_v<Type, std::uint64_t>) {
                view.kind = ScalarKind::Unsigned;
                view.unsignedInteger = scalar;
            } else if constexpr (std::is_same_v<Type, double>) {
                view.real = scalar;
            } else if constexpr (std::is_same_v<Type, std::string>) {
                view.kind = ScalarKind::Text;
                view.text = scalar.data();
                view.textSize = scalar.size();
            } else {
                view.kind = ScalarKind::Object;
                view.object = scalar.view();
            }
            return view;
        }, value);
    }

    inline ScalarValue readScalar(ScalarView view) {
        switch (view.kind) {
        case ScalarKind::Boolean: return view.boolean;
        case ScalarKind::Signed: return view.signedInteger;
        case ScalarKind::Unsigned: return view.unsignedInteger;
        case ScalarKind::Real: return view.real;
        case ScalarKind::Text: return std::string(view.text, view.textSize);
        case ScalarKind::Object:
            if (view.object) return ObjectValue::share(*view.object);
            break;
        }
        throw std::invalid_argument("Invalid LPy scalar kind");
    }
)

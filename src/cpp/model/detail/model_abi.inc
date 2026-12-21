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

    struct RuntimeParameterView {
        const char* name;
        ScalarView defaultValue;
        ScalarView value;
        bool validDefault;
        GraphicKind graphicKind = GraphicKind::None;
    };

    struct RuntimeParameterUpdate {
        const void* slot;
        ScalarView value;
    };

    enum class RuntimeParameterStatus : std::uint8_t { Success, InvalidValue, Failed };

    using ReadRuntimeParameter = const void* (*)(const void*, RuntimeParameterView*) noexcept;
    using WriteRuntimeParameters = RuntimeParameterStatus (*)(const RuntimeParameterUpdate*, std::size_t,
                                                                std::size_t*) noexcept;

    struct FieldView {
        ScalarView scalar;
        const void* address = nullptr;
        const void* type = nullptr;
        const CoordinateAccess* coordinates = nullptr;
    };
    constexpr std::size_t inlineRecordBytes = 2 * sizeof(std::uint64_t);
    struct RecordOps {
        std::size_t count;
        const char* const* names;
        void (*copyInline)(void*, const void*) noexcept;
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
        const void* inlineSource = nullptr;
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

    struct HookTreeAccess {
        std::size_t (*size)(void*) noexcept;
        bool (*read)(void*, std::size_t, CaptureView*) noexcept;
        bool (*erase)(void*, std::size_t) noexcept;
        bool (*write)(void*, std::size_t, bool, const char*, std::size_t, const ScalarView*,
                      std::size_t, const void*, const RecordView*) noexcept;
    };

    struct HookSceneAccess {
        void* (*get)(void*) noexcept;
        void* (*create)(void*, bool render) noexcept;
        bool (*replace)(void*, const void*) noexcept;
        void (*clear)(void*) noexcept;
        bool (*erase)(void*, std::size_t) noexcept;
        bool (*append)(void*, const void*, std::size_t) noexcept;
        std::size_t (*size)(const void*) noexcept;
        bool (*shapeId)(const void*, std::size_t, std::uint32_t*) noexcept;
    };

    struct HookAccess {
        HookTreeAccess tree;
        HookSceneAccess scene;
        void (*setGroup)(void*, std::size_t) noexcept;
        void (*setForward)(void*, bool) noexcept;
        void (*stop)(void*) noexcept;
        void (*frameDisplay)(void*, bool) noexcept;
        void (*requestSelection)(void*, const char*, std::size_t) noexcept;
        Emit emitCommands;
    };

    using CompiledHook = int (*)(void*, std::size_t, const HookAccess*) noexcept;

    using Capture = bool (*)(void*, const char*, std::size_t, const CaptureView*) noexcept;
    using Query = int (*)(void*, bool, std::size_t, void*, Capture) noexcept;

    struct KeywordName {
        const char* text;
        std::size_t size;
    };

    using BindKeywords = bool (*)(void*, const char*, std::size_t, std::size_t,
                                  const KeywordName*, std::size_t, std::size_t*) noexcept;

    template<class T>
    ScalarView scalarViewOf(const T& scalar) noexcept {
        ScalarView view;
        using Type = std::decay_t<decltype(scalar)>;
        if constexpr (std::is_same_v<Type, bool>) {
            view.kind = ScalarKind::Boolean;
            view.boolean = scalar;
        } else if constexpr (std::is_integral_v<Type> && std::is_signed_v<Type>) {
            view.kind = ScalarKind::Signed;
            view.signedInteger = scalar;
        } else if constexpr (std::is_integral_v<Type>) {
            view.kind = ScalarKind::Unsigned;
            view.unsignedInteger = scalar;
        } else if constexpr (std::is_floating_point_v<Type>) {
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
    }
)

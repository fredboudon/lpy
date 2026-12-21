// SPDX-License-Identifier: GPL-2.0-or-later
// Only the view and its lifetime callbacks cross the model ABI.
LPY_MODEL_OBJECT(
    using TurtleVector = std::array<double, 3>;

    struct CoordinateAccess {
        std::size_t dimension;
        void (*read)(const void*, double*);
        void (*write)(void*, const double*);
        void* (*copy)(const void*);
        void (*destroy)(void*) noexcept;
    };

    struct GraphicAccess {
        GraphicKind kind;
        bool (*sample)(const void*, double, double*) noexcept;
    };

    struct ObjectView {
        const void* value;
        const void* type;
        void (*retain)(const ObjectView*) noexcept;
        void (*release)(const ObjectView*) noexcept;
        bool modelBound;
        const CoordinateAccess* coordinates;
        const GraphicAccess* graphic;

        // A coordinate object with no model type is the built-in query vector.
        bool isTurtleVector() const noexcept { return !type && coordinates && coordinates->dimension == 3; }
    };

    class ObjectValue {
        template<class Owner>
        struct Storage : ObjectView {
            Storage(const void* value, const void* type, Owner owner, bool modelBound,
                    const CoordinateAccess* coordinates, const GraphicAccess* graphic)
                : ObjectView{value, type, retainStorage, releaseStorage, modelBound, coordinates, graphic}, owner(std::move(owner)) {}

            static void retainStorage(const ObjectView* view) noexcept {
                static_cast<const Storage*>(view)->references.fetch_add(1, std::memory_order_relaxed);
            }
            static void releaseStorage(const ObjectView* view) noexcept {
                const auto* storage = static_cast<const Storage*>(view);
                if (storage->references.fetch_sub(1, std::memory_order_acq_rel) == 1) delete storage;
            }
            mutable std::atomic_size_t references{1};
            Owner owner;
        };

    public:
        template<class Owner>
        static ObjectValue make(const void* value, const void* type, Owner owner, bool modelBound = false,
                                const CoordinateAccess* coordinates = nullptr, const GraphicAccess* graphic = nullptr) {
            return ObjectValue(new Storage<Owner>(value, type, std::move(owner), modelBound, coordinates, graphic));
        }
        static ObjectValue share(const ObjectView& view) noexcept {
            view.retain(&view);
            return ObjectValue(&view);
        }
        ObjectValue(const ObjectValue& other) noexcept : view_(other.view_) { if (view_) view_->retain(view_); }
        ObjectValue(ObjectValue&& other) noexcept : view_(std::exchange(other.view_, nullptr)) {}
        ObjectValue& operator=(ObjectValue other) noexcept { std::swap(view_, other.view_); return *this; }
        ~ObjectValue() { if (view_) view_->release(view_); }

        const ObjectView* view() const noexcept { return view_; }
        bool operator==(const ObjectValue& other) const noexcept {
            if (view_ && other.view_ && view_->isTurtleVector() && other.view_->isTurtleVector())
                return *static_cast<const TurtleVector*>(view_->value) ==
                       *static_cast<const TurtleVector*>(other.view_->value);
            return view_ == other.view_ || (view_ && other.view_ && view_->type == other.view_->type &&
                                            view_->value == other.view_->value);
        }
        bool operator!=(const ObjectValue& other) const noexcept { return !(*this == other); }

    private:
        explicit ObjectValue(const ObjectView* view) noexcept : view_(view) {}
        const ObjectView* view_;
    };
)

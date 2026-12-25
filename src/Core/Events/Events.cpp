#include "Events.hpp"

#include <unordered_map>
#include <utility>

// ============================================================================
//  Globals shared with event.asm / winApi32.cpp (C linkage)
// ============================================================================

namespace {
    constexpr uint32_t kEventCapacity = 1024;

    // Static storage: the ring must be valid before the first WindowProc call
    // (CreateWindowExW already sends WM_SIZE), so it needs no heap allocation.
    Eventpointer GEventStorage[kEventCapacity];
    FEventRing GEventRing{GEventStorage, kEventCapacity, 0, 0};

    int32_t GDispatchDepth = 0;
    uint32_t GNextBindingId = 1;
}

extern "C" {
    KeyMapfinder EventBindings;     // event.asm: lea rdx, [EventBindings]
    FEventRing* Events = &GEventRing; // event.asm: mov rax, [rel Events]

    uint8_t windowshuldclose = 0;
    uint8_t minimalized = 0;
    uint8_t boundssize = 8;

    // event.asm still declares `extern PushInput`; kept so the object links.
    void PushInput(uint8_t, uint8_t) {}
}

// ============================================================================
//  Bindings (thunk objects registered into the delegates)
// ============================================================================

class FInputBinding {
public:
    uint32_t Id = 0;
    const void* Object = nullptr;
    bool bAlive = true;

    virtual ~FInputBinding() = default;
    virtual bool Attach() = 0;
    virtual void Detach() = 0;

    void Kill() {
        if (!bAlive) return;
        bAlive = false;
        Detach();
    }
};

namespace {
    /**
     * One callback registered in a TMulticastDelegate through AddDynamic(this).
     * The delegate is looked up on every attach/detach, so a removed table
     * entry never leaves a dangling pointer here.
     */
    template<typename TDelegate, typename... Args>
    class TDelegateBinding final : public FInputBinding {
    public:
        using FResolve = std::function<TDelegate*(bool bCreate)>;
        using FOnEmpty = std::function<void()>;

        TDelegateBinding(FResolve InResolve, FOnEmpty InOnEmpty,
                         std::function<void(Args...)> InFunc)
            : Resolve(std::move(InResolve)), OnEmpty(std::move(InOnEmpty)),
              Func(std::move(InFunc)) {}

        bool Attach() override {
            TDelegate* Delegate = Resolve(true);
            if (Delegate == nullptr) return false;
            Delegate->AddDynamic(this, &TDelegateBinding::Invoke);
            return true;
        }

        void Detach() override {
            TDelegate* Delegate = Resolve(false);
            if (Delegate == nullptr) return;
            Delegate->RemoveAll(this);
            if (!Delegate->IsBound() && OnEmpty) OnEmpty();
        }

        void Invoke(Args... Values) {
            if (bAlive && Func) Func(Values...);
        }

    private:
        FResolve Resolve;
        FOnEmpty OnEmpty;
        std::function<void(Args...)> Func;
    };

    using FKeyBinding    = TDelegateBinding<FUNC>;
    using FMouseBinding  = TDelegateBinding<FMouseFUNC, int32_t, int32_t>;
    using FWindowBinding = TDelegateBinding<FWindowFUNC, uint64_t>;
    using FAxisBinding   = TDelegateBinding<FAxisFUNC, float>;

    // Bindings removed while callbacks are running are destroyed only after
    // the dispatch finishes (a broadcast copy may still reference them).
    std::vector<std::unique_ptr<FInputBinding>>& Graveyard() {
        static std::vector<std::unique_ptr<FInputBinding>> Dead;
        return Dead;
    }

    void Retire(std::unique_ptr<FInputBinding> Binding) {
        if (!Binding) return;
        Binding->Kill();
        if (GDispatchDepth > 0) Graveyard().push_back(std::move(Binding));
    }

    void FlushGraveyard() {
        if (GDispatchDepth == 0) Graveyard().clear();
    }

    template<typename TDelegate>
    std::function<TDelegate*(bool)> TableResolver(TBindingTable<TDelegate>& Table, uint32_t Key) {
        return [&Table, Key](bool bCreate) {
            return bCreate ? Table.Add(Key) : Table.FindBinding(Key);
        };
    }

    template<typename TDelegate>
    std::function<void()> TableCleanup(TBindingTable<TDelegate>& Table, uint32_t Key) {
        return [&Table, Key] { Table.Remove(Key); };
    }

    /** Builds the same key that event.asm computes in k_Key (flags << 8 | vk). */
    uint32_t KeyboardKey(const FInputChord& Chord, EInputEvent Event) {
        uint8_t Flags = static_cast<uint8_t>(Event == IE_Pressed ? InputFlags::KEY : InputFlags::KEY_UP);
        if (Chord.bShift) Flags |= static_cast<uint8_t>(InputFlags::SHIFT);
        if (Chord.bCtrl)  Flags |= static_cast<uint8_t>(InputFlags::CONTROL);
        if (Chord.bAlt)   Flags |= static_cast<uint8_t>(InputFlags::ALT);

        // event.asm sets a modifier's own bit before a press is looked up and
        // clears it before a release is looked up.
        uint8_t Own = 0;
        switch (Chord.Key.Value) {
            case InputValue::SHIFT:   Own = static_cast<uint8_t>(InputFlags::SHIFT); break;
            case InputValue::CONTROL: Own = static_cast<uint8_t>(InputFlags::CONTROL); break;
            case InputValue::MENU:    Own = static_cast<uint8_t>(InputFlags::ALT); break;
            default: break;
        }
        if (Event == IE_Pressed) Flags |= Own;
        else Flags &= static_cast<uint8_t>(~Own);

        return (static_cast<uint32_t>(Flags) << 8) | Chord.Key.GetCode();
    }

    uint32_t MouseButtonKey(FKey Button, EInputEvent Event) {
        return KeyMapfinder::MouseKey(Event == IE_Pressed ? MouseDOWN : MouseUP, Button.GetCode());
    }

    /** Keyboard key or mouse button with a void() callback. */
    std::unique_ptr<FInputBinding> MakeKeyBinding(const FInputChord& Chord, EInputEvent Event,
                                                  std::function<void()> Func) {
        if (!Chord.Key.IsValid() || !Func) return nullptr;
        if (Chord.Key.IsMouseButton()) {
            const uint32_t Key = MouseButtonKey(Chord.Key, Event);
            return std::make_unique<FMouseBinding>(
                TableResolver(EventBindings.Mouse, Key), TableCleanup(EventBindings.Mouse, Key),
                [F = std::move(Func)](int32_t, int32_t) { F(); });
        }
        const uint32_t Key = KeyboardKey(Chord, Event);
        return std::make_unique<FKeyBinding>(
            TableResolver(EventBindings.Keyboard, Key), TableCleanup(EventBindings.Keyboard, Key),
            std::move(Func));
    }

    // ---- input state -------------------------------------------------------
    struct FInputState {
        bool Down[256];
        bool Pressed[256];
        bool Released[256];
        int32_t MouseX;
        int32_t MouseY;
    };
    FInputState GState{};

    void SetKeyState(uint32_t Code, bool bDown) {
        if (Code >= 256) return;
        if (bDown) {
            if (!GState.Down[Code]) GState.Pressed[Code] = true;  // ignore auto-repeat
            GState.Down[Code] = true;
        } else {
            if (GState.Down[Code]) GState.Released[Code] = true;
            GState.Down[Code] = false;
        }
    }

    void BeginInputFrame() {
        for (int i = 0; i < 256; ++i) {
            GState.Pressed[i] = false;
            GState.Released[i] = false;
        }
        // WM_KILLFOCUS is not queued by event.asm: release everything when
        // this thread has no active window, so keys never get stuck.
        if (GetActiveWindow() == nullptr) {
            for (uint32_t i = 0; i < 256; ++i) SetKeyState(i, false);
        }
    }

    int16_t Word(uint64_t Data, unsigned Shift) {
        return static_cast<int16_t>((Data >> Shift) & 0xFFFFu);
    }

    void UpdateInputState(const Eventpointer& Event) {
        switch (Event.type) {
            case KeyBoardDOWN: SetKeyState(static_cast<uint32_t>(Event.data & 0xFFu), true); break;
            case KeyBoardUP:   SetKeyState(static_cast<uint32_t>(Event.data & 0xFFu), false); break;
            case MouseDOWN:
            case MouseUP:
                GState.MouseX = Word(Event.data, 16);
                GState.MouseY = Word(Event.data, 32);
                SetKeyState(static_cast<uint32_t>(Event.data & 0xFFFFu), Event.type == MouseDOWN);
                break;
            case MouseMove:
                GState.MouseX = Word(Event.data, 0);
                GState.MouseY = Word(Event.data, 16);
                break;
            default: break;
        }
    }

    bool HasWindowBinding(EventType Type) {
        const FWindowFUNC* Func = EventBindings.Window.FindBinding(static_cast<uint32_t>(Type));
        return Func != nullptr && Func->IsBound();
    }

    /** Engine-side defaults that run before the user bindings. */
    void HandleBuiltInEvent(const Eventpointer& Event) {
        switch (Event.type) {
            case WindowSize:
                minimalized = (Event.data == SIZE_MINIMIZED) ? 1 : 0;
                break;
            case WindowClose:
                if (!HasWindowBinding(WindowClose)) RequestExit();
                break;
            default: break;
        }
    }

    // ---- action / axis mappings ------------------------------------------
    struct FActionDelegates {
        FUNC Pressed;
        FUNC Released;
    };

    struct FActionMapping {
        std::string Name;
        FInputChord Chord;
        std::unique_ptr<FInputBinding> OnPressed;
        std::unique_ptr<FInputBinding> OnReleased;
    };

    struct FAxisMapping {
        std::string Name;
        FKey Key;
        float Scale = 1.0f;
    };

    struct FSettingsState {
        std::unordered_map<std::string, FActionDelegates> Actions;
        std::unordered_map<std::string, FAxisFUNC> Axes;
        std::vector<FActionMapping> ActionMappings;
        std::vector<FAxisMapping> AxisMappings;
    };

    FSettingsState& Settings() {
        static FSettingsState State;
        return State;
    }

    FUNC* FindActionDelegate(const std::string& Name, EInputEvent Event, bool bCreate) {
        auto& Actions = Settings().Actions;
        FActionDelegates* Delegates = nullptr;
        if (bCreate) {
            Delegates = &Actions[Name];
        } else {
            auto It = Actions.find(Name);
            if (It == Actions.end()) return nullptr;
            Delegates = &It->second;
        }
        return Event == IE_Pressed ? &Delegates->Pressed : &Delegates->Released;
    }

    void BroadcastAction(const std::string& Name, EInputEvent Event) {
        if (FUNC* Delegate = FindActionDelegate(Name, Event, false)) {
            FUNC Copy = *Delegate;
            Copy.Broadcast();
        }
    }

    void ProcessAxes() {
        auto& Axes = Settings().Axes;
        if (Axes.empty()) return;

        // Collect first: a callback may add axes and rehash the map.
        std::vector<std::string> Names;
        Names.reserve(Axes.size());
        for (const auto& Pair : Axes) {
            if (Pair.second.IsBound()) Names.push_back(Pair.first);
        }
        for (const std::string& Name : Names) {
            auto It = Axes.find(Name);
            if (It == Axes.end()) continue;
            FAxisFUNC Copy = It->second;
            Copy.Broadcast(GetInputAxisValue(Name));
        }
    }
}

// ============================================================================
//  Callbacks used by event.asm
// ============================================================================

extern "C" void BroadcastFunc(FUNC* func) {
    if (func == nullptr) return;
    FUNC copy = *func;          // a callback may remove this binding
    copy.Broadcast();
}

extern "C" void BroadcastMouseFunc(FMouseFUNC* func, int32_t x, int32_t y) {
    if (func == nullptr) return;
    FMouseFUNC copy = *func;
    copy.Broadcast(x, y);
}

extern "C" void BroadcastWindowFunc(FWindowFUNC* func, uint64_t data) {
    if (func == nullptr) return;
    FWindowFUNC copy = *func;
    copy.Broadcast(data);
}

// ============================================================================
//  Dispatch
// ============================================================================

void DispatchPendingEvents() {
    ++GDispatchDepth;
    BeginInputFrame();

    FEventRing& Ring = GEventRing;
    while (Ring.Tail != Ring.Head) {
        // Copy first: a callback can re-enter WindowProc and push new events.
        Eventpointer Event = Ring.Data[Ring.Tail];
        Ring.Tail = (Ring.Tail + 1) % Ring.Capacity;

        UpdateInputState(Event);
        HandleBuiltInEvent(Event);
#ifndef BPP_HUD_EDITOR_STANDALONE
        DefultEvent(&Event, &EventBindings);   // event.asm -> Broadcast*Func
#endif
    }

    ProcessAxes();

    --GDispatchDepth;
    FlushGraveyard();
}

namespace BPP {
    namespace inputs {
        void InitInput() {
            GState = FInputState{};
            GEventRing.Tail = GEventRing.Head;
        }
    }
}

// ============================================================================
//  FInputComponent
// ============================================================================

FInputComponent::FInputComponent() = default;

FInputComponent::~FInputComponent() {
    ClearBindings();
}

FInputBindingHandle FInputComponent::Register(std::unique_ptr<FInputBinding> Binding) {
    if (!Binding) return {};
    if (!Binding->Attach()) return {};
    Binding->Id = GNextBindingId++;
    if (GNextBindingId == 0) GNextBindingId = 1;
    const FInputBindingHandle Handle{Binding->Id};
    Bindings.push_back(std::move(Binding));
    return Handle;
}

FInputBindingHandle FInputComponent::BindKeyImpl(const FInputChord& Chord, EInputEvent Event,
                                                 const void* Object, std::function<void()> Func) {
    std::unique_ptr<FInputBinding> Binding = MakeKeyBinding(Chord, Event, std::move(Func));
    if (Binding) Binding->Object = Object;
    return Register(std::move(Binding));
}

FInputBindingHandle FInputComponent::BindMouseButtonImpl(FKey Button, EInputEvent Event,
                                                         const void* Object,
                                                         std::function<void(int32_t, int32_t)> Func) {
    if (!Button.IsMouseButton() || !Func) return {};
    const uint32_t Key = MouseButtonKey(Button, Event);
    auto Binding = std::make_unique<FMouseBinding>(
        TableResolver(EventBindings.Mouse, Key), TableCleanup(EventBindings.Mouse, Key),
        std::move(Func));
    Binding->Object = Object;
    return Register(std::move(Binding));
}

FInputBindingHandle FInputComponent::BindMouseMoveImpl(const void* Object,
                                                       std::function<void(int32_t, int32_t)> Func) {
    if (!Func) return {};
    const uint32_t Key = KeyMapfinder::MouseKey(MouseMove, 0);
    auto Binding = std::make_unique<FMouseBinding>(
        TableResolver(EventBindings.Mouse, Key), TableCleanup(EventBindings.Mouse, Key),
        std::move(Func));
    Binding->Object = Object;
    return Register(std::move(Binding));
}

FInputBindingHandle FInputComponent::BindWindowEventImpl(EWindowEvent Event, const void* Object,
                                                         std::function<void(uint64_t)> Func) {
    if (!Func) return {};
    const uint32_t Key = static_cast<uint32_t>(Event);
    auto Binding = std::make_unique<FWindowBinding>(
        TableResolver(EventBindings.Window, Key), TableCleanup(EventBindings.Window, Key),
        std::move(Func));
    Binding->Object = Object;
    return Register(std::move(Binding));
}

FInputBindingHandle FInputComponent::BindActionImpl(const std::string& ActionName, EInputEvent Event,
                                                    const void* Object, std::function<void()> Func) {
    if (ActionName.empty() || !Func) return {};
    auto Binding = std::make_unique<FKeyBinding>(
        [ActionName, Event](bool bCreate) { return FindActionDelegate(ActionName, Event, bCreate); },
        nullptr, std::move(Func));
    Binding->Object = Object;
    return Register(std::move(Binding));
}

FInputBindingHandle FInputComponent::BindAxisImpl(const std::string& AxisName, const void* Object,
                                                  std::function<void(float)> Func) {
    if (AxisName.empty() || !Func) return {};
    auto Binding = std::make_unique<FAxisBinding>(
        [AxisName](bool bCreate) -> FAxisFUNC* {
            auto& Axes = Settings().Axes;
            if (bCreate) return &Axes[AxisName];
            auto It = Axes.find(AxisName);
            return It == Axes.end() ? nullptr : &It->second;
        },
        nullptr, std::move(Func));
    Binding->Object = Object;
    return Register(std::move(Binding));
}

bool FInputComponent::RemoveBinding(FInputBindingHandle Handle) {
    if (!Handle.IsValid()) return false;
    for (size_t i = 0; i < Bindings.size(); ++i) {
        if (Bindings[i]->Id == Handle.Id) {
            std::unique_ptr<FInputBinding> Binding = std::move(Bindings[i]);
            Bindings.erase(Bindings.begin() + static_cast<std::ptrdiff_t>(i));
            Retire(std::move(Binding));
            return true;
        }
    }
    return false;
}

void FInputComponent::RemoveAll(const void* Object) {
    if (Object == nullptr) return;
    for (size_t i = 0; i < Bindings.size();) {
        if (Bindings[i]->Object == Object) {
            std::unique_ptr<FInputBinding> Binding = std::move(Bindings[i]);
            Bindings.erase(Bindings.begin() + static_cast<std::ptrdiff_t>(i));
            Retire(std::move(Binding));
        } else {
            ++i;
        }
    }
}

void FInputComponent::ClearBindings() {
    std::vector<std::unique_ptr<FInputBinding>> Old = std::move(Bindings);
    Bindings.clear();
    for (auto& Binding : Old) Retire(std::move(Binding));
}

int32_t FInputComponent::GetNumBindings() const {
    return static_cast<int32_t>(Bindings.size());
}

// ============================================================================
//  FInputSettings
// ============================================================================

void FInputSettings::AddActionMapping(const std::string& ActionName, const FInputChord& Chord) {
    if (ActionName.empty() || !Chord.Key.IsValid()) return;
    auto& Mappings = Settings().ActionMappings;
    for (const FActionMapping& Mapping : Mappings) {
        if (Mapping.Name == ActionName && Mapping.Chord == Chord) return;
    }

    FActionMapping Mapping;
    Mapping.Name = ActionName;
    Mapping.Chord = Chord;
    Mapping.OnPressed = MakeKeyBinding(Chord, IE_Pressed,
        [ActionName] { BroadcastAction(ActionName, IE_Pressed); });
    Mapping.OnReleased = MakeKeyBinding(Chord, IE_Released,
        [ActionName] { BroadcastAction(ActionName, IE_Released); });
    if (!Mapping.OnPressed || !Mapping.OnReleased ||
        !Mapping.OnPressed->Attach()) return;
    if (!Mapping.OnReleased->Attach()) {
        Mapping.OnPressed->Kill();
        return;
    }
    Mappings.push_back(std::move(Mapping));
}

void FInputSettings::RemoveActionMapping(const std::string& ActionName, const FInputChord& Chord) {
    auto& Mappings = Settings().ActionMappings;
    for (size_t i = 0; i < Mappings.size(); ++i) {
        if (Mappings[i].Name == ActionName && Mappings[i].Chord == Chord) {
            Retire(std::move(Mappings[i].OnPressed));
            Retire(std::move(Mappings[i].OnReleased));
            Mappings.erase(Mappings.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
    }
}

void FInputSettings::AddAxisMapping(const std::string& AxisName, FKey Key, float Scale) {
    if (AxisName.empty() || !Key.IsValid()) return;
    for (FAxisMapping& Mapping : Settings().AxisMappings) {
        if (Mapping.Name == AxisName && Mapping.Key == Key) {
            Mapping.Scale = Scale;
            return;
        }
    }
    Settings().AxisMappings.push_back(FAxisMapping{AxisName, Key, Scale});
}

void FInputSettings::RemoveAxisMapping(const std::string& AxisName, FKey Key) {
    auto& Mappings = Settings().AxisMappings;
    for (size_t i = 0; i < Mappings.size(); ++i) {
        if (Mappings[i].Name == AxisName && Mappings[i].Key == Key) {
            Mappings.erase(Mappings.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
    }
}

void FInputSettings::ClearMappings() {
    for (FActionMapping& Mapping : Settings().ActionMappings) {
        Retire(std::move(Mapping.OnPressed));
        Retire(std::move(Mapping.OnReleased));
    }
    Settings().ActionMappings.clear();
    Settings().AxisMappings.clear();
}

// ============================================================================
//  Input state queries
// ============================================================================

bool IsInputKeyDown(FKey Key) {
    return GState.Down[Key.GetCode()];
}

bool WasInputKeyJustPressed(FKey Key) {
    return GState.Pressed[Key.GetCode()];
}

bool WasInputKeyJustReleased(FKey Key) {
    return GState.Released[Key.GetCode()];
}

void GetMousePosition(int32_t& X, int32_t& Y) {
    X = GState.MouseX;
    Y = GState.MouseY;
}

float GetInputAxisValue(const std::string& AxisName) {
    float Value = 0.0f;
    for (const FAxisMapping& Mapping : Settings().AxisMappings) {
        if (Mapping.Name == AxisName && IsInputKeyDown(Mapping.Key)) Value += Mapping.Scale;
    }
    return Value;
}

void RequestExit() {
    windowshuldclose = 1;
}

// ============================================================================
//  FEventFlags
// ============================================================================

FEventFlags::~FEventFlags() {
    UnbindAll();
}

int8_t FEventFlags::FindFreeBit() const {
    for (uint8_t i = 0; i < MaxBits; ++i) {
        if ((UsedMask & static_cast<uint16_t>(1u << i)) == 0) {
            return static_cast<int8_t>(i);
        }
    }
    return InvalidBit;
}

int8_t FEventFlags::GetBitIndex(const FEventTag& Tag) const {
    if (Tag.Kind == EEventTagKind::None) return InvalidBit;
    for (uint8_t i = 0; i < MaxBits; ++i) {
        if ((UsedMask & static_cast<uint16_t>(1u << i)) != 0 && Slots[i] == Tag) {
            return static_cast<int8_t>(i);
        }
    }
    return InvalidBit;
}

bool FEventFlags::AttachToBit(uint8_t Bit, const FEventTag& Tag) {
    const uint16_t Mask = static_cast<uint16_t>(1u << Bit);
    FInputBindingHandle Handle;

    switch (Tag.Kind) {
        case EEventTagKind::Key:
            Handle = Input.BindKey(Tag.Chord, Tag.InputEvent,
                [this, Mask] { Bits |= Mask; });
            break;
        case EEventTagKind::MouseButton:
            Handle = Input.BindMouseButton(Tag.Chord.Key, Tag.InputEvent,
                [this, Mask](int32_t, int32_t) { Bits |= Mask; });
            break;
        case EEventTagKind::MouseMove:
            Handle = Input.BindMouseMove(
                [this, Mask](int32_t, int32_t) { Bits |= Mask; });
            break;
        case EEventTagKind::Window:
            Handle = Input.BindWindowEvent(Tag.WindowEvent,
                [this, Mask](uint64_t) { Bits |= Mask; });
            break;
        case EEventTagKind::Action:
            Handle = Input.BindAction(Tag.ActionName, Tag.InputEvent,
                [this, Mask] { Bits |= Mask; });
            break;
        default:
            return false;
    }

    if (!Handle.IsValid()) return false;
    UsedMask |= Mask;
    Bits &= static_cast<uint16_t>(~Mask);
    Slots[Bit] = Tag;
    Handles[Bit] = Handle;
    return true;
}

int8_t FEventFlags::Bind(const FEventTag& Tag) {
    if (Tag.Kind == EEventTagKind::None) return InvalidBit;
    const int8_t Existing = GetBitIndex(Tag);
    if (Existing != InvalidBit) return Existing;

    const int8_t Bit = FindFreeBit();
    if (Bit == InvalidBit) return InvalidBit;
    return AttachToBit(static_cast<uint8_t>(Bit), Tag) ? Bit : InvalidBit;
}

bool FEventFlags::BindBit(uint8_t Bit, const FEventTag& Tag) {
    if (Bit >= MaxBits || Tag.Kind == EEventTagKind::None) return false;
    if ((UsedMask & static_cast<uint16_t>(1u << Bit)) != 0) return false;
    if (GetBitIndex(Tag) != InvalidBit) return false;
    return AttachToBit(Bit, Tag);
}

bool FEventFlags::Unbind(const FEventTag& Tag) {
    const int8_t Bit = GetBitIndex(Tag);
    if (Bit == InvalidBit) return false;

    const uint16_t Mask = static_cast<uint16_t>(1u << Bit);
    Input.RemoveBinding(Handles[Bit]);
    Handles[Bit] = {};
    Slots[Bit] = {};
    UsedMask &= static_cast<uint16_t>(~Mask);
    Bits &= static_cast<uint16_t>(~Mask);
    return true;
}

void FEventFlags::UnbindAll() {
    Input.ClearBindings();
    Bits = 0;
    UsedMask = 0;
    for (uint8_t i = 0; i < MaxBits; ++i) {
        Slots[i] = {};
        Handles[i] = {};
    }
}

bool FEventFlags::IsSet(const FEventTag& Tag) const {
    const int8_t Bit = GetBitIndex(Tag);
    return Bit != InvalidBit && (Bits & static_cast<uint16_t>(1u << Bit)) != 0;
}

bool FEventFlags::Consume(const FEventTag& Tag) {
    const int8_t Bit = GetBitIndex(Tag);
    if (Bit == InvalidBit) return false;
    const uint16_t Mask = static_cast<uint16_t>(1u << Bit);
    if ((Bits & Mask) == 0) return false;
    Bits &= static_cast<uint16_t>(~Mask);
    return true;
}

bool FEventFlags::Set(const FEventTag& Tag, bool Value) {
    const int8_t Bit = GetBitIndex(Tag);
    if (Bit == InvalidBit) return false;
    const uint16_t Mask = static_cast<uint16_t>(1u << Bit);
    if (Value) Bits |= Mask;
    else Bits &= static_cast<uint16_t>(~Mask);
    return true;
}

void FEventFlags::Clear(const FEventTag& Tag) {
    Set(Tag, false);
}

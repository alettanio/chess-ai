#pragma once
#include "Core/Value.hpp"
#include <functional>
#include <string>
#include <vector>

#ifndef BPP_CORE
#ifdef BPP_CORE_EXPORTS
#define BPP_CORE __declspec(dllexport)
#else
#define BPP_CORE __declspec(dllimport)
#endif
#endif

enum EConsoleFlags : uint8_t {
    ConsoleNone = 0,
    ConsoleSave = 1,       ///< Written by FConsole::SaveConfig.
    ConsoleReadOnly = 2,   ///< Changed only by code.
    ConsoleCheat = 4       ///< Works only after "cheats 1".
};

class IConsoleVariable;
template<class T> class TConsoleVariable;

/** @brief Registry of variables and commands, and the place where typed lines are executed. */
class BPP_CORE FConsole {
public:
    using FArguments = std::vector<std::string>;
    static FConsole& Get();
    /** @brief Add a command. A second registration with the same name replaces the first. */
    void Command(const std::string& name, const std::string& help, std::function<void(const FArguments&)> run, uint8_t flags = ConsoleNone);
    void RemoveCommand(const std::string& name);
    IConsoleVariable* Find(const std::string& name) const;
    /**
     * @brief Run one or more commands separated by semicolons.
     * A variable name alone prints its value. A name with a value changes it.
     */
    bool Execute(const std::string& line);
    /** @brief Names that start with or contain the text, best matches first. */
    std::vector<std::string> Complete(const std::string& text, size_t limit = 12) const;
    std::string HelpFor(const std::string& name) const;

    /** @brief Lines entered by the user, oldest first. */
    const std::vector<std::string>& History() const;
    /** @brief Text shown in the console window. */
    void Print(const std::string& text);
    std::vector<std::string> Output() const;
    uint64_t OutputRevision() const;
    void ClearOutput();

    /** @brief Read "name = value" lines. Unknown names are kept and applied when the variable is created. */
    bool LoadConfig(const std::string& path);
    /** @brief Write changed variables marked with ConsoleSave. Other lines of the file stay unchanged. */
    bool SaveConfig(const std::string& path) const;
private:
    friend class IConsoleVariable;
    FConsole();
    struct Data;
    Data* data;
    template<class T> friend class TConsoleVariable;
    void Register(IConsoleVariable* variable);
    /** @brief Use a config value that was read before the variable existed. */
    bool ApplyPending(IConsoleVariable* variable);
    void Unregister(IConsoleVariable* variable);
};

/** @brief Setting that can be read by code and changed in the console or in a config file. */
class BPP_CORE IConsoleVariable {
public:
    IConsoleVariable(const char* name, BppValue value, const char* help, uint8_t flags, double low, double high);
    virtual ~IConsoleVariable();
    IConsoleVariable(const IConsoleVariable&) = delete;
    IConsoleVariable& operator=(const IConsoleVariable&) = delete;

    const std::string& Name() const { return name; }
    const std::string& Help() const { return help; }
    const BppValue& Value() const { return value; }
    const BppValue& Default() const { return initial; }
    uint8_t Flags() const { return flags; }
    /** @brief Convert, clamp and store. Returns true when the value changed. */
    bool Set(const BppValue& next);
    /** @brief Called after every change on the thread that changed the value. */
    void OnChanged(std::function<void(const BppValue&)> callback) { changed.push_back(std::move(callback)); }
protected:
    virtual void Store(const BppValue& next) = 0;
private:
    std::string name, help;
    BppValue value, initial;
    uint8_t flags;
    double low, high;
    std::vector<std::function<void(const BppValue&)>> changed;
};

/**
 * @brief Typed console variable. Reading costs the same as reading a plain variable.
 *
 *     static TConsoleVariable<float> CVarGravity("p.GravityScale", 1.0f, "Multiplies gravity", ConsoleSave, 0, 10);
 *     body.velocity += gravity * *CVarGravity * dt;
 */
template<class T> class TConsoleVariable final : public IConsoleVariable {
public:
    TConsoleVariable(const char* name, T value, const char* help, uint8_t flags = ConsoleNone, double low = 0, double high = 0)
        : IConsoleVariable(name, BppValue(value), help, flags, low, high), Current(std::move(value)) { FConsole::Get().ApplyPending(this); }
    const T& operator*() const { return Current; }
    const T& Get() const { return Current; }
    TConsoleVariable& operator=(const T& next) { Set(BppValue(next)); return *this; }
protected:
    void Store(const BppValue& next) override { Current = TBppType<T>::Get(next); }
private:
    T Current;
};


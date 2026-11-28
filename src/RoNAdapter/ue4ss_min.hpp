#pragma once

// Minimal ABI declarations for the UE4SS 3.0.1 C++ mod API.
//
// The official UEPseudo headers require generated member-layout headers that
// are only produced by a full UE4SS build. This shim declares only the exported
// pieces the adapter needs, with the member offsets reported by UE4SS for this
// game build (see UE4SS.log MEMBER OFFSETS).

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <Common.hpp>
#include <File/Macros.hpp>

namespace RC
{
    class CppUserModBase;
}

namespace RC::GUI
{
    // Layout of the real GUITab is irrelevant to us; the base only stores
    // shared_ptr<GUITab>.
    class GUITab
    {
    public:
        using RenderFunctionType = void (*)(RC::CppUserModBase*);
    };
}

namespace RC::LuaMadeSimple
{
    class Lua;
}

namespace RC
{
    class RC_UE4SS_API CppUserModBase
    {
      protected:
        std::vector<std::shared_ptr<GUI::GUITab>> GUITabs{};

      public:
        StringType ModName{};
        StringType ModVersion{};
        StringType ModDescription{};
        StringType ModAuthors{};
        StringType ModIntendedSDKVersion{};

      public:
        CppUserModBase();
        virtual ~CppUserModBase();

      public:
        virtual auto on_update() -> void {}
        virtual auto on_unreal_init() -> void {}
        virtual auto on_program_start() -> void {}

        virtual auto on_lua_start(StringViewType,
                                  LuaMadeSimple::Lua&,
                                  LuaMadeSimple::Lua&,
                                  LuaMadeSimple::Lua&,
                                  std::vector<LuaMadeSimple::Lua*>&) -> void
        {
        }

        virtual auto on_lua_start(LuaMadeSimple::Lua&,
                                  LuaMadeSimple::Lua&,
                                  LuaMadeSimple::Lua&,
                                  std::vector<LuaMadeSimple::Lua*>&) -> void
        {
        }

        virtual auto on_lua_stop(StringViewType,
                                 LuaMadeSimple::Lua&,
                                 LuaMadeSimple::Lua&,
                                 LuaMadeSimple::Lua&,
                                 std::vector<LuaMadeSimple::Lua*>&) -> void
        {
        }

        virtual auto on_lua_stop(LuaMadeSimple::Lua&,
                                 LuaMadeSimple::Lua&,
                                 LuaMadeSimple::Lua&,
                                 std::vector<LuaMadeSimple::Lua*>&) -> void
        {
        }

        virtual auto on_dll_load(std::wstring_view) -> void {}
        virtual auto render_tab() -> void {}

      protected:
        auto register_tab(std::wstring_view, GUI::GUITab::RenderFunctionType) -> void;
    };
}

namespace RC::Unreal
{
    class RC_UE4SS_API UObject;
    class UFunction;
    class UClass;
    class FProperty;

    // UObject/UFunction derive from UObjectBase at offset zero. The exported
    // getter lets us identify an object's class without a property-chain walk.
    class RC_UE4SS_API UObjectBase
    {
      public:
        auto GetClassPrivate() -> UClass*&;
    };

    namespace UObjectGlobals
    {
        RC_UE4SS_API auto FindFirstOf(const wchar_t* ClassName) -> UObject*;
    }

    // ProcessEvent is hooked unconditionally by UE4SS 3.0.1, so a post
    // callback here runs on the game thread for every blueprint event.
    namespace Hook
    {
        using ProcessEventCallback = std::function<void(UObject*, UFunction*, void*)>;
        RC_UE4SS_API auto RegisterProcessEventPostCallback(ProcessEventCallback) -> void;
    }

    class RC_UE4SS_API UObject
    {
      public:
        auto GetPropertyByName(const wchar_t* Name) -> FProperty*;
        auto GetPropertyByNameInChain(const wchar_t* Name) -> FProperty*;
        auto GetFunctionByNameInChain(const wchar_t* Name) -> UFunction*;
        auto GetFullName(UObject* StopOuter = nullptr) const -> std::wstring;
        auto ProcessEvent(UFunction* Function, void* Parms) -> void;
    };

    // FProperty offsets for this platform/build, from UE4SS.log:
    //   ArrayDim = 0x30, ElementSize = 0x34, PropertyFlags = 0x38,
    //   RepIndex = 0x40, Offset_Internal = 0x44, RepNotifyFunc = 0x68
    class FProperty
    {
      public:
        auto GetArrayDim() const -> std::int32_t
        {
            return *reinterpret_cast<const std::int32_t*>(reinterpret_cast<const std::uint8_t*>(this) + 0x30);
        }

        auto GetElementSize() const -> std::int32_t
        {
            return *reinterpret_cast<const std::int32_t*>(reinterpret_cast<const std::uint8_t*>(this) + 0x34);
        }

        auto GetOffset_Internal() const -> std::int32_t
        {
            return *reinterpret_cast<const std::int32_t*>(reinterpret_cast<const std::uint8_t*>(this) + 0x44);
        }

        // EPropertyFlags for this build. CPF_Net marks a replicated
        // property; CPF_RepNotify marks one with an OnRep function.
        auto GetPropertyFlags() const -> std::uint64_t
        {
            return *reinterpret_cast<const std::uint64_t*>(reinterpret_cast<const std::uint8_t*>(this) + 0x38);
        }

        auto GetRepIndex() const -> std::uint16_t
        {
            return *reinterpret_cast<const std::uint16_t*>(reinterpret_cast<const std::uint8_t*>(this) + 0x40);
        }

        // FName ComparisonIndex of RepNotifyFunc. 0 is NAME_None.
        auto GetRepNotifyNameIndex() const -> std::uint32_t
        {
            return *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::uint8_t*>(this) + 0x68);
        }

        template <typename T>
        auto ValuePtr(void* Container) -> T*
        {
            return reinterpret_cast<T*>(reinterpret_cast<std::uint8_t*>(Container) + GetOffset_Internal());
        }

        template <typename T>
        auto ValuePtr(const void* Container) const -> const T*
        {
            return reinterpret_cast<const T*>(reinterpret_cast<const std::uint8_t*>(Container) + GetOffset_Internal());
        }
    };

    // UFunction::FunctionFlags for this build (EFunctionFlags). Used only to
    // report which RPC kind the game declares; the mod does not call it yet.
    class RC_UE4SS_API UFunction
    {
      public:
        auto GetFunctionFlags() const -> std::uint32_t
        {
            return *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::uint8_t*>(this) + 0xB0);
        }
    };
}

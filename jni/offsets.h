#pragma once
#include <cstdint>

namespace Offsets {
    // BattleManager
    constexpr uintptr_t BattleManager_Instance      = 0x0;   // static_fields + 0x0
    constexpr uintptr_t LocalPlayerShow             = 0x48;  // ShowPlayer*
    constexpr uintptr_t ShowPlayersList             = 0x70;  // List<ShowPlayer>*

    // List<T> (IL2CPP ARM64)
    constexpr uintptr_t List_Items                  = 0x10;  // Array*
    constexpr uintptr_t List_Size                   = 0x18;  // int32
    constexpr uintptr_t Array_FirstItem             = 0x20;  // T[0]

    // ShowEntity / ShowPlayer
    constexpr uintptr_t IsDeath                     = 0xcd;  // bool
    constexpr uintptr_t CampType                    = 0xd8;  // int32
    constexpr uintptr_t Hp                          = 0x1b4; // int32
    constexpr uintptr_t HpMax                       = 0x1b8; // int32
    constexpr uintptr_t UnityPosition               = 0x2a8; // Vector3 (float x, y, z)
    constexpr uintptr_t IsSameCamp                  = 0x2b9; // bool (false = Enemy)
    constexpr uintptr_t HeroName                    = 0x928; // Il2CppString*

    // Drone View (MTCamera)
    constexpr uintptr_t MTCamera_HeightParam        = 0x18;  // float[]
}

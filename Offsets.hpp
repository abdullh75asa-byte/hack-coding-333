#pragma once

// language: C++, file: Offsets.hpp
// Header-only: every offset is `inline` so no Offsets.cpp is needed.
// Defaults are the b3258+ (3570) values from the reference table. Anything
// still unresolved is 0 and its consumer guards against 0.
// Re-verify per build; the scanner overwrites what it can find.

#include <cstdint>

namespace Cheat
{
	// ---- CPed ----
	inline uint64_t EntityType = 0x1C;    // ped type bitfield (<<11 >>25)
	inline uint64_t Armor = 0x150C;  // 0x14E0 on b2372 and older
	inline uint64_t BoneManager = 0x410;   // bone matrix list
	inline uint64_t PlayerInfo = 0x10A8;  // 0x10C8 on b2699 and older
	inline uint64_t PlayerNetID = 0xE8;    // PlayerInfo + this
	inline uint64_t WeaponManager = 0x10B8;
	inline uint64_t FragInsNmGTA = 0x0;     // fragment instance, unresolved
	inline uint64_t ConfigFlags = 0x1444;  // 0x147C / 0x142C on older builds
	inline uint64_t MaxHealth = 0x284;   // 0x2A0 on older builds
	inline uint64_t LastVehicle = 0xD10;   // 0xD30 / 0xD28 on older builds
	inline uint64_t Stamina = 0xCF0;
	inline uint64_t VisibleFlag = 0x145C;
	inline uint64_t invisible = 0x2C;
	inline uint64_t PlayerSpeed = 0x0;     // unresolved
	inline uint64_t SyncTree = 0x0;     // resolved by SyncTreeGetter
	inline uint64_t gravity = 0x0;     // unresolved
	inline uint64_t Freecam_offset = 0x0;     // unresolved

	// ---- CVehicle ----
	inline uint64_t Driver = 0xC90;
	inline uint64_t DoorLock = 0x13C0;
	inline uint64_t Handling = 0x938;   // 0x960 on newer layouts
	inline uint64_t EngineHealth = 0x840;
	inline uint64_t VehicleState = 0x972;
	inline uint64_t VehFix2 = 0x0;     // guarded: skipped while 0
	inline uint64_t VehFix3 = 0x0;
	inline uint64_t VehFix4 = 0x0;

	// ---- Shift boost zinciri ----
	// ped -> vehicle -> dynamic component -> collider -> velocity
	// DYNAMIC COMPONENT zinciri build'e bagli. Asagidaki degerler b2372
	// icin; b3258'de DOGRULANMADI - bu yuzden okuma sirasinda her adimda
	// sifir/bozuk deger kontrolu yapilir ve gecersizse boost sessizce
	// devre disi kalir (arac bozulmaz).
	inline uint64_t VehDynComp = 0x0;
	inline uint64_t DynCompCollider = 0x0;
	inline uint64_t ColliderVelocity = 0x0;
	inline uint64_t VehTransformFwd = 0x0;
}
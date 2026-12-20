#pragma once
#include <cstdint>
#include <vector>
#include <cstdio>
#include <string>
#include "../Utilities/Memory.hpp"
#include "Fivem.hpp"
#include "Offsets.hpp"

void CheatLog(const char* msg);

namespace Cheat {
	namespace Resolve {

		static inline bool LooksLikePtr(uint64_t v) { return v > 0x10000 && v < 0x7FFFFFFFFFFF; }

		// global may hold the pointer (mov reg,[rip+x]) OR be the object itself (lea reg,[rip+x])
		static inline uint64_t PtrOrSelf(uint64_t addr)
		{
			if (!LooksLikePtr(addr)) return 0;
			uint64_t v = 0;
			if (!M_base::mem::ReadProcessMemoryImpl(addr, &v, sizeof(v))) return 0;
			return LooksLikePtr(v) ? v : addr;
		}

		static inline bool ValidWorld(uint64_t w)
		{
			uint64_t lp = 0;
			return LooksLikePtr(w) && M_base::mem::ReadProcessMemoryImpl(w + 0x8, &lp, 8) && LooksLikePtr(lp);
		}

		static inline bool ValidReplay(uint64_t ri)
		{
			uint64_t pedIf = 0, list = 0;
			if (!LooksLikePtr(ri)) return false;
			if (!M_base::mem::ReadProcessMemoryImpl(ri + 0x18, &pedIf, 8) || !LooksLikePtr(pedIf)) return false;
			if (!M_base::mem::ReadProcessMemoryImpl(pedIf + 0x100, &list, 8) || !LooksLikePtr(list)) return false;
			return true;
		}

		static inline bool ValidCam(uint64_t cam)
		{
			uint64_t follow = 0;
			return LooksLikePtr(cam) && M_base::mem::ReadProcessMemoryImpl(cam + 0x2C0, &follow, 8) && LooksLikePtr(follow);
		}

		// ---------------- patterns (0x00 = wildcard) ----------------
		static const std::vector<uint8_t> kWorld = {
			0x48,0x8B,0x05,0,0,0,0,0x33,0xD2,0x48,0x8B,0x40,0x08,0x8A,0xCA,0x48,0x85,0xC0,0x74,0x16,0x48,0x8B };
		static const std::vector<uint8_t> kReplay = {
			0x48,0x8D,0x0D,0,0,0,0,0x48,0,0,0xE8,0,0,0,0,0x48,0x8D,0x0D,0,0,0,0,0x8A,0xD8,0xE8 };
		static const std::vector<uint8_t> kViewPort = {
			0x48,0x8B,0x15,0,0,0,0,0x48,0x8D,0x2D,0,0,0,0,0x48,0x8B,0xCD };
		static const std::vector<uint8_t> kCamera = {
			0x4C,0x8B,0x35,0,0,0,0,0x33,0xFF,0x32,0xDB };
		static const std::vector<uint8_t> kHandleBullet = {
			0xF3,0x41,0x0F,0x10,0x19,0xF3,0x41,0x0F,0x10,0x41,0x04 };
		static const std::vector<uint8_t> kBlipList = {
			0x4C,0x8D,0x05,0,0,0,0,0x0F,0xB7,0xC1 };

		static inline bool ApplyStatic(uint64_t base)
		{
			// b3889
			const uint64_t world = base + 0x261EB28;
			const uint64_t replay = base + 0x1FD8568;
			uint64_t w = 0, r = 0;
			M_base::mem::ReadProcessMemoryImpl(world, &w, 8);
			M_base::mem::ReadProcessMemoryImpl(replay, &r, 8);
			if (!ValidWorld(w) || !ValidReplay(r)) return false;

			C_Five.World = w;
			C_Five.ReplayInterface = r;
			M_base::mem::ReadProcessMemoryImpl(base + 0x2081740, &C_Five.ViewPort, 8);
			M_base::mem::ReadProcessMemoryImpl(base + 0x20828C0, &C_Five.Camera, 8);
			M_base::mem::ReadProcessMemoryImpl(base + 0x2082D20, &C_Five.BlipList, 8);
			M_base::mem::ReadProcessMemoryImpl(base + 0x201EA30, &C_Five.PlayerAimingAt, 8);
			C_Five.HandleBullet = base + 0x103E8A0;

			Armor = 0x150C; MaxHealth = 0x284; ConfigFlags = 0x1444;
			PlayerInfo = 0x10A8; WeaponManager = 0x10B8; BoneManager = 0x410;
			LastVehicle = 0xD10; VisibleFlag = 0x145C; EntityType = 0x1C;
			return true;
		}

		static inline bool RunAll(uint64_t base)
		{
			const uint32_t size = (uint32_t)M_base::mem::GetRealModuleSize(base);
			if (!size) { CheatLog("resolve: module size 0"); return false; }

			uint64_t hit = 0;

			hit = M_base::mem::FindSignature(kWorld, base, size);
			if (hit) C_Five.World = PtrOrSelf(M_base::mem::ResolveRIPRel(hit, 3));

			hit = M_base::mem::FindSignature(kReplay, base, size);
			if (hit) C_Five.ReplayInterface = PtrOrSelf(M_base::mem::ResolveRIPRel(hit, 3));

			hit = M_base::mem::FindSignature(kViewPort, base, size);
			if (hit) C_Five.ViewPort = PtrOrSelf(M_base::mem::ResolveRIPRel(hit, 3));

			hit = M_base::mem::FindSignature(kCamera, base, size);
			if (hit) C_Five.Camera = PtrOrSelf(M_base::mem::ResolveRIPRel(hit, 3));

			hit = M_base::mem::FindSignature(kBlipList, base, size);
			if (hit) C_Five.BlipList = PtrOrSelf(M_base::mem::ResolveRIPRel(hit, 3));

			hit = M_base::mem::FindSignature(kHandleBullet, base, size);
			if (hit) C_Five.HandleBullet = hit;      // code address, not a global

			if (!ValidWorld(C_Five.World)) { C_Five.World = 0; }
			if (!ValidReplay(C_Five.ReplayInterface)) { C_Five.ReplayInterface = 0; }
			if (!ValidCam(C_Five.Camera)) { C_Five.Camera = 0; }

			char m[256];
			snprintf(m, sizeof(m), "resolve: world=%llX replay=%llX vp=%llX cam=%llX hb=%llX",
				(unsigned long long)C_Five.World, (unsigned long long)C_Five.ReplayInterface,
				(unsigned long long)C_Five.ViewPort, (unsigned long long)C_Five.Camera,
				(unsigned long long)C_Five.HandleBullet);
			CheatLog(m);

			if (C_Five.World && C_Five.ReplayInterface) return true;

			CheatLog("resolve: pattern scan incomplete -> static b3889 table");
			return ApplyStatic(base);
		}

		static inline bool Verify()
		{
			uint64_t lp = 0;
			if (!C_Five.World || !M_base::mem::ReadProcessMemoryImpl(C_Five.World + 0x8, &lp, 8) || !LooksLikePtr(lp))
				return false;
			return true;
		}
	}
}
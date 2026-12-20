// language: C++, file: silent.cpp
// Replaces ApplySilent / RestoreSilent.
#include "silent_hook.hpp"
#include "../FivemSDK/Fivem.hpp"
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>

void CheatLog(const char* msg);

using namespace Cheat;

namespace
{
    Cheat::Hook::Guard g_guard;

    // The prologue moved, or another tool owns the site: re-resolve it, at most
    // once every five seconds, and let the next tick arm cleanly.
    void retarget_handle()
    {
        static DWORD last = 0;
        const DWORD now = GetTickCount();
        if (now - last < 5000) return;
        last = now;

        const uint32_t size = (uint32_t)M_base::mem::GetRealModuleSize(C_Five.GetModuleBase());
        if (!size) return;

        const uintptr_t hit = M_base::mem::FindSignature(
            std::vector<uint8_t>(Cheat::Hook::kPrologue, Cheat::Hook::kPrologue + 17),
            C_Five.GetModuleBase(), size);
        if (hit && hit != C_Five.GetHandleBullet())
        {
            C_Five.HandleBullet = hit;
            char m[96];
            snprintf(m, sizeof(m), "silent: retargeted to +0x%X", (unsigned)(hit - C_Five.GetModuleBase()));
            CheatLog(m);
        }
    }
}

void RestoreSilent()
{
    g_guard.disarm(false);
}

void ForceUnhook()
{
    g_guard.disarm(true);
}

void ApplySilent(const Vector3D& EndBulletPos)
{
    const uint64_t hb = C_Five.GetHandleBullet();
    const uint64_t mb = C_Five.GetModuleBase();
    if (!hb || !mb) return;

    const char* reason = "";
    if (!g_guard.arm(mb, hb, &reason))
    {
        static DWORD lastLog = 0;
        if (GetTickCount() - lastLog > 3000)
        {
            lastLog = GetTickCount();
            CheatLog((std::string("silent: arm refused - ") + reason).c_str());
        }
        if (!strcmp(reason, "foreign patch at site"))
            retarget_handle();
        return;
    }

    if (!g_guard.update(EndBulletPos.x, EndBulletPos.y, EndBulletPos.z))
        g_guard.disarm(false);
}
// language: C++, file: silent_hook.hpp, target: Windows 11 x64, MSVC
// Byte-verified hook guard. Arms only when the site still holds the canonical
// prologue, disarms the moment the site stops holding our jmp, and puts the cave
// back byte-for-byte instead of zeroing it.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <mutex>
#include "../../Utils/Utilities/Memory.hpp"

namespace Cheat::Hook
{
    enum class Site : int { Unknown = 0, Pristine, Ours, Foreign };

    inline constexpr uint8_t kPrologue[17] = {
        0xF3,0x41,0x0F,0x10,0x19, 0xF3,0x41,0x0F,0x10,0x41,0x04,
        0xF3,0x41,0x0F,0x10,0x51,0x08
    };
    inline constexpr size_t kSiteLen = 5;
    inline constexpr size_t kStubLen = 33;
    inline constexpr size_t kCaveOff = 0x34E;

    class Guard
    {
    public:
        // Pristine -> patch. Ours -> adopt. Foreign -> refuse, caller retargets.
        bool arm(uint64_t module_base, uint64_t site, const char** reason)
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            *reason = "ok";

            if (m_armed)
                return true;
            if (!module_base || !site) { *reason = "no site"; return false; }

            m_base = module_base;
            m_site = site;
            m_cave = module_base + kCaveOff;

            switch (classify_locked())
            {
            case Site::Ours:
                m_armed = true;
                *reason = "adopted existing patch";
                return true;

            case Site::Foreign:
                *reason = "foreign patch at site";
                return false;

            case Site::Unknown:
                *reason = "site unreadable";
                return false;

            case Site::Pristine:
                break;
            }

            // Snapshot the cave so disarm() restores content, not zeros.
            if (!read(m_cave, m_cave_orig, kStubLen))
            {
                *reason = "cave unreadable";
                return false;
            }

            // Refuse a cave that looks occupied: expect filler, not live code.
            size_t filler = 0;
            for (size_t i = 0; i < kStubLen; ++i)
                if (m_cave_orig[i] == 0x00 || m_cave_orig[i] == 0xCC || m_cave_orig[i] == 0x90)
                    ++filler;
            if (filler < kStubLen * 3 / 4)
            {
                *reason = "cave occupied";
                return false;
            }

            m_owns_cave = true;
            if (!write_stub(0.f, 0.f, 0.f))
            {
                *reason = "stub write failed";
                return false;
            }
            if (!write_site_jmp())
            {
                write(m_cave, m_cave_orig, kStubLen);   // put the cave back
                m_owns_cave = false;
                *reason = "site write failed";
                return false;
            }
            if (classify_locked() != Site::Ours)
            {
                disarm_locked(true);
                *reason = "verification failed after write";
                return false;
            }

            m_armed = true;
            *reason = "armed";
            return true;
        }

        // Rewrites the payload only while the site still holds our jmp.
        bool update(float x, float y, float z)
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            if (!m_armed)
                return false;
            if (classify_locked() != Site::Ours)
            {
                disarm_locked(false);
                return false;
            }
            return write_stub(x, y, z);
        }

        void disarm(bool force)
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            disarm_locked(force);
        }

        bool healthy() const
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            return m_armed && classify_locked() == Site::Ours;
        }

        Site classify() const
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            return classify_locked();
        }

        uint64_t cave() const { return m_cave; }

    private:
        HANDLE h() const { return M_base::mem::GetAttachedHandle(); }

        bool read(uint64_t addr, void* buf, size_t n) const
        {
            HANDLE proc = h();
            if (!proc) return false;
            SIZE_T got = 0;
            return ReadProcessMemory(proc, (LPCVOID)addr, buf, n, &got) && got == n;
        }

        bool write(uint64_t addr, const void* src, size_t n) const
        {
            HANDLE proc = h();
            if (!proc) return false;

            DWORD old = 0;
            if (!VirtualProtectEx(proc, (LPVOID)addr, n, PAGE_EXECUTE_READWRITE, &old))
                return false;

            SIZE_T done = 0;
            const bool ok = WriteProcessMemory(proc, (LPVOID)addr, src, n, &done) && done == n;

            DWORD tmp = 0;
            VirtualProtectEx(proc, (LPVOID)addr, n, old, &tmp);
            FlushInstructionCache(proc, (LPCVOID)addr, n);
            return ok;
        }

        Site classify_locked() const
        {
            if (!m_site) return Site::Unknown;

            uint8_t head[kSiteLen]{};
            if (!read(m_site, head, kSiteLen))
                return Site::Unknown;

            if (!memcmp(head, kPrologue, kSiteLen))
                return Site::Pristine;

            if (head[0] == 0xE9)
            {
                int32_t rel = 0;
                memcpy(&rel, head + 1, 4);
                const uint64_t target = m_site + kSiteLen + (int64_t)rel;
                if (target == m_cave)
                    return Site::Ours;
            }
            return Site::Foreign;
        }

        bool write_site_jmp()
        {
            uint8_t jmp[kSiteLen];
            jmp[0] = 0xE9;
            const int32_t rel = (int32_t)(m_cave - (m_site + kSiteLen));
            memcpy(jmp + 1, &rel, 4);
            return write(m_site, jmp, kSiteLen);
        }

        bool write_stub(float x, float y, float z)
        {
            uint8_t s[kStubLen]{};
            uint32_t xi, yi, zi;
            memcpy(&xi, &x, 4); memcpy(&yi, &y, 4); memcpy(&zi, &z, 4);

            // mov dword [r9], x / [r9+4], y / [r9+8], z
            const uint8_t pre[3][3] = { { 0x41,0xC7,0x01 },{ 0x41,0xC7,0x41 },{ 0x41,0xC7,0x41 } };
            const uint8_t disp[3] = { 0x00, 0x04, 0x08 };
            const uint32_t val[3] = { xi, yi, zi };

            size_t o = 0;
            for (int i = 0; i < 3; ++i)
            {
                s[o++] = pre[i][0]; s[o++] = pre[i][1]; s[o++] = pre[i][2];
                if (i) s[o - 1] = 0x41, s[o - 2] = 0xC7;   // keep the r9 base byte
                s[o++] = disp[i];
                memcpy(s + o, &val[i], 4); o += 4;
            }
            // replay the displaced instruction, then jump back past the site patch
            memcpy(s + o, kPrologue, kSiteLen); o += kSiteLen;
            s[o++] = 0xE9;
            const int32_t back = (int32_t)((m_site + kSiteLen) - (m_cave + kStubLen));
            memcpy(s + o, &back, 4); o += 4;

            return write(m_cave, s, kStubLen);
        }

        void disarm_locked(bool force)
        {
            if (!m_armed && !force)
                return;

            const Site st = classify_locked();
            // Never clobber a foreign patch unless forced.
            if (st == Site::Ours || (force && st != Site::Unknown))
                write(m_site, kPrologue, kSiteLen);

            if (m_owns_cave)
            {
                write(m_cave, m_cave_orig, kStubLen);
                m_owns_cave = false;
            }
            m_armed = false;
        }

        mutable std::mutex m_mtx;
        uint64_t m_base = 0, m_site = 0, m_cave = 0;
        uint8_t  m_cave_orig[kStubLen]{};
        bool     m_armed = false;
        bool     m_owns_cave = false;
    };
}
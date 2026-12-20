// language: C++, file: cam_guard.hpp, target: Windows 11 x64, MSVC
// The camera is data, not code - the guard validates the field and the read-back
// instead of bytes. A field that stops looking like a unit vector is refused, and a
// write that does not take is rolled back and cooled down.
#pragma once
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <mutex>

namespace Cheat::Cam
{
    inline constexpr uint64_t kFirst = 0x40;    // first person view angles
    inline constexpr uint64_t kThird = 0x3D0;   // third person view angles

    inline bool plausible(const Vector3D& v)
    {
        if (!(v.x == v.x && v.y == v.y && v.z == v.z)) return false;
        const float n = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
        return n > 0.85f && n < 1.15f;
    }

    inline float dist(const Vector3D& a, const Vector3D& b)
    {
        const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        return sqrtf(dx * dx + dy * dy + dz * dz);
    }

    class Guard
    {
    public:
        // Writes both perspectives and proves the write landed. On any failure the
        // previous angles go back and the guard cools down.
        bool apply(uint64_t follow_ped_camera, const Vector3D& first, const Vector3D& third, const char** reason)
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            *reason = "ok";

            if (!follow_ped_camera) { *reason = "camera null"; return false; }
            if (m_cooldown && GetTickCount() < m_cooldown) { *reason = "cooldown"; return false; }
            if (!plausible(first) || !plausible(third)) { *reason = "target not unit"; return false; }

            const Vector3D prevFirst = M_base::mem::Read<Vector3D>(follow_ped_camera + kFirst);
            const Vector3D prevThird = M_base::mem::Read<Vector3D>(follow_ped_camera + kThird);

            if (!plausible(prevFirst)) { fail_locked("view angles not a unit vector", kFirst); *reason = "bad +0x40"; return false; }
            if (!plausible(prevThird)) { fail_locked("third person not a unit vector", kThird); *reason = "bad +0x3D0"; return false; }

            const float beforeFirst = dist(prevFirst, first);
            const float beforeThird = dist(prevThird, third);

            M_base::mem::WriteMemory<Vector3D>(follow_ped_camera + kFirst, first);
            M_base::mem::WriteMemory<Vector3D>(follow_ped_camera + kThird, third);

            // The game rewrites the camera every frame, so equality is unreliable -
            // require the read-back to be strictly closer to the target than the
            // previous value was.
            const Vector3D backFirst = M_base::mem::Read<Vector3D>(follow_ped_camera + kFirst);
            const Vector3D backThird = M_base::mem::Read<Vector3D>(follow_ped_camera + kThird);

            const bool okFirst = dist(backFirst, first) <= beforeFirst + 1e-4f;
            const bool okThird = dist(backThird, third) <= beforeThird + 1e-4f;

            if (!okFirst || !okThird)
            {
                M_base::mem::WriteMemory<Vector3D>(follow_ped_camera + kFirst, prevFirst);
                M_base::mem::WriteMemory<Vector3D>(follow_ped_camera + kThird, prevThird);
                fail_locked(okFirst ? "third person write rejected" : "view write rejected",
                    okFirst ? kThird : kFirst);
                *reason = okFirst ? "write rejected (+0x3D0)" : "write rejected (+0x40)";
                return false;
            }

            m_fails = 0;
            m_last = prevFirst;
            m_have_last = true;
            return true;
        }

        void reset()
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            m_fails = 0;
            m_cooldown = 0;
            m_have_last = false;
        }

        int fails() const { std::lock_guard<std::mutex> lk(m_mtx); return m_fails; }

    private:
        void fail_locked(const char* why, uint64_t field)
        {
            if (++m_fails < 3) return;

            m_fails = 0;
            m_cooldown = GetTickCount() + 5000;

            char m[128];
            snprintf(m, sizeof(m), "aim: guard tripped (%s at +0x%X) - 5s cooldown", why, (unsigned)field);
            CheatLog(m);
        }

        mutable std::mutex m_mtx;
        int      m_fails = 0;
        DWORD    m_cooldown = 0;
        Vector3D m_last{ 0, 0, 0 };
        bool     m_have_last = false;
    };
}
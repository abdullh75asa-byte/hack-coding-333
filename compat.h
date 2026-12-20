// language: C++, file: compat/compat.h — force-included into every TU
#pragma once

#define IMGUI_DEFINE_MATH_OPERATORS

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <cstdint>
#include <cstdlib>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cfloat>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <mutex>
#include <cmath>
#include <thread>
#include <chrono>

#include <imgui.h>
#include <imgui_internal.h>

// stock imgui ships ShadeVertsLinearColorGradientKeepAlpha, not GradY.
// notify.h calls GradY unqualified from its own namespace - hence the
// global using below and the colour-type templates (ImU32 / ImVec4 / ImColor).
namespace ImGui
{
    namespace d3g
    {
        inline ImU32 col(ImU32 v) { return v; }
        inline ImU32 col(const ImVec4& v) { return ColorConvertFloat4ToU32(v); }
        inline ImU32 col(const ImColor& v) { return (ImU32)v; }
    }

    template <class CA, class CB>
    inline void ShadeVertsLinearGradY(ImDrawList* dl, int vt_beg, int vt_end, CA ca, CB cb)
    {
        if (!dl || vt_beg >= vt_end) return;

        float y0 = FLT_MAX, y1 = -FLT_MAX;
        for (int i = vt_beg; i < vt_end; ++i)
        {
            const float y = dl->VtxBuffer[i].pos.y;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
        const float span = y1 - y0;
        if (span <= 0.0f) return;

        const ImVec4 a = ColorConvertU32ToFloat4(d3g::col(ca));
        const ImVec4 b = ColorConvertU32ToFloat4(d3g::col(cb));
        for (int i = vt_beg; i < vt_end; ++i)
        {
            ImDrawVert& v = dl->VtxBuffer[i];
            v.col = ColorConvertFloat4ToU32(ImLerp(a, b, (v.pos.y - y0) / span));
        }
    }

    template <class CA, class CB>
    inline void ShadeVertsLinearGradY(ImDrawList* dl, int vt_beg, int vt_end,
        const ImVec2& pa, const ImVec2& pb, CA ca, CB cb)
    {
        if (!dl || vt_beg >= vt_end) return;

        const float span = pb.y - pa.y;
        if (span == 0.0f) return;

        const ImVec4 a = ColorConvertU32ToFloat4(d3g::col(ca));
        const ImVec4 b = ColorConvertU32ToFloat4(d3g::col(cb));
        for (int i = vt_beg; i < vt_end; ++i)
        {
            ImDrawVert& v = dl->VtxBuffer[i];
            v.col = ColorConvertFloat4ToU32(ImLerp(a, b, (v.pos.y - pa.y) / span));
        }
    }
}

using ImGui::ShadeVertsLinearGradY;
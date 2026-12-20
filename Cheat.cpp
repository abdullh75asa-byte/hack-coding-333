// Cheat.cpp - Overlay system with NEW menu integration
#define IMGUI_DEFINE_MATH_OPERATORS
#include "Cheat.hpp"
#include "../Utils/Render/Interface.hpp"
#include "../Utils/Render/Overlay.hpp"
#include "Features/playernames.hpp"
#include "Features/player.hpp"
#include "Features/silent.hpp"
#include "Features/esp.hpp"
#include "Features/radar.hpp"
#include "Features/aim.hpp"
#include "Features/triggerbot.hpp"
#include "Features/combat_feedback.hpp"
#include "Features/aim_warning.hpp"
#include "config.hpp"
#include "Options.hpp"

// NEW MENU INCLUDES
#include "../../menu_new/interface/menu_i.h"
#include "../../menu_new/interface/elements_manager.h"
#include "../../menu_new/interface/pages.h"
#include "../../menu_new/helpers/widgets.h"
#include "../../menu_new/helpers/notify.h"

// ImGui backends
#include "../../thirdparty/imgui/backends/imgui_impl_win32.h"
#include "../../thirdparty/imgui/backends/imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

#include <fstream>
#include <thread>
#include <chrono>

static std::ofstream g_CheatLog;

void CheatLog(const char* msg)
{
    if (!g_CheatLog.is_open())
        g_CheatLog.open("cheat_debug.log", std::ios::out | std::ios::trunc);
    if (g_CheatLog.is_open())
    {
        g_CheatLog << msg << std::endl;
        g_CheatLog.flush();
    }
}

bool STATUS = true;

namespace Cheat
{
    void CloseLog()
    {
        if (g_CheatLog.is_open())
            g_CheatLog.close();
    }

    static bool g_CheatInitialized = false;
    static bool g_FeaturesStarted = false;
    static c_menu* g_Menu = nullptr;

    // ---- diagnostic HUD: live offset state, always drawn ----
    static void DrawDebugHud()
    {
        static int ticks = 0;
        static int entities = 0;

        if (++ticks % 60 == 0)
            entities = (int)C_Five.GetEntitiyList().size();

        char line1[256];
        snprintf(line1, sizeof(line1),
            "base=%llX build=%d world=%llX replay=%llX",
            (unsigned long long)C_Five.GetModuleBase(),
            C_Five.buildNumber,
            (unsigned long long)C_Five.World,
            (unsigned long long)C_Five.ReplayInterface);

        char line2[256];
        snprintf(line2, sizeof(line2),
            "vp=%llX cam=%llX hb=%llX ents=%d",
            (unsigned long long)C_Five.ViewPort,
            (unsigned long long)C_Five.Camera,
            (unsigned long long)C_Five.HandleBullet,
            entities);

        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled(ImVec2(8, 8), ImVec2(560, 52), IM_COL32(0, 0, 0, 140), 4.f);
        dl->AddText(ImVec2(14, 14), IM_COL32(0, 255, 120, 255), line1);
        dl->AddText(ImVec2(14, 30), IM_COL32(0, 255, 120, 255), line2);
    }

    // ---- menu binding watchdog ----
    static void WatchMenuBindings()
    {
        static bool last[4] = { false, false, false, false };
        static DWORD lastLog = 0;

        const bool now[4] = {
            g_Options.ESP.enable,
            g_Options.Aimbot.enable,
            g_Options.Silent.enable,
            g_Options.Triggerbot.enable
        };
        const char* names[4] = { "ESP", "Aimbot", "Silent", "Triggerbot" };

        for (int i = 0; i < 4; i++)
        {
            if (now[i] == last[i]) continue;
            last[i] = now[i];

            if (GetTickCount() - lastLog < 80) continue;
            lastLog = GetTickCount();

            char b[96];
            sprintf_s(b, "BIND %s = %s", names[i], now[i] ? "ON" : "OFF");
            CheatLog(b);
        }
    }

    void C_Start()
    {
        CheatLog("C_Start() called");

        g_Options.Exploit.rocket_boost = false;
        g_Options.Exploit.jump = false;
        g_Options.Exploit.parachute = false;

        CheatLog("Waiting for FiveM...");

        int  attempts = 0;
        bool notified = false;
        const int kMaxAttempts = 45;

        while (!C_Five.IsInitialized())
        {
            attempts++;

            if (attempts <= 3 || (attempts % 15) == 0)
            {
                char buf[80];
                snprintf(buf, sizeof(buf), "FiveM init attempt %d/%d", attempts, kMaxAttempts);
                CheatLog(buf);
            }

            C_Five.Initialize();

            if (C_Five.IsInitialized())
                break;

            if (attempts == 15 && !notified)
            {
                notified = true;
                CheatLog("still waiting for FiveM - is the game running and are you in a server?");
                MessageBoxA(nullptr,
                    "FiveM'e baglanilamadi.\n\nSunucuya girdiginden emin ol.\n"
                    "Hâlâ aranıyorsa beklemeden kal, program kendini kapatacak.",
                    "premium_menu", MB_OK | MB_ICONINFORMATION);
            }

            if (attempts >= kMaxAttempts)
            {
                CheatLog("FiveM not found after 90s - aborting");
                MessageBoxA(nullptr,
                    "FiveM bulunamadi (90 saniye).\n\n"
                    "- FiveM acik mi?\n"
                    "- Bir sunucuya girdin mi?\n"
                    "- FiveM guncelleme yaparken miydin?\n\n"
                    "Ayrinti: cheat_debug.log",
                    "premium_menu", MB_OK | MB_ICONERROR);
                Cheat::CloseLog();
                return;
            }

            std::this_thread::sleep_for(std::chrono::seconds(2));
        }

        CheatLog("FiveM initialized!");

        {
            char b[320];
            snprintf(b, sizeof(b),
                "OFFSETS base=%llX build=%d world=%llX replay=%llX vp=%llX cam=%llX hb=%llX",
                (unsigned long long)C_Five.GetModuleBase(), C_Five.buildNumber,
                (unsigned long long)C_Five.World, (unsigned long long)C_Five.ReplayInterface,
                (unsigned long long)C_Five.ViewPort, (unsigned long long)C_Five.Camera,
                (unsigned long long)C_Five.HandleBullet);
            CheatLog(b);
        }

        CheatLog("Setting up overlay...");
        M_base::Overlay::Setup(C_Five.GetPid());
        CheatLog("Overlay setup done, initializing...");
        M_base::Overlay::Initialize();
        CheatLog("Overlay initialized!");

        CheatLog("Starting feature threads...");

        std::thread([&]() { Cheat::Silent::run(); }).detach();
        CheatLog("Silent thread started!");

        std::thread([&]() { Cheat::Aim::run(); }).detach();
        CheatLog("Aim thread started!");

        std::thread([&]() { Cheat::Triggerbot::run(); }).detach();
        CheatLog("Triggerbot thread started!");

        Cheat::PlayerNames::Initialize();
        Cheat::PlayerNames::StartUpdateThread();
        CheatLog("PlayerNames initialized!");

        Cheat::Player::StartFeatureThreads();
        CheatLog("Player feature threads started!");

        CheatLog("CombatFeedback hitlog thread started!");
        CheatLog("AimWarning thread started!");

        g_FeaturesStarted = true;
        CheatLog("All feature threads started!");

        if (M_base::Overlay::IsInitialized())
        {
            CheatLog("Creating ImGui context...");
            ImGui::CreateContext();
            CheatLog("ImGui context created!");

            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = NULL;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

            CheatLog("Initializing ImGui Win32 backend...");
            ImGui_ImplWin32_Init(M_base::Overlay::GetOverlayWindow());
            CheatLog("Win32 backend initialized!");

            CheatLog("Initializing ImGui DX11 backend...");
            ImGui_ImplDX11_Init(M_base::Overlay::dxGetDevice(), M_base::Overlay::dxGetDeviceContext());
            CheatLog("DX11 backend initialized!");

            CheatLog("Creating NEW menu...");
            g_Menu = create_menu();
            g_Menu->setup_data(M_base::Overlay::dxGetDevice());
            g_Menu->setup_imgui();
            CheatLog("NEW menu created!");

            MGR->esp_p = true;

            MGR->add_tab("Aim Assist", "aim");
            MGR->add_subtab("Aim Bot", pages::aimbot);
            MGR->add_subtab("Silent Aim", pages::silent);
            MGR->add_subtab("Trigger Bot", pages::trigger);

            MGR->add_tab("Visuals", "eye");
            MGR->add_subtab("Visuals", pages::visuals);
            MGR->add_subtab("Colors", pages::visuals_colors);
            MGR->add_subtab("Friends", pages::visuals_friends);

            MGR->add_tab("Player", "player");
            MGR->add_subtab("General", pages::player_general);
            MGR->add_subtab("Other", pages::player_freecam);
            MGR->add_subtab("Players", pages::player_players);

            MGR->add_tab("Vehicle", "car");
            MGR->add_subtab("Vehicle", pages::vehicle);
            MGR->add_subtab("Repair", pages::vehicle_repair);
            MGR->add_subtab("Vehicles", pages::vehicle_vehicles);

            MGR->add_tab("Weapon", "weapon");
            MGR->add_subtab("Modifiers", pages::weapon_modifiers);
            MGR->add_subtab("Weapon", pages::weapon_weapon);

            MGR->add_tab("Radar", "radar");
            MGR->add_subtab("Radar", pages::radar);
            MGR->add_subtab("Colors", pages::radar_colors);
            MGR->add_subtab("Around", pages::radar_around);

            MGR->add_tab("Settings", "settings");
            MGR->add_subtab("Settings", pages::settings);
            MGR->add_subtab("Config", pages::settings_config);

            CheatLog("Menu tabs configured!");

            M_base::Overlay::SetupWindowProcHook([](HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
                return ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
                });

            SetWindowLong(M_base::Overlay::GetOverlayWindow(), GWL_EXSTYLE,
                WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED);

            g_CheatInitialized = true;
            CheatLog("Entering main render loop...");

            MSG Message;
            ZeroMemory(&Message, sizeof(Message));
            int frameCount = 0;
            bool menuVisible = true;

            while (Message.message != WM_QUIT)
            {
                frameCount++;
                if (frameCount <= 5) {
                    char buf[64];
                    sprintf_s(buf, "Frame %d start", frameCount);
                    CheatLog(buf);
                }

                ImColor silentfovcolor(g_Options.Silent.SilentFovColor[0], g_Options.Silent.SilentFovColor[1], g_Options.Silent.SilentFovColor[2], g_Options.Silent.SilentFovColor[3]);
                ImColor aimfovcolor(g_Options.Aimbot.AimbotFovColor[0], g_Options.Aimbot.AimbotFovColor[1], g_Options.Aimbot.AimbotFovColor[2], g_Options.Aimbot.AimbotFovColor[3]);

                while (::PeekMessage(&Message, nullptr, 0U, 0U, PM_REMOVE))
                {
                    ::TranslateMessage(&Message);
                    ::DispatchMessage(&Message);
                    if (Message.message == WM_QUIT)
                        break;
                }

                {
                    static bool menuKeyWasDown = false;
                    bool insDown = (GetAsyncKeyState(g_Options.General.MenuKey) & 0x8000) != 0;
                    bool delDown = (GetAsyncKeyState(VK_DELETE) & 0x8000) != 0;
                    bool anyDown = insDown || delDown;
                    if (anyDown && !menuKeyWasDown && (!g_Menu || g_Menu->splash_finished())) {
                        menuVisible = !menuVisible;
                        CheatLog(menuVisible ? "Menu shown (toggle key)" : "Menu hidden (toggle key)");

                        if (menuVisible) {
                            SetWindowLong(M_base::Overlay::GetOverlayWindow(), GWL_EXSTYLE,
                                WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED);
                            SetForegroundWindow(M_base::Overlay::GetOverlayWindow());
                        }
                        else {
                            SetWindowLong(M_base::Overlay::GetOverlayWindow(), GWL_EXSTYLE,
                                WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_LAYERED);
                            if (M_base::Overlay::GetTargetWindow())
                                SetForegroundWindow(M_base::Overlay::GetTargetWindow());
                        }
                    }
                    menuKeyWasDown = anyDown;
                }

                ImGui::GetIO().MouseDrawCursor = menuVisible;

                static bool streamon = false;
                if (g_Options.General.StreamProof != streamon)
                {
                    streamon = g_Options.General.StreamProof;
                    SetWindowDisplayAffinity(M_base::Overlay::GetOverlayWindow(), streamon ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
                }

                M_base::Overlay::UpdateWindowPos();

                ImGui_ImplDX11_NewFrame();
                ImGui_ImplWin32_NewFrame();
                ImGui::NewFrame();

                C_Five.UpdateEntityList();
                C_Five.CacheW2S();

                if (!STATUS)
                    exit(0);
                else
                {
                    static bool shouldDrawOverlay = true;
                    static auto lastFocusCheck = std::chrono::steady_clock::now();

                    if (g_Options.General.HideOnAltTab)
                    {
                        auto now = std::chrono::steady_clock::now();
                        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastFocusCheck).count() > 100)
                        {
                            HWND foregroundWindow = GetForegroundWindow();
                            HWND fivemHwnd = M_base::Overlay::GetTargetWindow();
                            HWND overlayHwnd = M_base::Overlay::GetOverlayWindow();
                            shouldDrawOverlay = (foregroundWindow == fivemHwnd || foregroundWindow == overlayHwnd);
                            lastFocusCheck = now;
                        }
                    }
                    else
                    {
                        shouldDrawOverlay = true;
                    }

                    if (menuVisible)
                    {
                        if (frameCount <= 5) CheatLog("Drawing NEW menu...");
                        g_Menu->draw();
                        g_Menu->end();
                        if (frameCount <= 5) CheatLog("NEW menu drawn!");

                        if (MGR->close_requested)
                        {
                            CheatLog("Close requested via menu");
                            g_Options.General.ShutDown = true;
                            std::this_thread::sleep_for(std::chrono::milliseconds(1200));
                            PostQuitMessage(0);
                            break;
                        }
                    }

                    if (g_Menu)
                        g_Menu->watermark();

                    notify::watch();
                    notify::draw();

                    DrawDebugHud();
                    WatchMenuBindings();

                    {
                        if (C_Five.ServerACReady())
                        {
                            std::vector<std::string> acs = C_Five.GetServerACs();
                            std::string names;
                            for (auto& a : acs)
                            {
                                if (a == "FeloxAC" || a == "WaveShield" || a == "FiveGuard" ||
                                    a == "WardenAC" || a == "0T_AC" || a == "SniffAC")
                                {
                                    if (!names.empty()) names += ", ";
                                    names += a;
                                }
                            }
                            std::string key = std::to_string(acs.size()) + "|" + names;
                            static std::string lastKey;
                            if (!names.empty() && key != lastKey)
                            {
                                lastKey = key;
                                notify::push("Hard AC detected: " + names + " - consider Felox Safe!", false);
                                CheatLog(("Hard AC warning shown: " + names).c_str());
                            }
                            else if (names.empty())
                            {
                                lastKey.clear();
                            }
                        }
                    }

                    if (shouldDrawOverlay)
                    {
                        Cheat::ESP::run();
                        Cheat::ESP::DrawActiveFeatures();
                        Cheat::ESP::DrawDamageHitmarker();
                        Cheat::Radar::run();

                        if (g_Options.Silent.drawFov && g_Options.Silent.enable)
                            ImGui::GetBackgroundDrawList()->AddCircle(ImVec2((float)(GetSystemMetrics(SM_CXSCREEN)) / 2, (float)(GetSystemMetrics(SM_CYSCREEN)) / 2), (float)g_Options.Silent.fov, silentfovcolor, 500, 1.5f);

                        if (g_Options.Aimbot.drawFov && g_Options.Aimbot.enable)
                            ImGui::GetBackgroundDrawList()->AddCircle(ImVec2((float)(GetSystemMetrics(SM_CXSCREEN)) / 2, (float)(GetSystemMetrics(SM_CYSCREEN)) / 2), (float)g_Options.Aimbot.fov, aimfovcolor, 500, 1.5f);

                        if (g_Options.Silent.enable && g_Options.Silent.showLockedBone && Cheat::Silent::HasCurrentTarget())
                        {
                            Vector3D targetPos = Cheat::Silent::GetCurrentTargetPos();
                            ImVec2 screenPos = C_Five.WorldToScreen(targetPos);
                            if (screenPos.x > 0 && screenPos.y > 0 && screenPos.x < ImGui::GetIO().DisplaySize.x && screenPos.y < ImGui::GetIO().DisplaySize.y)
                            {
                                ImColor whiteColor(1.0f, 1.0f, 1.0f, 1.0f);
                                ImGui::GetBackgroundDrawList()->AddCircleFilled(screenPos, 4.0f, ImColor(0, 0, 0, 160), 24);
                                ImGui::GetBackgroundDrawList()->AddCircleFilled(screenPos, 3.0f, whiteColor, 24);
                            }
                        }
                    }
                }

                if (frameCount <= 5) CheatLog("Before EndFrame...");
                ImGui::EndFrame();
                ImGui::Render();

                if (frameCount <= 5) CheatLog("Before dxRefresh...");
                M_base::Overlay::dxRefresh();
                if (frameCount <= 5) CheatLog("Before RenderDrawData...");
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
                if (frameCount <= 5) CheatLog("Before Present...");
                M_base::Overlay::dxGetSwapChain()->Present(1, 0);
                if (frameCount <= 5) CheatLog("Frame complete!");

                if (g_Options.General.ShutDown)
                {
                    CheatLog("Shutdown requested");
                    break;
                }

                if (g_Options.General.ThreadDelay > 0.1f)
                    std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(g_Options.General.ThreadDelay));
            }

            CheatLog("Exiting render loop");
        }
    }

    void C_Stop()
    {
        if (!g_Options.General.ShutDown)
            return;

        CheatLog("Stopping cheat...");

        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();

        M_base::Overlay::ShutDown();
        M_base::Overlay::dxShutDown();
        M_base::mem::DetachProcess();

        g_CheatInitialized = false;
        g_FeaturesStarted = false;

        CheatLog("Cheat stopped");
    }

    bool IsReady()
    {
        return g_CheatInitialized && C_Five.IsInitialized();
    }
}
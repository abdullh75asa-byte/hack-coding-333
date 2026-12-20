// language: C++, file: winmain.cpp — entry point
#include <windows.h>
#include "Cheat.hpp"

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    Cheat::C_Start();
    return 0;
}
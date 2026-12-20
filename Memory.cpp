#include "Memory.hpp"
#include "../Render/kaanlar.h"

// ============================================================
//  NT-API memory path (bypasses user-mode RPM/WPM hooks)
// ============================================================
typedef LONG NTSTATUS_T;
typedef NTSTATUS_T(NTAPI* pNtReadVirtualMemory)(HANDLE, PVOID, PVOID, SIZE_T, PSIZE_T);
typedef NTSTATUS_T(NTAPI* pNtWriteVirtualMemory)(HANDLE, PVOID, PVOID, SIZE_T, PSIZE_T);
typedef NTSTATUS_T(NTAPI* pRtlAdjustPrivilege)(ULONG, BOOLEAN, BOOLEAN, PBOOLEAN);

static pNtReadVirtualMemory  fnNtRead = nullptr;
static pNtWriteVirtualMemory fnNtWrite = nullptr;
static bool ntApiResolved = false;

static void ResolveNtApi()
{
	if (ntApiResolved) return;
	ntApiResolved = true;
	HMODULE hNtdll = GetModuleHandleA("ntdll.dll");
	if (!hNtdll) return;
	fnNtRead = (pNtReadVirtualMemory)GetProcAddress(hNtdll, "NtReadVirtualMemory");
	fnNtWrite = (pNtWriteVirtualMemory)GetProcAddress(hNtdll, "NtWriteVirtualMemory");
}

static void EnableDebugPrivilege()
{
	HMODULE hNtdll = GetModuleHandleA("ntdll.dll");
	if (!hNtdll) return;
	auto RtlAdjustPrivilege = (pRtlAdjustPrivilege)GetProcAddress(hNtdll, "RtlAdjustPrivilege");
	if (!RtlAdjustPrivilege) return;
	BOOLEAN old = FALSE;
	RtlAdjustPrivilege(20 /*SeDebugPrivilege*/, TRUE, FALSE, &old);
}

struct TGetWindowHandleData
{
	DWORD Pid;
	std::wstring WindowName;
	HWND hWnd;
};

HANDLE AttachedProcessHandle;
DWORD AttachedProcessPid;

BOOL CALLBACK EnumWindowsCallback(HWND Handle, LPARAM lParam)
{
	TGetWindowHandleData& Data = *(TGetWindowHandleData*)lParam;

	if (Data.Pid == 0)
	{
		int Length = GetWindowTextLengthW(Handle);
		if (Length == 0) return true;

		std::wstring Buffer(Length + 1, L'\0');
		GetWindowTextW(Handle, &Buffer[0], Length + 1);
		if (Data.WindowName != Buffer) return true;

		Data.hWnd = Handle;
		return false;
	}
	else
	{
		DWORD Pid;
		SafeCall(GetWindowThreadProcessId)(Handle, &Pid);
		if (Data.Pid != Pid) return true;

		Data.hWnd = Handle;
		return false;
	}
}

namespace M_base
{
	HWND mem::GetWindowHandleByPID(int Pid)
	{
		TGetWindowHandleData HandleData;
		HandleData.Pid = Pid;
		HandleData.WindowName = xorstr_(L"");
		HandleData.hWnd = NULL;

		SafeCall(EnumWindows)(EnumWindowsCallback, (LPARAM)&HandleData);
		return HandleData.hWnd;
	}

	HWND mem::GetWindowHandleByName(std::wstring WindowName)
	{
		TGetWindowHandleData HandleData;
		HandleData.Pid = 0;
		HandleData.WindowName = WindowName;
		HandleData.hWnd = NULL;

		SafeCall(EnumWindows)(EnumWindowsCallback, (LPARAM)&HandleData);
		return HandleData.hWnd;
	}

	DWORD mem::GetProcessPidByName(std::wstring ProcessName)
	{
		HANDLE hSnapshot = SafeCall(CreateToolhelp32Snapshot)(TH32CS_SNAPPROCESS, 0);
		if (!hSnapshot || hSnapshot == INVALID_HANDLE_VALUE || hSnapshot == ((HANDLE)(LONG_PTR)ERROR_BAD_LENGTH))
			return 0;

		DWORD Pid = 0;
		PROCESSENTRY32 ProcessEntry;
		ProcessEntry.dwSize = sizeof(ProcessEntry);
		if (SafeCall(Process32First)(hSnapshot, &ProcessEntry))
		{
			while (_stricmp(ProcessEntry.szExeFile, std::string(ProcessName.begin(), ProcessName.end()).c_str()))
			{
				if (!SafeCall(Process32Next)(hSnapshot, &ProcessEntry))
				{
					SafeCall(CloseHandle)(hSnapshot);
					return 0;
				}
			}
			Pid = ProcessEntry.th32ProcessID;
		}

		SafeCall(CloseHandle)(hSnapshot);
		return Pid;
	}

	uint64_t mem::GetModuleBaseByName(DWORD Pid, std::wstring ModuleName)
	{
		HANDLE hSnapshot = SafeCall(CreateToolhelp32Snapshot)(TH32CS_SNAPMODULE, Pid);
		if (!hSnapshot || hSnapshot == INVALID_HANDLE_VALUE || hSnapshot == ((HANDLE)(LONG_PTR)ERROR_BAD_LENGTH))
			return 0;

		uint64_t ModuleBase = 0;
		MODULEENTRY32 ModuleEntry;
		ModuleEntry.dwSize = sizeof(ModuleEntry);
		if (SafeCall(Module32First)(hSnapshot, &ModuleEntry))
		{
			const std::string want(ModuleName.begin(), ModuleName.end());
			while (_stricmp(ModuleEntry.szModule, want.c_str()))
			{
				if (!SafeCall(Module32Next)(hSnapshot, &ModuleEntry))
				{
					SafeCall(CloseHandle)(hSnapshot);
					return 0;
				}
			}
			ModuleBase = (uint64_t)ModuleEntry.modBaseAddr;
		}

		SafeCall(CloseHandle)(hSnapshot);
		return ModuleBase;
	}

	size_t mem::GetModuleSizeByName(DWORD Pid, std::wstring ModuleName)
	{
		HANDLE hSnapshot = SafeCall(CreateToolhelp32Snapshot)(TH32CS_SNAPMODULE, Pid);
		if (!hSnapshot || hSnapshot == INVALID_HANDLE_VALUE || hSnapshot == ((HANDLE)(LONG_PTR)ERROR_BAD_LENGTH))
			return 0;

		size_t Size = 0;
		MODULEENTRY32 ModuleEntry;
		ModuleEntry.dwSize = sizeof(ModuleEntry);
		if (SafeCall(Module32First)(hSnapshot, &ModuleEntry))
		{
			const std::string want(ModuleName.begin(), ModuleName.end());
			while (_stricmp(ModuleEntry.szModule, want.c_str()))
			{
				if (!SafeCall(Module32Next)(hSnapshot, &ModuleEntry))
				{
					SafeCall(CloseHandle)(hSnapshot);
					return 0;
				}
			}
			Size = ModuleEntry.modBaseSize;
		}

		SafeCall(CloseHandle)(hSnapshot);
		return Size;
	}

	// NOTE: GetRealModuleSize lives in Memory.hpp (inline) - do not redefine it here.

	void mem::AttachProces(DWORD Pid)
	{
		if (!Pid) return;

		if (AttachedProcessHandle)
		{
			SafeCall(CloseHandle)(AttachedProcessHandle);
			AttachedProcessHandle = nullptr;
		}

		EnableDebugPrivilege();

		const DWORD wanted = PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION;
		AttachedProcessHandle = OpenProcess(wanted, FALSE, Pid);
		if (!AttachedProcessHandle)
			AttachedProcessHandle = OpenProcess(PROCESS_ALL_ACCESS, FALSE, Pid);

		AttachedProcessPid = AttachedProcessHandle ? Pid : 0;
	}

	HANDLE mem::GetAttachedHandle() { return AttachedProcessHandle; }

	void mem::DetachProcess()
	{
		if (AttachedProcessHandle) SafeCall(CloseHandle)(AttachedProcessHandle);
		AttachedProcessHandle = nullptr;
		AttachedProcessPid = 0x0;
	}

	bool mem::ReadProcessMemoryImpl(uint64_t ReadAddress, LPVOID Read, SIZE_T Size)
	{
		if (!Read || Size == 0 || ReadAddress < 0x1000) return false;
		if (!AttachedProcessHandle || !AttachedProcessPid) return false;

		if (ReadProcessMemory(AttachedProcessHandle, (LPCVOID)ReadAddress, Read, Size, nullptr))
			return true;

		ResolveNtApi();
		if (fnNtRead)
		{
			SIZE_T got = 0;
			if (fnNtRead(AttachedProcessHandle, (PVOID)ReadAddress, Read, Size, &got) >= 0 && got == Size)
				return true;
		}

		memset(Read, 0, Size);
		return false;
	}

	bool mem::WriteProcessMemoryImpl(uint64_t WriteAddress, LPVOID Value, SIZE_T Size)
	{
		if (!Value || Size == 0 || WriteAddress < 0x1000) return false;
		if (!AttachedProcessHandle || !AttachedProcessPid) return false;

		if (WriteProcessMemory(AttachedProcessHandle, (LPVOID)WriteAddress, Value, Size, nullptr))
			return true;

		ResolveNtApi();
		if (fnNtWrite)
		{
			SIZE_T wrote = 0;
			if (fnNtWrite(AttachedProcessHandle, (PVOID)WriteAddress, Value, Size, &wrote) >= 0 && wrote == Size)
				return true;
		}

		return false;
	}

	// ============================================================
	//  Signature scan - full module, tail included
	// ============================================================
	uintptr_t mem::FindSignature(const std::vector<uint8_t>& sig, uint64_t modBase, uint32_t modSize)
	{
		if (!modBase || modSize == 0 || sig.empty()) return 0;

		const uint32_t CHUNK = 0x40000;
		const uint32_t OVER = 64;
		std::vector<uint8_t> buf(CHUNK + OVER);

		for (uint64_t off = 0; off < modSize; off += CHUNK)
		{
			const uint64_t remaining = modSize - off;
			const uint32_t want = (uint32_t)((remaining > (CHUNK + OVER)) ? (CHUNK + OVER) : remaining);

			SIZE_T got = 0;
			if (!ReadProcessMemory(AttachedProcessHandle, (LPCVOID)(modBase + off), buf.data(), want, &got))
				continue;
			if (got < sig.size()) continue;

			const size_t last = got - sig.size();
			for (size_t i = 0; i <= last; i++)
			{
				bool ok = true;
				for (size_t j = 0; j < sig.size(); j++)
				{
					if (sig[j] == 0x00) continue;
					if (buf[i + j] != sig[j]) { ok = false; break; }
				}
				if (ok) return modBase + off + i;
			}
		}
		return 0;
	}

	uint64_t mem::ResolveRIPRel(uint64_t instrAddr, int opcodeLen)
	{
		if (!instrAddr) return 0;
		int32_t disp = 0;
		if (!ReadProcessMemory(AttachedProcessHandle, (LPCVOID)(instrAddr + opcodeLen), &disp, 4, nullptr))
			return 0;
		return instrAddr + opcodeLen + 4 + disp;
	}

	std::string mem::ReadProcessMemoryString(uint64_t ReadAddress, SIZE_T StringSize)
	{
		const int BufferSize = 256;
		char Buffer[BufferSize];
		memset(Buffer, 0, BufferSize);

		int BytesRead = 0;
		while (BytesRead < BufferSize - 1 && BytesRead < StringSize)
		{
			char Character = 0;
			if (!ReadProcessMemoryImpl(ReadAddress + BytesRead, &Character, sizeof(char)))
				break;
			Buffer[BytesRead] = Character;
			if (Character == '\0') break;
			BytesRead++;
		}

		return std::string(Buffer);
	}
}
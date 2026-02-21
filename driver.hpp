#pragma once
/*
 * driver.hpp - Driver communication via hooked dxgkrnl function
 *
 * Uses NtQueryCompositionSurfaceStatistics (hooked in dxgkrnl.sys)
 * to send commands to the kernel driver.
 */

#include <Windows.h>
#include <winternl.h>
#include <TlHelp32.h>
#include <string>
#include <vector>
#include "shared.h"

/* ── NtQueryCompositionSurfaceStatistics ─────────────────────────── */

typedef NTSTATUS(NTAPI* fn_NtQueryCompositionSurfaceStatistics)(PVOID);

class DriverComm {
private:
    fn_NtQueryCompositionSurfaceStatistics pNtQuery = nullptr;
    bool connected = false;

    bool SendRequest(REQUEST_DATA* req) {
        if (!pNtQuery) return false;
        req->magic = REQUEST_MAGIC;
        __try {
            pNtQuery(req);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return true;
    }

public:
    bool Init() {
        HMODULE hWin32u = LoadLibraryA("win32u.dll");
        if (!hWin32u) return false;

        pNtQuery = (fn_NtQueryCompositionSurfaceStatistics)
            GetProcAddress(hWin32u, "NtQueryCompositionSurfaceStatistics");
        if (!pNtQuery) return false;

        /* Ping to verify hook is active */
        REQUEST_DATA req = { 0 };
        req.command = CMD_PING;
        req.magic = REQUEST_MAGIC;
        if (!SendRequest(&req)) return false;

        connected = (req.result == 0x50544548 || req.result == 0x4B524E4C);
        return connected;
    }

    bool IsConnected() const { return connected; }

    bool ReadMemory(DWORD pid, uintptr_t address, void* buffer, size_t size) {
        REQUEST_DATA req = { 0 };
        req.command = CMD_READ;
        req.pid = pid;
        req.address = address;
        req.buffer = (unsigned __int64)buffer;
        req.size = size;
        return SendRequest(&req) && req.result;
    }

    bool WriteMemory(DWORD pid, uintptr_t address, void* buffer, size_t size) {
        REQUEST_DATA req = { 0 };
        req.command = CMD_WRITE;
        req.pid = pid;
        req.address = address;
        req.buffer = (unsigned __int64)buffer;
        req.size = size;
        return SendRequest(&req) && req.result;
    }

    uintptr_t GetModuleBase(DWORD pid, const wchar_t* moduleName) {
        REQUEST_DATA req = { 0 };
        req.command = CMD_MODULE_BASE;
        req.pid = pid;
        wcsncpy_s(req.module_name, 64, moduleName, _TRUNCATE);
        SendRequest(&req);
        return (uintptr_t)req.result;
    }

    uintptr_t AllocMemory(DWORD pid, size_t size, DWORD protect) {
        REQUEST_DATA req = { 0 };
        req.command = CMD_ALLOC;
        req.pid = pid;
        req.size = size;
        req.protect = protect;
        SendRequest(&req);
        return (uintptr_t)req.result;
    }

    void FreeMemory(DWORD pid, uintptr_t address) {
        REQUEST_DATA req = { 0 };
        req.command = CMD_FREE;
        req.pid = pid;
        req.result = address;
        SendRequest(&req);
    }

    void ProtectMemory(DWORD pid, uintptr_t address, size_t size, DWORD protect) {
        REQUEST_DATA req = { 0 };
        req.command = CMD_PROTECT;
        req.pid = pid;
        req.address = address;
        req.size = size;
        req.protect = protect;
        SendRequest(&req);
    }

    /* ── Templated helpers ───────────────────────────────────────── */

    template<typename T>
    T Read(DWORD pid, uintptr_t address) {
        T value{};
        ReadMemory(pid, address, &value, sizeof(T));
        return value;
    }

    template<typename T>
    bool Write(DWORD pid, uintptr_t address, const T& value) {
        return WriteMemory(pid, address, (void*)&value, sizeof(T));
    }
};

namespace drv {
	INT32 procid;
	auto Base = 0;
    DriverComm* driver = nullptr;

	bool Init(bool EAC = false) {
        driver = new DriverComm();
        if (!driver->Init()) {
            delete driver;
            driver = nullptr;
			return false;
		}
		return true;
	}

    void ReadPhys(PVOID address, PVOID buffer, DWORD size) {
        if (!driver || !procid) return;
        driver->ReadMemory(procid, (uintptr_t)address, buffer, size);
	}

    void WritePhys(PVOID address, PVOID buffer, DWORD size) {
        if (!driver || !procid) return;
        driver->WriteMemory(procid, (uintptr_t)address, buffer, size);
	}

    uintptr_t GetBase() {
        if (!driver || !procid) return 0;
        // Get base address of the main process module
        return driver->GetModuleBase(procid, L"RustClient.exe");
	}

    inline INT32 FindProcess(LPCTSTR process_name) {
		PROCESSENTRY32 pt;
		HANDLE hsnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		pt.dwSize = sizeof(PROCESSENTRY32);
		if (Process32First(hsnap, &pt)) {
			do {
                if (!lstrcmpi(pt.szExeFile, process_name)) {
					CloseHandle(hsnap);
					procid = pt.th32ProcessID;
					return pt.th32ProcessID;
				}
			} while (Process32Next(hsnap, &pt));
		}
		CloseHandle(hsnap);
		return procid;
	}

    inline std::uintptr_t get_module(const wchar_t* name) {
        if (!driver || !procid) return 0;
        return driver->GetModuleBase(procid, name);
		}
}

template <typename T>
inline T read(uint64_t address)
{
	T buffer{ };
	drv::ReadPhys((PVOID)address, &buffer, sizeof(T));
	return buffer;
}

template <typename T>
inline T write(uint64_t address, T buffer)
{
	drv::WritePhys((PVOID)address, &buffer, sizeof(T));
	return buffer;
}

struct UnityStrBuff {
	char buffer[128];
};

template <typename T>
inline T tRead(uint64_t address) {
	T buffer{};
	drv::ReadPhys((PVOID)address, &buffer, sizeof(T));
	return buffer;
}

template<typename T>
T tWrite(uint64_t address, T buffer) {
	drv::WritePhys((PVOID)address, &buffer, sizeof(T));
	return buffer;
}

template<typename Type>
inline Type ReadChain(const std::uint64_t& Address, std::vector<std::uint64_t> Offsets)
{
	std::uint64_t Value = Address;
	for (int i = 0; i < Offsets.size() - 1; i++)
		Value = tRead<std::uint64_t>(Value + Offsets[i]);
	return tRead<Type>(Value + Offsets.back());
}

template <typename T>
inline T readchain(uint64_t address, std::vector<uint64_t> chain)
{
	uint64_t cur_read = address;
	for (size_t i = 0; i < chain.size() - 1; ++i)
	{
		cur_read = read<uint64_t>(cur_read + chain[i]);
		if (!cur_read)
			return T();
	}
	return read<T>(cur_read + chain.back());
}

std::string readstring(uint64_t Address)
{
	std::unique_ptr<char[]> buffer(new char[64]);
	drv::ReadPhys((PVOID)Address, buffer.get(), 64);
	return buffer.get();
}

std::string read_wstr(uintptr_t address)
{
	wchar_t buffer[1024];
	drv::ReadPhys(reinterpret_cast<PVOID>(address), buffer, sizeof(buffer));
	buffer[1023] = L'\0';

	std::wstring wstr(buffer);
	for (auto& ch : wstr)
		if (ch < 32 || ch > 126)
			ch = L'?';

	return std::string(wstr.begin(), wstr.end());
}

std::string ReadChar(uint64_t addr) {
	std::string str = read<UnityStrBuff>(addr).buffer;
	if (!str.empty())
		return str;
	return "31";
}
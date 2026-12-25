#include "Watch.h"

#include <atomic>

#include <Windows.h>
#include <TlHelp32.h>

#undef GetObject

namespace Watch
{
	namespace
	{
		constexpr int kDeep = 40, kAfter = 8;  // seconds
		std::atomic<std::uint32_t> beats = 0, mainThread = 0;
		std::atomic<bool>          off = false;

		// Nothing here may allocate or log: the thread stands still and may hold any lock.
		int Walk(HANDLE a_thread, std::uintptr_t* a_out)
		{
			int n = 0;
			if (SuspendThread(a_thread) == static_cast<DWORD>(-1)) return 0;
			alignas(16) CONTEXT c{};
			c.ContextFlags = CONTEXT_FULL;
			if (GetThreadContext(a_thread, &c)) {
				__try {
					while (n < kDeep && c.Rip) {
						a_out[n++] = c.Rip;
						DWORD64 base = 0;
						if (auto* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr)) {
							void*   data = nullptr;
							DWORD64 frame = 0;
							RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
						} else {
							c.Rip = *reinterpret_cast<const DWORD64*>(c.Rsp), c.Rsp += 8;
						}
					}
				} __except (EXCEPTION_EXECUTE_HANDLER) {
				}
			}
			ResumeThread(a_thread);
			return n;
		}

		// The game's own Lock is `add rcx, where; jmp EnterCriticalSection`: that says where the lock is, in every version.
		CRITICAL_SECTION* LockOf(RE::BSGraphics::Renderer* a_renderer)
		{
			static const std::uint32_t where = [] {
				const REL::Relocation<const std::uint8_t*> code{ RELOCATION_ID(75458, 77243) };
				const auto*                                c = code.get();
				std::uint32_t                              at = 0;
				if (c[0] == 0x48 && c[1] == 0x81 && c[2] == 0xC1) std::memcpy(&at, c + 3, 4);
				if (at < 0x1000 || at > 0x8000 || at % 8) at = 0, logger::warn("the renderer's lock isn't where it's expected");
				return at;
			}();
			return where ? reinterpret_cast<CRITICAL_SECTION*>(reinterpret_cast<std::uintptr_t>(a_renderer) + where) : nullptr;
		}

		std::string Name(std::uintptr_t a_at)
		{
			HMODULE module = nullptr;
			wchar_t path[MAX_PATH]{};
			if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(a_at), &module) || !GetModuleFileNameW(module, path, MAX_PATH)) return std::format("?{:X}", a_at);
			std::string name;
			for (const wchar_t c : std::filesystem::path(path).filename().wstring()) name += c < 128 ? static_cast<char>(c) : '?';
			return std::format("{}+{:X}", name, a_at - reinterpret_cast<std::uintptr_t>(module));
		}

		std::string Stack(DWORD a_id)
		{
			std::uintptr_t at[kDeep]{};
			int            n = 0;
			if (const HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, a_id)) n = Walk(t, at), CloseHandle(t);
			std::string s;
			for (int k = 0; k < n; ++k) s += (k ? " < " : "") + Name(at[k]);
			return s;
		}

		void Report()
		{
			const DWORD id = mainThread;
			DWORD       front = 0;
			GetWindowThreadProcessId(GetForegroundWindow(), &front);
			logger::warn("the game has stood still for {} seconds{}. Where it is:", kAfter, front == GetCurrentProcessId() ? "" : " (its window isn't in front, that may be why)");
			for (int k = 0; k < 3; ++k) {
				logger::warn("main {}: {}", k, Stack(id));
				std::this_thread::sleep_for(200ms);
			}
			auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
			if (const auto* lock = renderer ? LockOf(renderer) : nullptr) logger::warn("main thread {}, renderer lock held by {}", id, static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(lock->OwningThread)));
			std::vector<DWORD> others;
			if (const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); all != INVALID_HANDLE_VALUE) {
				THREADENTRY32 e{ sizeof(e) };
				for (BOOL more = Thread32First(all, &e); more; more = Thread32Next(all, &e)) {
					if (e.th32OwnerProcessID == GetCurrentProcessId() && e.th32ThreadID != id && e.th32ThreadID != GetCurrentThreadId()) others.push_back(e.th32ThreadID);
				}
				CloseHandle(all);
			}
			for (const DWORD t : others) {
				if (const auto s = Stack(t); s.contains("Skyrim") || s.contains("NGSHelmet")) logger::warn("thread {}: {}", t, s);
			}
			logger::warn("that's all of it");
		}
	}

	void Beat(bool a_off)
	{
		if (!mainThread) mainThread = GetCurrentThreadId();
		off = a_off, ++beats;
	}

	bool TryLock(RE::BSGraphics::Renderer* a_renderer)
	{
		auto* lock = LockOf(a_renderer);
		if (!lock) return a_renderer->Lock(), true;
		if (TryEnterCriticalSection(lock)) return true;
		static int told = 0;
		if (told < 3) ++told, logger::info("the renderer is busy on thread {}, thread {} goes on without it", static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(lock->OwningThread)), GetCurrentThreadId());
		return false;
	}

	bool Wine()
	{
		const auto nt = GetModuleHandleW(L"ntdll.dll");
		return nt && GetProcAddress(nt, "wine_get_version");
	}

	void Start()
	{
		std::thread([] {
			std::uint32_t last = 0;
			int           still = 0;
			for (int told = 0; told < 3;) {
				std::this_thread::sleep_for(1s);
				const std::uint32_t now = beats;
				still = now == last && now && off ? still + 1 : 0, last = now;
				if (still == kAfter) Report(), ++told;
			}
		}).detach();
	}
}

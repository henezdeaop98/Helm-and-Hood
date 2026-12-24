#include "Menu.h"

#include "Session.h"
#include "Settings.h"

#include <Windows.h>

namespace Menu
{
	namespace
	{
		// What we use of the framework's library, found by name when the game runs.
		struct Vec2 { float x = 0, y = 0; };
		struct Window { std::atomic<bool> open, blocks; };
		using Draw = void(__stdcall*)();
		struct
		{
			void (*AddSectionItem)(const char*, Draw);
			Window* (*AddWindow)(Draw);
			std::int64_t (*RegisterInpoutEvent)(bool(__stdcall*)(RE::InputEvent*));  // spelled like this
			bool (*IsAnyBlockingWindowOpened)();
			void (*igTextUnformatted)(const char*, const char*);
			void (*igSeparatorText)(const char*);
			bool (*igSliderFloat)(const char*, float*, float, float, const char*, int);
			bool (*igCheckbox)(const char*, bool*);
			bool (*igCombo_Str_arr)(const char*, int*, const char* const*, int, int);
			bool (*igButton)(const char*, Vec2);
			void (*igSameLine)(float, float);
			void (*igSetItemTooltip)(const char*, ...);
			void (*igPushTextWrapPos)(float);
			void (*igPopTextWrapPos)();
			void (*igBeginDisabled)(bool);
			void (*igEndDisabled)();
			bool (*igIsItemDeactivatedAfterEdit)();
			void (*igSetNextWindowPos)(Vec2, int, Vec2);
			void (*igSetNextWindowBgAlpha)(float);
			bool (*igBegin)(const char*, bool*, int);
			void (*igEnd)();
			bool (*CloseMainMenu)();  // only newer versions have it
		} ui{};
		bool                       there = false;
		Window*                    keys = nullptr;
		std::atomic<std::uint64_t> drawn = 0;  // when our page was last on the screen
		std::atomic<bool>          waiting = false;  // for the new key
		std::atomic<std::uint32_t> pressed = 0;

		void Text(const char* a_text)
		{
			ui.igPushTextWrapPos(0);
			ui.igTextUnformatted(a_text, nullptr);
			ui.igPopTextWrapPos();
		}
		std::string KeyName(std::uint32_t a_key)
		{
			if (!a_key) return "none";
			wchar_t   name[64]{};
			char      out[128]{};
			const LONG code = static_cast<LONG>((a_key & 0x7F) << 16 | (a_key & 0x80) << 17);
			const int  n = GetKeyNameTextW(code, name, 64);
			if (n <= 0 || WideCharToMultiByte(CP_UTF8, 0, name, n, out, 127, nullptr, nullptr) <= 0) return std::format("key {}", a_key);
			return out;
		}

		bool __stdcall Input(RE::InputEvent* a_event)
		{
			if (!waiting || GetTickCount64() - drawn > 500) return false;
			const auto* b = a_event ? a_event->AsButtonEvent() : nullptr;
			if (!b || b->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !b->IsDown() || !b->GetIDCode()) return false;
			pressed = b->GetIDCode(), waiting = false;
			return true;
		}

		void __stdcall Page()
		{
			const auto now = GetTickCount64();
			if (now - drawn.exchange(now) > 500) waiting = false;
			auto       s = Settings::Shown();
			bool       changed = false, done = false;  // done: let go, so it's worth saving
			const auto slider = [&](const char* a_name, float& a_x, const float (&a_in)[2], const char* a_format, const char* a_help) {
				changed |= ui.igSliderFloat(a_name, &a_x, a_in[0], a_in[1], a_format, 0);
				done |= ui.igIsItemDeactivatedAfterEdit();
				ui.igSetItemTooltip("%s", a_help);
			};
			const auto check = [&](const char* a_name, bool& a_x, const char* a_help) {
				if (ui.igCheckbox(a_name, &a_x)) changed = done = true;
				ui.igSetItemTooltip("%s", a_help);
			};
			const Settings d;

			ui.igSeparatorText("Where the helmet hangs");
			static constexpr const char* kSides[]{ "Right hip", "Left hip" };
			if (int side = s.side == "left"; ui.igCombo_Str_arr("Side", &side, kSides, 2, -1)) s.side = side ? "left" : "right", changed = done = true;
			slider("Around the waist", s.about, Settings::kAbout, "%.0f", "90 is right at the side, 180 the middle of the back.");
			slider("Height", s.high, Settings::kHigh, "%.1f", "How far its middle is above the hips.");
			slider("Pressed in", s.press, Settings::kPress, "%.1f", "More if it seems to float, less if it sinks into you.");
			const bool hangs = Session::Hangs();
			ui.igBeginDisabled(!hangs);
			if (ui.igButton("Place it while looking at it", {})) {
				if (ui.CloseMainMenu) ui.CloseMainMenu();
				SKSE::GetTaskInterface()->AddTask([] { Session::StartChoosing(); });
			}
			ui.igEndDisabled();
			ui.igSameLine(0, -1);
			if (ui.igButton("Default place", {})) s.side = d.side, s.about = d.about, s.high = d.high, s.press = d.press, changed = done = true;
			Text(hangs ? ui.CloseMainMenu ? "The menu closes and you move it with the arrow keys." : "Then close this menu, and move it with the arrow keys." : "To place it by eye, hang a helmet on your belt first.");

			ui.igSeparatorText("Button");
			if (const auto k = pressed.exchange(0)) {
				if (k != 1) s.key = k, changed = done = true;
			}
			Text(std::format("Key: {}", KeyName(s.key)).c_str());
			ui.igSameLine(0, -1);
			if (ui.igButton(waiting ? "Press a key...###key" : "Change###key", {})) waiting = !waiting;
			ui.igSameLine(0, -1);
			if (ui.igButton("No key", {})) s.key = 0, waiting = false, changed = done = true;
			if (const auto* c = RE::ControlMap::GetSingleton(); c && s.key) {
				if (const auto use = c->GetUserEventName(s.key, RE::INPUT_DEVICE::kKeyboard); !use.empty()) Text(std::format("The game uses this key too, for {}. It won't do that any more while you have something to take off or put on.", use).c_str());
			}
			static constexpr const char* kNames[]{ "None", "Ready weapon", "Favorites", "Sneak" };
			static constexpr const char* kEvents[]{ "", "readyWeapon", "favorites", "sneak" };
			int hold = -1;
			for (int i = 0; i < 4; ++i) if (Settings::Same(kEvents[i], s.holdWith)) hold = i;
			if (ui.igCombo_Str_arr("Or hold a game button", &hold, kNames, 4, -1) && hold >= 0) s.holdWith = kEvents[hold], changed = done = true;
			ui.igSetItemTooltip("%s", "For a controller. A short press still does what it always does.");
			if (!s.holdWith.empty()) slider("Hold for", s.holdSeconds, Settings::kHold, "%.2f seconds", "Shorter presses go to the game.");
			if (!s.key && s.holdWith.empty()) Text("Without a key or a button there's no way to take a helmet off.");

			ui.igSeparatorText("Movement");
			slider("Speed", s.speed, Settings::kSpeed, "%.2f", "1 takes about three and a half seconds.");
			check("The helmet sways on the belt", s.swing, "A little, as you move.");
			check("Hoods can be let down", s.hoods, "Off: the button leaves hoods alone, and masks that have one.");
			if (s.hoods) slider("Hood movement", s.hoodSway, Settings::kSway, "%.2f", "How much a lowered hood moves with you. 0 is not at all.");

			ui.igSeparatorText("Other");
			check("Detailed log", s.debugLog, "Writes more to NGSHelmet.log, for reporting a problem.");
			if (ui.igButton("Everything back to default", {})) {
				const auto was = s;
				s = d, s.enabled = was.enabled, s.debugLog = was.debugLog, waiting = false, changed = done = true;
			}

			if (changed || done) {
				Settings::Change(s, done);
				SKSE::GetTaskInterface()->AddTask([] { Session::Settle(); });
			}
		}

		void __stdcall Keys()
		{
			// no title, no resizing, moving, scrolling, collapsing; fits its text; takes no mouse, no focus
			constexpr int kFlags = 1 << 0 | 1 << 1 | 1 << 2 | 1 << 3 | 1 << 5 | 1 << 6 | 1 << 8 | 1 << 9 | 1 << 12 | 1 << 16 | 1 << 17;
			ui.igSetNextWindowPos({ 40, 40 }, 0, {});
			ui.igSetNextWindowBgAlpha(0.6f);
			if (ui.igBegin("##NGSHelmetKeys", nullptr, kFlags)) {

				const auto line = [](const char* t) { ui.igTextUnformatted(t, nullptr); };
				auto* input = RE::BSInputDeviceManager::GetSingleton();
				if (input && input->IsGamepadEnabled()) {
					line("D-pad left / right: to the front / the back");
					line("D-pad up / down: higher / lower");
					line("LB / RB: away from you / into you");
					line("A: keep it      B: leave it as it was");
				} else {
					line("Left / Right: to the front / the back");
					line("Up / Down: higher / lower");
					line("Page Up / Page Down: away from you / into you");
					line("Enter: keep it      Backspace: leave it as it was");
				}
			}
			ui.igEnd();
		}
	}

	void Register()
	{
		const auto lib = GetModuleHandleW(L"SKSEMenuFramework");
		if (!lib) {
			logger::info("no SKSE Menu Framework, so no menu; settings are in NGSHelmet.json");
			return;
		}
		const char* missing = nullptr;
		const auto  find = [&](auto& a_to, const char* a_name, bool a_must = true) {
			a_to = reinterpret_cast<std::remove_reference_t<decltype(a_to)>>(GetProcAddress(lib, a_name));
			if (!a_to && a_must) missing = a_name;
		};
#define FIND(x) find(ui.x, #x)
		FIND(AddSectionItem), FIND(AddWindow), FIND(RegisterInpoutEvent), FIND(IsAnyBlockingWindowOpened), FIND(igTextUnformatted), FIND(igSeparatorText), FIND(igSliderFloat), FIND(igCheckbox);
		FIND(igCombo_Str_arr), FIND(igButton), FIND(igSameLine), FIND(igSetItemTooltip), FIND(igPushTextWrapPos), FIND(igPopTextWrapPos), FIND(igBeginDisabled), FIND(igEndDisabled);
		FIND(igIsItemDeactivatedAfterEdit), FIND(igSetNextWindowPos), FIND(igSetNextWindowBgAlpha), FIND(igBegin), FIND(igEnd);
#undef FIND
		find(ui.CloseMainMenu, "CloseMainMenu", false);
		if (missing) {
			logger::warn("this SKSE Menu Framework has no {}, so no menu; settings are in NGSHelmet.json", missing);
			return;
		}
		keys = ui.AddWindow(Keys);
		if (keys) keys->blocks = false, keys->open = false;
		ui.RegisterInpoutEvent(Input);
		ui.AddSectionItem("Helm and Hood/Settings", Page);
		there = true;
		logger::info("menu added");
	}
	bool Open() { return there && ui.IsAnyBlockingWindowOpened(); }
	void ShowKeys(bool a_show)
	{
		if (keys) keys->open = a_show;
	}
}

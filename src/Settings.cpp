#include "Settings.h"

#include <fstream>
#include <nlohmann/json.hpp>

namespace
{
	const std::filesystem::path     path = "Data/SKSE/Plugins/NGSHelmet.json";
	std::filesystem::file_time_type last{};
	std::mutex                      lock;
	Settings                        shown;
	bool                            changed = false, save = false;

	void Show()
	{
		std::scoped_lock l(lock);
		if (!changed) shown = Settings::Get();
	}
}

Settings& Settings::Get()
{
	static Settings s;
	return s;
}

void Settings::Clamp()
{
	const auto in = [](float& a_x, const float (&a_to)[2], float a_else) { a_x = std::isfinite(a_x) ? std::clamp(a_x, a_to[0], a_to[1]) : a_else; };
	const Settings d;
	in(holdSeconds, kHold, d.holdSeconds), in(speed, kSpeed, d.speed), in(hoodSway, kSway, d.hoodSway), in(about, kAbout, d.about), in(high, kHigh, d.high), in(press, kPress, d.press);
}

void Settings::Load()
{
	std::error_code ec;
	const auto      now = std::filesystem::last_write_time(path, ec);
	if (ec || now == last) return Show();
	last = now;
	try {
		std::ifstream in(path);
		const auto    j = nlohmann::json::parse(in, nullptr, true, true);
		auto          s = Get();
#define READ(x) s.x = j.value(#x, s.x)
		READ(enabled), READ(debugLog), READ(hoods), READ(swing), READ(holdWith), READ(side), READ(key), READ(padButton), READ(holdSeconds), READ(speed), READ(about), READ(hoodSway), READ(high), READ(press);
#undef READ
		s.Clamp();
		Get() = s;
		logger::info("settings loaded");
	} catch (const std::exception& e) {
		logger::error("settings not read: {}", e.what());
	}
	Show();
}

void Settings::Save()
{
	const auto& s = Get();
	const auto  text = [](const std::string& a_text) { return nlohmann::json(a_text).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace); };
	std::string t = "{\n";
	t += "  // The game's own menu for this is in the SKSE Menu Framework. This file is read again each time you take a helmet or hood off or put it on.\n";
	t += std::format("  \"enabled\": {},\n", s.enabled);
	t += std::format("  \"debugLog\": {},  // Documents/My Games/Skyrim Special Edition/SKSE/NGSHelmet.log\n\n", s.debugLog);
	t += std::format("  \"key\": {},  // keyboard key, one press, by scan code (39 = ;  35 = H), 0 = none\n", s.key);
	t += std::format("  \"padButton\": {},  // controller button to hold, easiest to choose in the menu; 0 = none\n", s.padButton);
	t += std::format("  \"holdWith\": {},  // a game button to hold instead, for a controller: \"readyWeapon\", \"favorites\", \"sneak\", or \"\" for none\n", text(s.holdWith));
	t += std::format("  \"holdSeconds\": {:.2f},  // shorter presses do what they always do\n", s.holdSeconds);
	t += std::format("  \"speed\": {:.2f},  // 1 = about three and a half seconds\n\n", s.speed);
	t += std::format("  \"side\": {},  // which hip: \"right\" or \"left\"\n", text(s.side));
	t += std::format("  \"about\": {:.1f},  // where on that side: 90 = right at the side, 180 = middle of the back\n", s.about);
	t += std::format("  \"high\": {:.2f},  // its middle above the hips\n", s.high);
	t += std::format("  \"press\": {:.2f},  // how deep its back is pressed into you; less if it sinks in, more if it floats\n", s.press);
	t += std::format("  \"swing\": {},  // it sways a little as you move\n\n", s.swing);
	t += std::format("  \"hoods\": {},  // hoods are let down, masks under them go to the belt\n", s.hoods);
	t += std::format("  \"hoodSway\": {:.2f}  // how much a lowered hood moves with you: 0 = not at all, 2 = twice as much\n", s.hoodSway);
	t += "}\n";
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		if (!(out << t) || !out.flush()) logger::error("settings not saved: the file can't be written");
	}
	std::error_code ec;
	last = std::filesystem::last_write_time(path, ec);
	Show();
}

Settings Settings::Shown()
{
	std::scoped_lock l(lock);
	return shown;
}

void Settings::Change(const Settings& a_to, bool a_save)
{
	std::scoped_lock l(lock);
	shown = a_to, shown.Clamp(), changed = true, save |= a_save;
}

bool Settings::Changed()
{
	std::scoped_lock l(lock);
	return changed;
}

void Settings::Take()
{
	bool write = false;
	{
		std::scoped_lock l(lock);
		if (!changed) return;
		Get() = shown, changed = false, write = std::exchange(save, false);
	}
	if (write) Save();
}

bool Settings::Same(std::string_view a_event, std::string_view a_setting)
{
	std::size_t b = 0;
	for (const char c : a_event) {
		if (c == ' ') continue;
		while (b < a_setting.size() && a_setting[b] == ' ') ++b;
		if (b == a_setting.size() || std::tolower(static_cast<unsigned char>(c)) != std::tolower(static_cast<unsigned char>(a_setting[b++]))) return false;
	}
	while (b < a_setting.size() && a_setting[b] == ' ') ++b;
	return b == a_setting.size();
}

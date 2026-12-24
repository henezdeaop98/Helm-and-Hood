#pragma once
struct Settings
{
	bool          enabled = true, debugLog = false, hoods = true, swing = true;
	std::string   holdWith, side = "right";
	std::uint32_t key = 39;  // ;
	std::uint32_t padButton = 0;  // held, on a controller
	float         holdSeconds = 0.4f, speed = 1.0f, about = 148, hoodSway = 1, high = 3, press = 6;

	static constexpr float kAbout[2]{ 60, 175 }, kHigh[2]{ -8, 12 }, kPress[2]{ 0, 10 }, kHold[2]{ 0.15f, 2 }, kSpeed[2]{ 0.4f, 3 }, kSway[2]{ 0, 2 };
	void Clamp();

	static Settings& Get();   // the game's side only
	static void      Load();  // reads the file again if it changed
	static void      Save();
	// The menu's side: it sees and changes a copy, which the game takes over when it suits it.
	static Settings  Shown();
	static void      Change(const Settings& a_to, bool a_save);
	static bool      Changed();
	static void      Take();
	static bool      Same(std::string_view a_event, std::string_view a_setting);  // the game writes "Ready Weapon", the file readyWeapon
};

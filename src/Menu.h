#pragma once
// The settings inside the game, if the SKSE Menu Framework is installed. Without it there's only the file.
namespace Menu
{
	void Register();
	bool Open();                // one of the framework's menus has the keyboard
	void ShowKeys(bool a_show);  // the panel that says which keys move the helmet
}

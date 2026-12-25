#pragma once
// If the game stands still while a helmet or hood is off, writes into the log where it got stuck.
namespace Watch
{
	void Start();
	void Beat(bool a_off);  // the game's main thread is alive
	bool Wine();
	bool TryLock(RE::BSGraphics::Renderer* a_renderer);  // like the game's own Lock, but never waits
}

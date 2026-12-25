#pragma once
namespace Session
{
	void Update(float dt);
	void Frame();                                       // he's in his final pose for this frame: the helmet follows
	bool HandleButton(const RE::ButtonEvent& a_event);  // true = the game shouldn't see it
	void Clear();
	void Settle();         // what was changed in the menu takes effect
	bool Hangs();          // something hangs on the belt, so there's a place to choose
	bool StartChoosing();  // with the keys, while the game goes on
	void Save(SKSE::SerializationInterface* a_to);
	void Restore(SKSE::SerializationInterface* a_from);
	void Revert(SKSE::SerializationInterface*);

	// A short press that was held back to see whether it would become a long one: the game gets it after all.
	struct Tap
	{
		RE::INPUT_DEVICE  device;
		std::uint32_t     id;
		RE::BSFixedString name;
	};
	bool Off();                                         // something is off his head, or on its way
	std::optional<Tap> TakeTap();
}

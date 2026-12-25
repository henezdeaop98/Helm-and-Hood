#include "Menu.h"
#include "PoseHook.h"
#include "Session.h"
#include "Settings.h"
#include "Watch.h"

SKSEPluginInfo(
	.Version = REL::Version{ PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH, 0 },
	.Name = PLUGIN_NAME,
	.Author = "NGS",
	.StructCompatibility = SKSE::StructCompatibility::Independent,
	.RuntimeCompatibility = SKSE::PluginDeclaration::RuntimeCompatibility(SKSE::VersionIndependence::AddressLibrary))

namespace
{
	bool ready = false;

	bool Playing()
	{
		auto* ui = RE::UI::GetSingleton();
		auto* controls = RE::ControlMap::GetSingleton();
		return ready && ui && controls && !ui->GameIsPaused() && !ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) && !ui->IsMenuOpen(RE::Console::MENU_NAME) && !ui->IsMenuOpen(RE::MainMenu::MENU_NAME) &&
		       !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) && !controls->textEntryCount && RE::PlayerCharacter::GetSingleton()->Is3DLoaded();
	}

	std::optional<Session::Tap> letGo;  // pressed for the game last time, to be let go now

	// Input on its way to the game: what we use is taken out of the list and put back afterwards.
	struct InputHook
	{
		static void Thunk(RE::BSTEventSource<RE::InputEvent*>* a_source, RE::InputEvent* const* a_events)
		{
			Watch::Beat(ready && Session::Off());  // comes by every frame, in menus too
			if (!a_events || !*a_events || !Playing()) {
				func(a_source, a_events);
				return;
			}
			GiveTap(a_source);
			std::vector<RE::InputEvent*> all, keep;
			for (auto* e = *a_events; e; e = e->next) {
				all.push_back(e);
			}
			for (auto* e : all) {
				bool taken = false;
				if (auto* button = e->AsButtonEvent()) {
					taken = Session::HandleButton(*button);
				}
				if (!taken) {
					keep.push_back(e);
				}
			}
			if (keep.size() == all.size()) {
				func(a_source, a_events);
				return;
			}
			const auto link = [](const std::vector<RE::InputEvent*>& a_list) {
				for (std::size_t i = 0; i < a_list.size(); ++i) {
					a_list[i]->next = i + 1 < a_list.size() ? a_list[i + 1] : nullptr;
				}
			};
			link(keep);
			RE::InputEvent* const head = keep.empty() ? nullptr : keep.front();
			func(a_source, &head);
			link(all);
		}
		// Hands the game a short press we held back: down now, up with the next input.
		static void GiveTap(RE::BSTEventSource<RE::InputEvent*>* a_source)
		{
			const auto send = [&](const Session::Tap& t, float a_value, float a_held) {
				if (auto* e = RE::ButtonEvent::Create(t.device, t.name, t.id, a_value, a_held)) {
					RE::InputEvent* const head = e;
					func(a_source, &head);
					RE::free(e);
				}
			};
			if (letGo) {
				send(*letGo, 0.0f, 0.1f);
				letGo.reset();
			} else if (const auto tap = Session::TakeTap()) {
				send(*tap, 1.0f, 0.0f);
				letGo = tap;
			}
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	struct PlayerUpdateHook
	{
		static void Thunk(RE::PlayerCharacter* a_player, float a_delta)
		{
			if (ready) {
				Session::Update(a_delta);
			}
			func(a_player, a_delta);
			if (ready) {
				PoseHook::Apply(PoseHook::Point::kUpdate);
			}
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			ready = true;
			Menu::Register();
			Watch::Start();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			if (ready) Session::Clear();
			break;
		default: break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	spdlog::default_logger()->flush_on(spdlog::level::info);
	Settings::Load();
	if (!Settings::Get().enabled) {
		logger::info("disabled");
		return true;
	}
	SKSE::AllocTrampoline(32);
	PoseHook::Install(nullptr, Session::Frame);
	REL::Relocation<std::uintptr_t> player{ RE::VTABLE_PlayerCharacter[0] };
	PlayerUpdateHook::func = player.write_vfunc(0xAD, PlayerUpdateHook::Thunk);
	REL::Relocation<std::uintptr_t> input{ REL::RelocationID(67315, 68617), 0x7B };
	InputHook::func = input.write_call<5>(InputHook::Thunk);
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	const auto* saves = SKSE::GetSerializationInterface();
	saves->SetUniqueID('NGSh');
	saves->SetSaveCallback(Session::Save), saves->SetLoadCallback(Session::Restore), saves->SetRevertCallback(Session::Revert);
	logger::info("{} {} loaded, game {}{}", SKSE::GetPluginName(), SKSE::GetPluginVersion().string(), REL::Module::get().version().string(), Watch::Wine() ? ", on Wine or Proton" : "");
	return true;
}

#include "Session.h"

#include "Convert.h"
#include "Drape.h"
#include "Hair.h"
#include "Menu.h"
#include "PoseHook.h"
#include "Rig.h"
#include "Settings.h"
#include "Unmask.h"

using namespace fx;

namespace Session
{
	namespace
	{
		RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }
		bool                 Log() { return Settings::Get().debugLog; }
		void                 Tell(const char* a_text) { RE::SendHUDMessage::ShowHUDMessage(a_text, nullptr, true); }

		// Which one of possibly several of the same kind: how it was tempered and enchanted.
		struct Item
		{
			RE::FormID armour = 0, enchantment = 0;
			float      health = 1;
			RE::TESObjectARMO* Form() const { return armour ? RE::TESForm::LookupByID<RE::TESObjectARMO>(armour) : nullptr; }
			void               Read(const RE::ExtraDataList* a_list)
			{
				if (!a_list) return;
				if (const auto* x = a_list->GetByType<RE::ExtraHealth>()) health = x->health;
				if (const auto* x = a_list->GetByType<RE::ExtraEnchantment>(); x && x->enchantment) enchantment = x->enchantment->GetFormID();
			}
		};
		struct Found
		{
			bool               there = false, worn = false;
			RE::ExtraDataList* list = nullptr;
		};
		// a_worn: the one he wears; else the one that looks most like a_item.
		Found Search(const Item& a_item, bool a_worn)
		{
			Found best;
			float close = 1e9f;
			for (const auto& [object, data] : Player()->GetInventory([&](RE::TESBoundObject& o) { return o.GetFormID() == a_item.armour; })) {
				if (data.first <= 0) continue;
				best.there = true;
				int lists = 0;
				if (data.second && data.second->extraLists) {
					for (auto* list : *data.second->extraLists) {
						if (!list) continue;
						lists += std::max(1, list->GetCount());
						const bool worn = list->HasType(RE::ExtraDataType::kWorn) || list->HasType(RE::ExtraDataType::kWornLeft);
						best.worn |= worn;
						if (a_worn) {
							if (worn) best.list = list;
							continue;
						}
						Item is;
						is.Read(list);
						if (const float off = std::abs(is.health - a_item.health) + (is.enchantment != a_item.enchantment ? 100.0f : 0.0f); off < close) close = off, best.list = list;
					}
				}
				// A plain one among special ones has no list at all.
				if (!a_worn && lists < data.first && std::abs(1 - a_item.health) + (a_item.enchantment ? 100.0f : 0.0f) < close) best.list = nullptr;
			}
			return best;
		}

		enum class Kind { kNone, kFine, kHood, kCloth, kLeft };  // left: hoods are switched off
		Kind Judge(RE::TESObjectARMO* a_armour)
		{
			using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
			if (!a_armour || !a_armour->GetPlayable() || a_armour->HasPartOf(Slot::kBody)) return Kind::kNone;
			const bool soft = a_armour->IsClothing() && !a_armour->HasKeywordString("ArmorHelmet");
			if (!Drape::Folds(a_armour) && hair::Wig(a_armour)) return Kind::kNone;  // that stays on
			return Drape::Folds(a_armour) ? Settings::Get().hoods ? Kind::kHood : Kind::kLeft : soft ? Kind::kCloth : Kind::kFine;
		}
		RE::TESObjectARMO* OnHead()
		{
			using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
			RE::TESObjectARMO* cloth = nullptr;  // only if there's nothing better: it may be worn along with a helmet
			for (const auto slot : { Slot::kHair, Slot::kHead, Slot::kLongHair }) {
				auto*      a = Player()->GetWornArmor(slot);
				const auto kind = Judge(a);
				if (kind != Kind::kNone && kind != Kind::kCloth) return a;
				if (kind == Kind::kCloth && !cloth) cloth = a;
			}
			return cloth;
		}

		// ---- what hangs on the belt, or is on its way ----
		struct Load
		{
			Item                 item;
			std::unique_ptr<Rig> rig;
			std::unique_ptr<Drape> hood;  // or this, if it's a hood: let down instead of hung up. Both, if there's a mask under it
			bool                 soft = false;
			bool                 fitted = false;  // his hair shows under it, fitted by another mod or left alone
			Hung                 hung;
			Xf                   now;  // as it hangs this moment, swinging
			Swing                swing;
			RE::FormID           over = 0;  // the armour it was fitted to
			int                  tries = 0;
			float                wait = 0;
		};
		std::optional<Load> load;

		enum class Stage { kIdle, kOff, kOn };
		Stage stage = Stage::kIdle;
		float clock = 0, stuck = 0, check = 0, owed = 0;
		bool  asked = false, helped = true;
		Lower lower() { return { *load->hood->cloth, load->hood->head, helped }; }
		// A mask goes to the belt before the hood goes down.
		float  Lead() { return load->rig ? Reveal::kLead : 0.0f; }
		float  Grab() { return load->rig ? Unmask::kReach : Lower::kReach; }  // from here on ours are shown instead of the worn ones
		Reveal reveal() { return { { *load->rig->shell, load->hung, Settings::Get().side != "left" }, lower() }; }
		Doff  move() { return { *load->rig->shell, load->hung, Settings::Get().side != "left", helped }; }

		struct Press
		{
			float              held = -1;
			Tap                tap;
			std::optional<Tap> give;
		} press;
		std::vector<std::pair<RE::INPUT_DEVICE, std::uint32_t>> swallowed;

		RE::FormID Cuirass()
		{
			const auto* a = Player()->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody);
			return a ? a->GetFormID() : 0;
		}
		std::vector<V3> waist;  // kept while the place is being chosen, which asks for it many times a second
		void Fit(bool a_again = false)
		{
			const auto& s = Settings::Get();
			const float about = s.side == "left" ? -s.about : s.about;
			if (!a_again || waist.empty()) waist = Waist(load->item.Form());
			load->hung = load->rig->shell->Hang(waist, about, s.high, load->soft ? Unmask::Press(*load->rig->shell, s.press) : s.press);
			load->now = load->hung.at, load->over = Cuirass();
			if (a_again) return;
			load->swing.Reset();
			if (Log()) logger::info("hangs at {:.0f} {:.0f} {:.0f}, its middle {:.0f} off him", load->hung.at.t.x, load->hung.at.t.y, load->hung.at.t.z, load->hung.stands);
		}

		// ---- choosing the place while looking at it ----
		struct
		{
			bool                on = false;
			Settings            before;
			std::array<int, 6>  push{};  // how many frames each of the keys still counts as held
		} choose;
		// forward, back, up, down, off him, into him
		constexpr std::uint32_t kKeys[6]{ 203, 205, 200, 208, 201, 209 };
		constexpr std::uint32_t kPad[6]{ 0x0004, 0x0008, 0x0001, 0x0002, 0x0100, 0x0200 };
		void Chosen(bool a_keep)
		{
			if (!choose.on) return;
			choose.on = false;
			if (a_keep) Settings::Save();
			else {
				auto& s = Settings::Get();
				s.about = choose.before.about, s.high = choose.before.high, s.press = choose.before.press;
				if (load && load->rig && Player()->Is3DLoaded()) Fit();
			}
			Menu::ShowKeys(false);
			if (Log()) logger::info("place {}: about {:.0f}, high {:.1f}, press {:.1f}", a_keep ? "kept" : "put back", Settings::Get().about, Settings::Get().high, Settings::Get().press);
		}
		void Choose(float dt)
		{
			if (!choose.on) return;
			if (!load || !load->rig || stage != Stage::kIdle) return Chosen(false);
			float go[3]{};
			for (int i = 0; i < 6; ++i) {
				if (choose.push[i] <= 0) continue;
				--choose.push[i];
				go[i / 2] += i % 2 ? -1.0f : 1.0f;
			}
			auto&      s = Settings::Get();
			const auto was = std::tuple{ s.about, s.high, s.press };
			s.about -= go[0] * 40 * dt, s.high += go[1] * 5 * dt, s.press -= go[2] * 4 * dt;
			s.Clamp();
			if (was != std::tuple{ s.about, s.high, s.press }) Fit(true);
		}
		bool ChooseKey(const RE::ButtonEvent& a_event)  // true = it was one of ours
		{
			const auto  id = a_event.GetIDCode();
			const bool  pad = a_event.GetDevice() == RE::INPUT_DEVICE::kGamepad;
			if (!pad && a_event.GetDevice() != RE::INPUT_DEVICE::kKeyboard) return false;
			const auto* keys = pad ? kPad : kKeys;
			for (int i = 0; i < 6; ++i) {
				if (id != keys[i]) continue;
				choose.push[i] = a_event.IsPressed() ? 3 : 0;
				return true;
			}
			const bool keep = pad ? id == 0x1000 : id == 28 || id == 156, leave = pad ? id == 0x2000 : id == 14;
			if (!keep && !leave) return false;
			if (a_event.IsDown()) Chosen(keep);
			return true;
		}

		void Drop(const char* a_why)
		{
			if (load) logger::info("{}: {}", load->soft ? "no hood down" : "off the belt", a_why);
			if (load) Drape::Hide(load->item.Form(), false);
			load.reset(), stage = Stage::kIdle, clock = 0;
			PoseHook::Set({});
		}

		bool CanStart()
		{
			auto* player = Player();
			auto* state = player->AsActorState();
			return player->Is3DLoaded() && !player->IsDead() && !player->IsOnMount() && !player->IsInRagdollState() && !state->IsSwimming() && state->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal && RE::ControlMap::GetSingleton()->IsFightingControlsEnabled();
		}
		bool Broken()  // something else needs all of him
		{
			auto* player = Player();
			auto* state = player->AsActorState();
			return player->IsDead() || player->IsOnMount() || player->IsInRagdollState() || state->IsSwimming() || state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal;
		}
		bool Unseen() { return RE::PlayerCamera::GetSingleton()->IsInFirstPerson(); }

		// His hair is back before the helmet leaves his head. True: worth another moment, it isn't even on him yet.
		struct
		{
			float since = 0;
			bool  told = false;
		} bare;
		bool Hair(float dt)
		{
			const auto s = hair::Show();
			bare.since += dt;
			if ((s.hidden || (s.parts && !s.there)) && !std::exchange(bare.told, true)) logger::info("hair: {} parts, {} on him, {} still hidden after {:.2f} s", s.parts, s.there, s.hidden, bare.since);
			return s.parts && !s.there && bare.since < 0.4f;
		}
		void TakeOff()  // the game's side of it: from here it protects nobody
		{
			asked = true, stuck = 0, bare = {};
			const auto f = Search(load->item, true);
			RE::ActorEquipManager::GetSingleton()->UnequipObject(Player(), load->item.Form(), f.list);
		}
		void PutOn()
		{
			asked = true, stuck = 0;
			const auto f = Search(load->item, false);
			if (f.there) RE::ActorEquipManager::GetSingleton()->EquipObject(Player(), load->item.Form(), f.list);
		}
		bool Wears() { return Player()->GetWornArmor(load->item.armour) != nullptr; }

		// The fold takes a moment to work out, so that's done as soon as he has a hood on.
		struct
		{
			std::unique_ptr<Drape> hood;
			RE::FormID             armour = 0, over = 0, seen = 0, seenOver = 0;
			float                  check = 0;
		} ahead;
		void LookAhead(float dt)
		{
			if (ahead.hood) ahead.hood->Ready();
			if ((ahead.check -= dt) > 0) return;
			ahead.check = 0.8f;
			auto*      worn = OnHead();
			const auto id = worn && Judge(worn) == Kind::kHood ? worn->GetFormID() : 0, over = Cuirass();
			const bool still = id == ahead.seen && over == ahead.seenOver;  // he has finished changing
			ahead.seen = id, ahead.seenOver = over;
			if (id == ahead.armour && over == ahead.over) return;
			if (!still || (id && (!Rig::Worn(worn) || !PoseHook::Ready()))) return;
			ahead.hood.reset(), ahead.armour = id, ahead.over = over;
			if (!id) return;
			ahead.hood = Drape::FromWorn(worn);
			if (ahead.hood) ahead.hood->Fit(worn);
		}

		void Begin()
		{
			Settings::Load();
			auto* root = Player()->Get3D(false);
			if (!CanStart() || !root || !root->AsNode() || !PoseHook::Ready()) return;
			auto* const worn = OnHead();
			if (!worn && !load) return;
			if (worn) {
				const auto kind = Judge(worn);
				if (kind == Kind::kLeft) return Tell("Letting hoods down is switched off.");
				if (kind == Kind::kCloth) return Tell("That's only cloth, it won't hang from a belt.");
				Load next;
				next.item.armour = worn->GetFormID();
				next.item.Read(Search(next.item, true).list);
				next.soft = kind == Kind::kHood, next.fitted = hair::Out();
				const bool known = next.soft && ahead.hood && !ahead.hood->Failed() && ahead.armour == next.item.armour && ahead.over == Cuirass();
				if (known) next.hood = std::move(ahead.hood);
				else if (next.soft) next.hood = Drape::FromWorn(worn);
				if (next.soft) ahead.hood.reset(), ahead.armour = 0;
				if (next.soft && !next.hood && !Drape::Soft(worn)) next.soft = false;  // only a mask, without any hood
				if (!next.soft || next.hood) next.rig = Rig::FromWorn(worn, next.soft);
				if (!next.rig && !next.hood) return Tell(next.soft ? "This hood can't be let down." : "This one can't be hung from the belt.");
				if (load) logger::info("the other one goes into the pack");
				load = std::move(next);
				if (load->soft && known) load->over = Cuirass();
				else if (load->soft) load->hood->Fit(worn), load->over = Cuirass();
				if (load->rig) Fit();
				if (Log()) logger::info("--- taking off {} ({:08X}), tempered {:.2f}, hair {}{}", worn->GetName(), load->item.armour, load->item.health, load->fitted ? "out" : "hidden", load->soft ? load->rig ? ", a mask and a hood" : ", a hood" : "");
			} else {
				if (load->soft ? !load->hood || !load->hood->Ready() : !load->rig) return;
				if (Log()) logger::info("--- putting on {:08X}", load->item.armour);
			}
			asked = false, stuck = 0;
			// A torch or a lantern keeps its hand.
			const auto* left = Player()->GetEquippedObject(true);
			helped = !(left && left->Is(RE::FormType::Light));
			stage = worn ? Stage::kOff : Stage::kOn;
			clock = worn ? 0 : load->soft ? Lead() + lower().End() : Doff::kEnd;
			if (Player()->AsActorState()->IsWeaponDrawn()) Player()->DrawWeaponMagicHands(false);
		}

		float passed = 1 / 60.0f;  // of the move's own time, since the last pose
		void Pose_()
		{
			const auto shell = load->rig->shell;
			const Doff d = move();
			auto       p = d.Stance(clock);
			p.aim = [shell, hung = d.hung, right = d.right, both = d.both, t = clock, now = load->now](const Body& b, fx::Pose& q) {
				const Doff m{ *shell, hung, right, both };
				const Frames f = b.Seen();
				m.Hands(t, m.Helmet(t, f, now), f, q);
			};
			p.dt = passed;
			PoseHook::Set(p);
		}

		void Move(float dt)
		{
			const auto& s = Settings::Get();
			auto*       root = Player()->Get3D(false)->AsNode();
			if (Player()->AsActorState()->IsWeaponDrawn() && stuck < 2.5f && !asked && !Unseen()) {
				stuck += dt;
				return;
			}
			// Nobody is watching, or he was knocked over: straight to the end.
			const bool broken = Broken(), rush = broken || Unseen();
			// To the game he wears it until it's up off his hair, so that this doesn't come out through it. Hair that was hidden under
			// it comes a little sooner: nobody is to see him bald.
			const float clear = load->fitted ? 1.05f : 0.92f;
			if (broken && !asked && stage == Stage::kOff && !load->rig->On(root)) return Drop("interrupted before he had it off");
			if (rush) clock = stage == Stage::kOff ? std::max(clock, clear) : std::min(clock, Doff::kReach);
			if (stage == Stage::kOff) {
				if (clock >= Doff::kReach && !asked && !load->rig->On(root)) load->rig->Attach(root);  // instead of the worn one, which Frame hides
				if (clock >= clear && !asked) TakeOff();
				if (asked && Rig::Worn(load->item.Form())) {
					clock = std::min(clock, clear);
					if ((stuck += dt) > 1.5f) {
						load->rig->Detach();
						Tell("It won't come off.");
						return Drop("the game kept it on");
					}
				} else if (asked && Hair(dt) && !rush) {
					clock = std::min(clock, clear);
				} else {
					clock = rush ? Doff::kEnd : clock + dt * s.speed;
				}
				if (clock >= Doff::kEnd && asked) {
					stage = Stage::kIdle;
					Drape::Hide(nullptr, false);
					PoseHook::Set({});
					if (Log()) logger::info("on the belt");
					return;
				}
			} else {
				const bool up = clock <= Doff::kReach;
				if (clock <= clear && !asked) PutOn();  // hidden until ours is down on his head
				if (up && !Rig::Worn(load->item.Form())) {
					clock = Doff::kReach;
					if ((stuck += dt) > 1.5f) {
						if (Wears()) return Drop("worn, though its mesh wasn't found");
						clock = Doff::kEnd, stage = Stage::kIdle;
						PoseHook::Set({});
						logger::warn("the game didn't put it on");
						return;
					}
				} else {
					if (up && load->rig->On(root)) load->rig->Detach(), Drape::Hide(load->item.Form(), false);
					clock = rush ? 0 : clock - dt * s.speed * 1.15f;
				}
				if (clock <= 0) return Drop("he wears it");
			}
			Pose_();
		}

		void PoseHood()
		{
			const auto cloth = load->hood->cloth;
			if (!load->rig) {
				auto p = lower().Stance(clock);
				p.aim = [cloth, head = load->hood->head, both = helped, t = clock](const Body& b, fx::Pose& q) { Lower{ *cloth, head, both }.Hands(t, b.Seen(), q); };
				return p.dt = passed, PoseHook::Set(p);
			}
			const Reveal m = reveal();
			auto         p = m.Stance(clock);
			p.aim = [cloth, shell = load->rig->shell, hung = load->hung, right = m.mask.right, head = load->hood->head, both = helped, now = load->now, t = clock](const Body& b, fx::Pose& q) {
				const Reveal o{ { *shell, hung, right }, { *cloth, head, both } };
				const Frames f = b.Seen();
				o.Hands(t, o.mask.Helmet(t, f, now), f, q);
			};
			p.dt = passed;
			PoseHook::Set(p);
		}

		void MoveHood(float dt)
		{
			const auto& s = Settings::Get();
			auto&       hood = *load->hood;
			auto*       root = Player()->Get3D(false)->AsNode();
			if (Player()->AsActorState()->IsWeaponDrawn() && stuck < 2.5f && !asked && !Unseen()) {
				stuck += dt;
				return;
			}
			const bool ready = hood.Ready();
			if (hood.Failed()) {
				Tell("This hood can't be let down.");
				return Drop("the fold failed");
			}
			const bool  broken = Broken(), rush = broken || Unseen();
			const float end = ready ? Lead() + lower().End() : 9, grab = Grab();
			const auto  shown = [&] {  // ours lie exactly over the worn ones, which Frame hides
				hood.Attach(root);
				if (load->rig) load->rig->Attach(root), load->swing.Reset();
			};
			if (broken && !asked && !hood.On(root)) return Drop("interrupted before he had it down");
			if (stage == Stage::kOff) {
				// The hands need to know where to go, so nothing starts before the fold is known; that's a moment.
				if (!ready) return;
				clock = rush ? std::max(clock, grab) : clock + dt * s.speed;
				if (clock >= grab && !hood.On(root)) shown();
				if (rush) clock = end;
				if (lower().Bare(clock - Lead()) && !asked) TakeOff();
				if (asked) Hair(dt);
				if (clock >= end) {
					clock = end;
					if (Rig::Worn(load->item.Form())) {
						if ((stuck += dt) > 1.5f) {
							Tell("It won't come off.");
							return Drop("the game kept it on");
						}
					} else {
						stage = Stage::kIdle;
						Drape::Hide(nullptr, false);
						PoseHook::Set({});
						if (Log()) logger::info("the hood is down");
						return;
					}
				}
			} else {
				if (!ready) return;
				clock = rush ? std::min(clock, grab) : std::max(0.0f, clock - dt * s.speed);
				if (!lower().Bare(clock - Lead()) && !asked) PutOn();
				if (clock <= grab && hood.On(root)) {
					if (!Rig::Worn(load->item.Form())) {
						clock = grab;
						if ((stuck += dt) > 1.5f) {
							if (Wears()) return Drop("worn, though its mesh wasn't found");
							clock = end, stage = Stage::kIdle;
							PoseHook::Set({});
							logger::warn("the game didn't put it on");
							return;
						}
					} else {
						hood.Detach();
						if (load->rig) load->rig->Detach();
						Drape::Hide(load->item.Form(), false);
					}
				}
				if (rush && !hood.On(root)) clock = 0;
				if (clock <= 0) return Drop("he wears it");
			}
			PoseHood();
		}

		void TendHood(float dt)
		{
			auto* root = Player()->Get3D(false);
			auto* home = root ? root->AsNode() : nullptr;
			if (!home || !PoseHook::Ready()) return;
			if (!load->hood) {
				load->hood = Drape::FromFile(load->item.Form());
				if (!load->hood && ++load->tries >= 5) return Drop("its mesh can't be read");
				if (!load->hood) return;
				load->hood->Fit(load->item.Form()), load->over = Cuirass();
				load->rig = Rig::FromFile(load->item.Form(), true);
				if (load->rig) Fit();
			} else if (load->over != Cuirass() && (load->wait += dt) > 0.7f) {
				load->wait = 0;
				load->hood->Fit(load->item.Form()), load->over = Cuirass();
				if (load->rig) Fit();
			}
			if (load->rig && !load->rig->On(home)) load->rig->Attach(home), load->swing.Reset();
			const bool ready = load->hood->Ready();
			if (load->hood->Failed()) return Drop("the fold failed");
			if (ready && !load->hood->On(home)) load->hood->Attach(home);
		}

		void Tend(float dt)  // hanging there; is it still right?
		{
			if ((check -= dt) > 0) return;
			check = 0.4f;
			const auto* form = load->item.Form();
			if (!form || !Search(load->item, false).there) return Drop("he no longer has it");
			if (stage != Stage::kIdle) return;
			if (Wears()) return Drop("put on some other way");
			if (load->soft) return TendHood(0.4f);
			auto* root = Player()->Get3D(false);
			auto* home = root ? root->AsNode() : nullptr;
			if (!home || !PoseHook::Ready()) return;
			if (!load->rig) {
				load->rig = Rig::FromFile(load->item.Form());
				if (!load->rig && ++load->tries >= 5) return Drop("its mesh can't be read");
				if (!load->rig) return;
				Fit();
			} else if (load->over != Cuirass() && (load->wait += 0.4f) > 0.7f) {  // other clothes: once they are there
				load->wait = 0;
				Fit();
			}
			if (!load->rig->On(home)) load->rig->Attach(home), load->swing.Reset();
		}
	}

	void Settle()
	{
		// Not in the middle of a move: which hand does it depends on the side.
		if (stage != Stage::kIdle) return;
		if (!Settings::Changed()) return;
		Chosen(false);  // he went back to the menu halfway: what's set there counts
		const auto was = Settings::Get();
		Settings::Take();
		const auto& s = Settings::Get();
		if (load && load->rig && Player()->Is3DLoaded() && PoseHook::Ready() && (was.side != s.side || was.about != s.about || was.high != s.high || was.press != s.press)) Fit();
	}
	bool Hangs() { return load && load->rig && load->hung.ok && stage == Stage::kIdle; }
	bool StartChoosing()
	{
		if (!Hangs() || choose.on) return false;
		choose.before = Settings::Get(), choose.push = {}, choose.on = true;
		Fit();
		Menu::ShowKeys(true);
		if (Unseen()) Tell("Go into third person to see it.");
		return true;
	}

	void Update(float dt)
	{
		if (!Player()->Is3DLoaded()) return;
		Settle();
		Choose(dt);
		if (press.held >= 0 && (press.held += dt) >= Settings::Get().holdSeconds) {
			press.held = -1;
			if (stage == Stage::kIdle) Begin();
		}
		if (load) Tend(dt);
		passed = dt * std::max(1.0f, Settings::Get().speed * 1.15f);
		if (load && stage != Stage::kIdle) load->soft ? MoveHood(dt) : Move(dt);
		if (stage == Stage::kIdle) LookAhead(dt);
		Drape::Tidy();
		if (owed > 0.06f) Frame();  // the camera usually sees to it
		owed = std::min(owed + dt, 0.1f);
	}

	void Frame()
	{
		const float dt = std::exchange(owed, 0.0f);
		if (load && load->soft && load->hood && load->hood->On(Player()->Get3D(false))) {
			if (stage != Stage::kIdle) Drape::Hide(load->item.Form(), true);  // the game may have put it there only just now
			// While a menu holds the game still nothing moves, so there's nothing to do either.
			if (dt > 0 || !load->hood->Lies()) load->hood->Place(stage == Stage::kIdle ? 99.0f : Lower::Hood(clock - Lead()), dt);
		}
		if (!load || !load->rig || !load->hung.ok) return;
		Frames          f;
		RE::NiTransform root;
		float           head = 1;
		auto*           body = Player()->Get3D(false);
		if (!load->rig->On(body)) return;
		if (stage != Stage::kIdle && !load->soft) Drape::Hide(load->item.Form(), true);
		if (!PoseHook::Where(f, root, head)) return;
		const bool moving = stage != Stage::kIdle;
		const auto at = !moving ? f.pelvis * load->now : load->soft ? Unmask{ *load->rig->shell, load->hung, Settings::Get().side != "left" }.Helmet(clock, f, load->now) : move().Helmet(clock, f, load->now);
		load->rig->Place(root * ToNi(at, head));
		if (dt <= 0) return;
		if (Settings::Get().swing && (!moving || clock >= (load->soft ? Unmask::kHooked : Doff::kHooked))) {
			const auto world = [&](const V3& p) { return V(root * P((f.pelvis * Xf{ p, {} }).t)); };
			const V3   hook = world(load->hung.hook), out = Unit(world(load->hung.hook + load->hung.out) - hook), along = Unit(world(load->hung.hook + V3{ -load->hung.out.y, load->hung.out.x, 0 }) - hook);
			load->swing.Step(hook, along, out, dt);
			load->now = load->swing.On(load->hung);
		} else {
			load->swing.Reset();
			load->now = load->hung.at;
		}
	}

	bool HandleButton(const RE::ButtonEvent& a_event)
	{
		if (Menu::Open()) {
			press.held = -1;
			return false;
		}
		const auto& s = Settings::Get();
		const auto* e = RE::UserEvents::GetSingleton();
		const auto& name = a_event.GetUserEvent();
		const auto  key = std::pair{ a_event.GetDevice(), a_event.GetIDCode() };
		if (a_event.IsDown()) std::erase(swallowed, key);  // its release went to some menu
		const auto  held = std::ranges::find(swallowed, key);
		const bool  ours = held != swallowed.end();
		const auto  take = [&] {
			if (a_event.IsPressed() && !ours) swallowed.push_back(key);
			else if (!a_event.IsPressed() && ours) swallowed.erase(held);
			return true;
		};
		if (choose.on) return ChooseKey(a_event) || (ours && take());
		if (stage != Stage::kIdle) {
			for (const auto* blocked : { &e->rightAttack, &e->leftAttack, &e->readyWeapon, &e->jump, &e->sprint, &e->shout, &e->togglePOV, &e->favorites, &e->activate }) {
				if (name == *blocked) return take();
			}
			return ours ? take() : false;
		}
		const bool own = s.key && key.first == RE::INPUT_DEVICE::kKeyboard && key.second == s.key;
		const bool pad = s.padButton && key.first == RE::INPUT_DEVICE::kGamepad && key.second == s.padButton;
		if (own || pad || (!s.holdWith.empty() && Settings::Same(name.c_str(), s.holdWith))) {
			if (a_event.IsDown() && !ours && (load || OnHead()) && CanStart()) {
				// At a body the same button may mean something else, such as skinning it.
				const auto* view = RE::CrosshairPickData::GetSingleton();
				const auto  target = view ? view->target.get() : nullptr;
				const auto* actor = target ? target->As<RE::Actor>() : nullptr;
				if (own || !actor || !actor->IsDead()) {
					press.held = own ? s.holdSeconds : 0, press.tap = { key.first, key.second, name };
					return take();
				}
			}
			if (!a_event.IsPressed() && ours && press.held >= 0) {
				press.held = -1;
				if (!own) press.give = press.tap;
			}
		}
		return ours ? take() : false;
	}
	bool Off() { return load.has_value(); }
	std::optional<Tap> TakeTap() { return std::exchange(press.give, std::nullopt); }

	void Clear() { Chosen(false); if (load) Drape::Hide(load->item.Form(), false); load.reset(), ahead = {}, stage = Stage::kIdle, press = {}, swallowed.clear(), PoseHook::Set({}); }

	namespace
	{
		constexpr std::uint32_t kBelt = 'BELT', kVersion = 2;  // 2: is it a hood
	}
	void Save(SKSE::SerializationInterface* a_to)
	{
		if (!load || (stage == Stage::kOff && !asked) || !a_to->OpenRecord(kBelt, kVersion)) return;
		a_to->WriteRecordData(load->item.armour), a_to->WriteRecordData(load->item.enchantment), a_to->WriteRecordData(load->item.health), a_to->WriteRecordData(load->soft);
	}
	void Restore(SKSE::SerializationInterface* a_from)
	{
		std::uint32_t type = 0, version = 0, length = 0;
		while (a_from->GetNextRecordInfo(type, version, length)) {
			Item it, was;
			bool soft = false;
			if (type != kBelt || version < 1 || version > kVersion || !a_from->ReadRecordData(was.armour) || !a_from->ReadRecordData(was.enchantment) || !a_from->ReadRecordData(it.health)) continue;
			if (version >= 2) a_from->ReadRecordData(soft);
			if (!a_from->ResolveFormID(was.armour, it.armour)) continue;
			if (was.enchantment) a_from->ResolveFormID(was.enchantment, it.enchantment);
			load.emplace(), load->item = it, load->soft = soft;
			logger::info("saved: {:08X} {}", it.armour, soft ? "let down" : "on the belt");
		}
	}
	void Revert(SKSE::SerializationInterface*) { Clear(); }
}

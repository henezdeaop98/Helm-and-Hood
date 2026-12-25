#include "Drape.h"

#include "Hair.h"
#include "Mesh.h"
#include "PoseHook.h"
#include "Watch.h"

using namespace fx;
using namespace mesh;
using REX::W32::ID3D11Buffer;

namespace
{
	constexpr const char* kSpine = "NPC Spine2 [Spn2]";

	float FromHalf(std::uint16_t h)
	{
		const std::uint32_t s = (h & 0x8000u) << 16, e = (h >> 10) & 31, m = h & 1023;
		if (e == 0) return (s ? -1.0f : 1.0f) * m * 5.9604645e-8f;
		return std::bit_cast<float>(s | ((e == 31 ? 255 : e + 112) << 23) | (m << 13));
	}
	std::uint16_t ToHalf(float f)
	{
		const std::uint32_t b = std::bit_cast<std::uint32_t>(f), s = (b >> 16) & 0x8000;
		const int           e = static_cast<int>((b >> 23) & 255) - 112;
		if (e <= 0) return static_cast<std::uint16_t>(s | static_cast<std::uint32_t>(std::abs(f) * 16777216.0f + 0.5f));
		if (e >= 31) return static_cast<std::uint16_t>(s | 0x7BFF);
		return static_cast<std::uint16_t>((s | (e << 10) | ((b >> 13) & 1023)) + ((b >> 12) & 1));
	}
	float        FromByte(std::uint8_t b) { return b / 127.5f - 1.0f; }
	std::uint8_t ToByte(float f) { return static_cast<std::uint8_t>(std::clamp((f + 1) * 127.5f + 0.5f, 0.0f, 255.0f)); }
	template <class T> T& At(std::uint8_t* p, std::uint32_t o) { return *reinterpret_cast<T*>(p + o); }

	struct Layout
	{
		std::uint32_t stride = 0, uv = 0, normal = 0, tangent = 0, color = 0, skin = 0;
		bool          hasTangent = false, hasColor = false, ok = false;
		Layout() = default;
		explicit Layout(RE::BSGraphics::VertexDesc d)
		{
			using V = RE::BSGraphics::Vertex;
			stride = static_cast<std::uint32_t>(std::bit_cast<std::uint64_t>(d) & 0xF) * 4;
			uv = d.GetAttributeOffset(V::VA_TEXCOORD0), normal = d.GetAttributeOffset(V::VA_NORMAL), tangent = d.GetAttributeOffset(V::VA_BINORMAL);
			color = d.GetAttributeOffset(V::VA_COLOR), skin = d.GetAttributeOffset(V::VA_SKINNING);
			hasTangent = d.HasFlag(V::VF_TANGENT), hasColor = d.HasFlag(V::VF_COLORS);
			ok = stride >= 32 && d.HasFlag(V::VF_UV) && d.HasFlag(V::VF_NORMAL) && d.HasFlag(V::VF_SKINNED);
		}
	};

	ID3D11Buffer* MakeBuffer(const void* a_data, std::size_t a_size, std::uint32_t a_bind)
	{
		REX::W32::D3D11_BUFFER_DESC d{};
		d.byteWidth = static_cast<std::uint32_t>(a_size), d.usage = REX::W32::D3D11_USAGE_DEFAULT, d.bindFlags = a_bind;
		REX::W32::D3D11_SUBRESOURCE_DATA from{};
		from.sysMem = a_data;
		ID3D11Buffer* b = nullptr;
		RE::BSGraphics::Renderer::GetDevice()->CreateBuffer(&d, &from, &b);
		return b;
	}

	// The game keeps the triangles in two places; the right one gives no triangle that reaches across the whole body.
	std::vector<hood::Tri> Triangles(const RE::NiSkinPartition& a_part, const std::vector<V3>& a_at)
	{
		std::vector<hood::Tri> best;
		for (const bool drawn : { true, false }) {
			std::vector<hood::Tri> out;
			std::size_t            bad = 0;
			for (std::uint32_t q = 0; q < a_part.numPartitions; ++q) {
				const auto& p = a_part.partitions.data()[q];
				const auto* list = drawn ? (p.buffData ? p.buffData->rawIndexData : nullptr) : p.triList;
				for (std::uint32_t k = 0; list && k < p.triangles; ++k) {
					const hood::Tri t{ list[3 * k], list[3 * k + 1], list[3 * k + 2] };
					if (std::ranges::any_of(t, [&](int i) { return i >= static_cast<int>(a_at.size()); }) || Len(a_at[t[0]] - a_at[t[1]]) > 30 || Len(a_at[t[1]] - a_at[t[2]]) > 30) {
						++bad;
						continue;
					}
					out.push_back(t);
				}
			}
			if (!out.empty() && bad * 50 <= out.size() && out.size() > best.size()) best = std::move(out);
		}
		return best;
	}

	// Which bone of his each of a mesh's bones is, at rest. Ones we don't know (pauldrons and such) go with the nearest we do.
	struct Known
	{
		std::map<std::string, Xf>                           rest = PoseHook::Rest(true);
		std::map<std::string, RE::NiPointer<RE::NiAVObject>> nodes = PoseHook::Nodes();
		bool Find(const RE::NiSkinInstance& s, std::uint32_t k, std::string& a_name, Xf& a_rest) const
		{
			RE::NiAVObject* bone = s.bones ? s.bones[k] : nullptr;
			if (!bone) {
				const auto* w = WorldOf(s, k);
				if (!w) return false;
				float near = 1;
				for (const auto& [name, n] : nodes) {
					const float d = w == &n->world ? 0 : w->translate.GetDistance(n->world.translate);
					if (d < near) near = d, a_name = name;
				}
				if (a_name.empty()) return false;
				a_rest = rest.at(a_name);
				return true;
			}
			for (RE::NiAVObject* up = bone; up; up = up->parent) {
				const auto r = up->name.empty() ? rest.end() : rest.find(up->name.c_str());
				if (r == rest.end()) continue;
				a_name = r->first;
				const auto n = nodes.find(a_name);
				a_rest = up == bone || n == nodes.end() ? r->second : r->second * ToXf(n->second->world.Invert() * bone->world);
				return true;
			}
			return false;
		}
	};

	// Everything he has on, with skin and all, standing at rest.
	void Dressed(const RE::TESForm* a_but, const V3& a_head, std::vector<V3>& a_points, std::vector<hood::Tri>& a_tris)
	{
		auto*       body = RE::PlayerCharacter::GetSingleton()->Get3D(false);
		const Known known;
		if (!body || known.rest.empty()) return;
		const auto  worn = WornMeshes(a_but);
		std::string used, not_;
		RE::BSVisit::TraverseScenegraphGeometries(body, [&](RE::BSGeometry* g) {
			const auto name = Low(g);
			for (const auto skip : { "cloak"sv, "cape"sv, "virtual"sv, "collision"sv, "ground"sv, "hair"sv, "tail"sv, "beard"sv, "brow"sv, "eye"sv, "mouth"sv, "teeth"sv, "ovl"sv }) {
				if (name.find(skip) != name.npos) return Go::kContinue;
			}
			if (hair::Loose(g)) return not_ += " '" + name + "' hair or such;", Go::kContinue;
			const auto* skin = SkinOf(g);
			const auto  why = [&](const char* w) { not_ += " '" + name + "' " + w + ";"; return Go::kContinue; };
			if (!skin && name.find("head") != name.npos) return why("no skin");
			if (!skin || g->GetAppCulled() || std::ranges::find(worn, g) != worn.end() || (g->parent && (g->parent->name == "NGSHelmet" || g->parent->name == "NGSHood"))) return Go::kContinue;
			const Verts v(*skin);
			const auto  n = skin->skinData->GetBoneCount();
			if (!v.data || n > 255) return why("no points");
			std::vector<std::optional<RE::NiTransform>> at(n);
			for (std::uint32_t k = 0; k < n; ++k) {
				std::string bone;
				Xf          rest;
				if (known.Find(*skin, k, bone, rest)) at[k] = ToNi(rest) * skin->skinData->GetBoneDataSkinToBone(k);
			}
			auto*                       dyn = g->AsDynamicTriShape();
			const float*                loose = nullptr;
			if (dyn) {
				auto& d = dyn->GetDynamicTrishapeRuntimeData();
				if (!d.dynamicData || d.dataSize < v.count * 16) return why("no loose points");
				loose = static_cast<const float*>(d.dynamicData);
			}
			std::vector<V3> p(v.count);
			std::size_t     near = 0;
			for (std::uint32_t k = 0; k < v.count; ++k) {
				const RE::NiPoint3 own = loose ? RE::NiPoint3{ loose[4 * k], loose[4 * k + 1], loose[4 * k + 2] } : v.At(k);
				float              sum = 0;
				for (int q = 0; q < 4; ++q) {
					const float w = v.Weight(k, q);
					if (const auto b = v.Bone(k, q); w > 0 && b < n && at[b]) p[k] = p[k] + V(*at[b] * own) * w, sum += w;
				}
				p[k] = sum > 0.5f ? p[k] * (1 / sum) : V3{ 0, 0, -999 };
				near += Len(p[k] - a_head) < 35;
			}
			if (near < 3) return why("not near");
			const int base = static_cast<int>(a_points.size());
			for (const auto& t : Triangles(*skin->skinPartition, p)) {
				if (std::ranges::all_of(t, [&](int i) { return Len(p[i] - a_head) < 60; })) a_tris.push_back({ t[0] + base, t[1] + base, t[2] + base });
			}
			a_points.insert(a_points.end(), p.begin(), p.end());
			used += " '" + name + "'";
			return Go::kContinue;
		});
		if (Settings::Get().debugLog) logger::info("the hood lies on {} triangles of{}; left out:{}", a_tris.size(), used, not_);
		// His head can't always be read; then something like a skull will do.
		if (std::ranges::count_if(a_points, [&](const V3& p) { return p.z > a_head.z + 2 && Len(p - a_head) < 14; }) > 20) return;
		logger::info("no head to be read, a plain skull instead");
		const int     base = static_cast<int>(a_points.size());
		constexpr int kAround = 16, kUp = 10, kNeck = 5;  // from under his collar up the neck, then the skull
		std::vector<std::pair<V3, V3>> ring;  // middle, half widths
		for (int i = 0; i < kNeck; ++i) {
			const float u = static_cast<float>(i) / kNeck;
			ring.push_back({ { 0, -3.4f + 1.6f * u, -20 + 9 * u }, { 5.0f - 0.6f * u, 5.2f - 0.6f * u, 0 } });
		}
		for (int i = 2; i <= kUp; ++i) {
			const float u = kPi * i / kUp;
			ring.push_back({ { 0, 1.3f, -2.0f - 9.0f * std::cos(u) }, { 5.6f * std::sin(u), 8.0f * std::sin(u), 0 } });
		}
		for (std::size_t i = 0; i < ring.size(); ++i)
			for (int j = 0; j < kAround; ++j) {
				const float a = 2 * kPi * j / kAround;
				a_points.push_back(a_head + ring[i].first + V3{ ring[i].second.x * std::cos(a), ring[i].second.y * std::sin(a), 0 });
				if (i + 1 == ring.size()) continue;
				const int k = base + static_cast<int>(i) * kAround, n = (j + 1) % kAround;
				a_tris.push_back({ k + j, k + n, k + kAround + n }), a_tris.push_back({ k + j, k + kAround + n, k + kAround + j });
			}
	}

	auto& retired = *new std::vector<std::shared_ptr<Drape::Layer>>();
}

struct Drape::Layer
{
	RE::NiPointer<RE::NiSkinPartition> mine;
	Layout                             layout;
	std::vector<std::uint8_t>          bytes, palette;
	std::vector<std::uint16_t>         index, map;
	std::vector<float>                 weights;
	ID3D11Buffer *                     vb = nullptr, *ib = nullptr;
	RE::NiSkinPartition::Partition     was{};
	RE::BSGraphics::TriShape           wasBuffers{};
	std::uint32_t                      wasPartitions = 0, wasVertices = 0;

	// A copy of the partition of our own, pointed at buffers of our own. All points hang on the first bone: we move them ourselves.
	bool Fill(RE::NiSkinPartition& a_original)
	{
		RE::NiPointer<RE::NiObject> copy;
		a_original.CreateDeepCopy(copy);
		mine.reset(copy ? static_cast<RE::NiSkinPartition*>(copy.get()) : nullptr);
		if (!mine || !mine->numPartitions || !mine->partitions.data() || !mine->partitions.data()[0].buffData) {
			mine.reset();
			return false;
		}
		const std::size_t n = bytes.size() / layout.stride;
		map.resize(n), weights.assign(n * 4, 0.0f), palette.assign(n * 4, 0);
		for (std::size_t k = 0; k < n; ++k) map[k] = static_cast<std::uint16_t>(k), weights[4 * k] = 1;
		auto& p = mine->partitions.data()[0];
		was = p, wasBuffers.vertexBuffer = p.buffData->vertexBuffer, wasBuffers.indexBuffer = p.buffData->indexBuffer;
		wasBuffers.rawVertexData = p.buffData->rawVertexData, wasBuffers.rawIndexData = p.buffData->rawIndexData;
		wasPartitions = mine->numPartitions, wasVertices = mine->vertexCount;
		vb = MakeBuffer(bytes.data(), bytes.size(), REX::W32::D3D11_BIND_VERTEX_BUFFER);
		ib = MakeBuffer(index.data(), index.size() * 2, REX::W32::D3D11_BIND_INDEX_BUFFER);
		if (!vb || !ib) {
			Drop();
			return false;
		}
		p.buffData->vertexBuffer = vb, p.buffData->indexBuffer = ib;
		p.buffData->rawVertexData = bytes.data(), p.buffData->rawIndexData = index.data();
		p.vertices = static_cast<std::uint16_t>(n), p.triangles = static_cast<std::uint16_t>(index.size() / 3);
		if (p.triList) p.triList = index.data();
		if (p.vertexMap) p.vertexMap = map.data();
		if (p.weights) p.weights = weights.data();
		if (p.bonePalette) p.bonePalette = palette.data();
		mine->numPartitions = 1, mine->vertexCount = static_cast<std::uint32_t>(n);
		return true;
	}
	// The game shares one graphics context between threads and guards it with the renderer's lock. If somebody else has it we never
	// wait: whoever it is may be waiting for us, and then the game would stand still for good. The next frame will do.
	bool Send()
	{
		auto* renderer = RE::BSGraphics::Renderer::GetSingleton();
		if (!renderer || !vb) return true;
		if (!Watch::TryLock(renderer)) return false;
		REX::W32::ID3D11DeviceContext* context = nullptr;
		RE::BSGraphics::Renderer::GetDevice()->GetImmediateContext(&context);
		if (context) context->UpdateSubresource(vb, 0, nullptr, bytes.data(), 0, 0), context->Release();
		renderer->Unlock();
		return true;
	}
	void Drop()  // gives the copy its own memory back before the game frees it
	{
		if (mine) {
			auto& p = mine->partitions.data()[0];
			auto* b = p.buffData;
			p = was;
			b->vertexBuffer = wasBuffers.vertexBuffer, b->indexBuffer = wasBuffers.indexBuffer, b->rawVertexData = wasBuffers.rawVertexData, b->rawIndexData = wasBuffers.rawIndexData;
			mine->numPartitions = wasPartitions, mine->vertexCount = wasVertices;
			mine.reset();
		}
		if (vb) vb->Release();
		if (ib) ib->Release();
		vb = ib = nullptr;
	}
};

bool Drape::Folds(RE::TESObjectARMO* a_hood)
{
	const auto low = [](const char* t) {
		std::string s(t ? t : "");
		std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return s;
	};
	const auto has = [](const std::string& s, const char* w) { return s.find(w) != s.npos; };
	const auto name = low(a_hood->GetName());
	bool       guild = false, hooded = has(name, "hood") || has(name, "cowl"), sack = has(name, "execution");
	for (const auto* addon : a_hood->armorAddons) {
		for (int sex = 0; addon && sex < 2; ++sex) {
			const auto path = low(addon->bipedModels[sex].GetModel());
			const bool hoodish = has(path, "hood") || has(path, "cowl");
			hooded |= hoodish || has(path, "dragonpriesthelm") || has(path, "acolytemask");
			guild |= has(path, "thievesguild") && (hoodish || has(path, "hat")), sack |= has(path, "execution");
		}
	}
	return !sack && (guild || hooded);
}

void Drape::Hide(const RE::TESForm* a_hood, bool a_hide)
{
	// The mesh itself isn't marked as hidden, it goes under a node that is. Mods that fit his hair to what he wears, such as Dynamic
	// Helmet Hair, take a hidden mesh for one that's off, and let his hair out while ours is still on his head.
	static auto& covers = *new std::vector<RE::NiPointer<RE::NiNode>>();
	const auto&  biped = RE::PlayerCharacter::GetSingleton()->GetBiped(false);
	const auto   worn = [&](const RE::NiAVObject* o) { return biped && std::ranges::any_of(biped->objects, [&](const auto& b) { return b.partClone.get() == o; }); };
	if (a_hide) {
		if (!biped || !a_hood) return;
		for (const auto& b : biped->objects) {
			const RE::NiPointer<RE::NiAVObject> mesh = b.partClone;
			if (b.item != a_hood || !mesh || !mesh->parent || mesh->parent->name == "NGSHidden") continue;
			const RE::NiPointer<RE::NiNode> home(mesh->parent), cover(RE::NiNode::Create(1));
			if (!cover) continue;
			cover->name = "NGSHidden", cover->world = home->world;
			cover->SetAppCulled(true);
			home->DetachChild(mesh.get());
			cover->AttachChild(mesh.get(), true);
			home->AttachChild(cover.get(), true);
			covers.push_back(cover);
		}
		return;
	}
	for (const auto& cover : covers) {
		const RE::NiPointer<RE::NiNode>            home(cover->parent);
		std::vector<RE::NiPointer<RE::NiAVObject>> kept;
		for (const auto& child : cover->GetChildren()) {
			if (child) kept.push_back(child);
		}
		for (const auto& mesh : kept) {
			cover->DetachChild(mesh.get());
			if (home && worn(mesh.get())) home->AttachChild(mesh.get(), true);
		}
		if (home) home->DetachChild(cover.get());
	}
	covers.clear();
}

std::unique_ptr<Drape> Drape::From(std::vector<RE::BSGeometry*> a_meshes, std::unique_ptr<Drape> a_new, bool a_copy)
{
	const auto all = a_meshes.size();
	std::erase_if(a_meshes, [](auto* g) { return Sort(g) != What::kSoft; });
	if (Settings::Get().debugLog) logger::info("{} meshes, {} of them cloth", all, a_meshes.size());
	for (auto* g : a_meshes) {
		if (!a_new->Read(g, a_copy)) return nullptr;
	}
	if (a_meshes.empty()) return nullptr;
	if (std::ranges::none_of(a_new->bones, [](const Bone& b) { return b.head; })) return logger::warn("the hood doesn't hang on the head"), nullptr;
	return a_new;
}
std::unique_ptr<Drape> Drape::FromWorn(RE::TESObjectARMO* a_hood) { return From(WornMeshes(a_hood), std::make_unique<Drape>(), true); }
std::unique_ptr<Drape> Drape::FromFile(RE::TESObjectARMO* a_hood)
{
	auto d = std::make_unique<Drape>();
	auto all = FromModel(a_hood, d->kept);
	return From(std::move(all), std::move(d), false);
}
bool Drape::Soft(RE::TESObjectARMO* a_hood)
{
	return std::ranges::any_of(WornMeshes(a_hood), [](auto* g) { return Sort(g) == What::kSoft; });
}

bool Drape::Read(RE::BSGeometry* a_mesh, bool a_copy)
{
	const auto* skin = SkinOf(a_mesh);
	if (!skin) return false;
	const Known known;
	const auto  h = known.rest.find(kHead);
	const auto  n = skin->skinData->GetBoneCount();
	const Verts v(*skin);
	if (h == known.rest.end() || !v.data || n > 255 || a_mesh->AsDynamicTriShape()) {
		logger::warn("the hood's mesh can't be read");
		return false;
	}
	head = h->second;
	const Layout layout(skin->skinPartition->partitions.data()[0].buffData->vertexDesc);
	if (!layout.ok) return logger::warn("the hood's mesh has an unknown layout"), false;
	std::vector<RE::NiTransform> at(n);
	std::vector<int>             mine(n, -1);
	const std::size_t            before = bones.size();
	const auto                   bone = [&](const std::string& a_name, const Xf& a_rest) {
        const auto same = std::ranges::find_if(bones, [&](const Bone& o) { return o.name == a_name; });
        const int  i = static_cast<int>(same - bones.begin());
        if (same != bones.end()) return i;
        const auto node_ = known.nodes.find(a_name);
        if (node_ == known.nodes.end()) return -1;
        bones.push_back({ a_name, a_rest, node_->second, a_name == kHead || a_name.find("Neck") != a_name.npos });
        return i;
	};
	for (std::uint32_t k = 0; k < n; ++k) {
		// A mesh from the file names its bones itself; a worn one points at his. One that isn't his own goes with the one it hangs on.
		std::string name;
		Xf          rest;
		if (!known.Find(*skin, k, name, rest)) continue;
		at[k] = ToNi(rest) * skin->skinData->GetBoneDataSkinToBone(k);
		if ((mine[k] = bone(name, known.rest.at(name))) < 0) return logger::warn("he has no bone '{}'", name), false;
	}
	const auto spine = known.rest.find(kSpine);
	if (spine == known.rest.end() || (back = bone(kSpine, spine->second)) < 0) return false;
	const std::size_t nb = bones.size(), base = raw.size();
	if (nb != before && before) {  // room for the new ones
		std::vector<float> wider(base * nb, 0.0f);
		for (std::size_t k = 0; k < base; ++k) std::copy_n(hold.begin() + k * before, before, wider.begin() + k * nb);
		hold = std::move(wider);
	}
	hold.resize((base + v.count) * nb, 0.0f);
	std::vector<V3> here;
	for (std::uint32_t k = 0; k < v.count; ++k) {
		auto* p = const_cast<std::uint8_t*>(v.data) + std::size_t(k) * v.stride;
		auto* mineHold = hold.data() + (base + k) * nb;
		V3    sum, sn, st, sb;
		float all = 0;
		const RE::NiPoint3 own = v.At(k), on(FromByte(p[layout.normal]), FromByte(p[layout.normal + 1]), FromByte(p[layout.normal + 2]));
		RE::NiPoint3       ot, ob;
		if (layout.hasTangent) ot = { FromByte(p[layout.tangent]), FromByte(p[layout.tangent + 1]), FromByte(p[layout.tangent + 2]) }, ob = { At<float>(p, 12), FromByte(p[layout.normal + 3]), FromByte(p[layout.tangent + 3]) };
		for (int q = 0; q < 4; ++q) {
			const float w = v.Weight(k, q);
			const auto  b = v.Bone(k, q);
			if (w <= 0 || b >= n || mine[b] < 0) continue;
			sum = sum + V(at[b] * own) * w, all += w, mineHold[mine[b]] += w;
			sn = sn + V(at[b].rotate * on) * w, st = st + V(at[b].rotate * ot) * w, sb = sb + V(at[b].rotate * ob) * w;
		}
		if (all < 0.01f) return logger::warn("a point of the hood hangs on nothing"), false;
		for (std::size_t b = 0; b < nb; ++b) mineHold[b] /= all;
		here.push_back(sum * (1 / all)), rawN.push_back(Unit(sn)), rawT.push_back(Unit(st, {})), rawB.push_back(Unit(sb, {}));
		Point o;
		o.uv[0] = FromHalf(At<std::uint16_t>(p, layout.uv)), o.uv[1] = FromHalf(At<std::uint16_t>(p, layout.uv + 2));
		if (layout.hasColor) std::memcpy(o.color, p + layout.color, 4);
		first.push_back(o);
	}
	const auto drawn = Triangles(*skin->skinPartition, here);
	const int  start = static_cast<int>(base);
	for (const auto& t : drawn) tri.push_back({ t[0] + start, t[1] + start, t[2] + start });
	raw.insert(raw.end(), here.begin(), here.end());
	if (drawn.empty()) return logger::warn("the hood's triangles can't be read"), false;
	// Our own from here on, whatever the game does with his.
	auto& part = parts.emplace_back();
	part.from = start, part.to = static_cast<int>(raw.size());
	auto& source = part.source;
	source.reset(a_mesh);
	if (a_copy) {
		const RE::NiPointer<RE::NiObject> copy(a_mesh->Clone());
		source.reset(copy ? copy->AsGeometry() : nullptr);
		if (!source) return false;
		auto& d = source->GetGeometryRuntimeData();
		auto& o = a_mesh->GetGeometryRuntimeData();
		if (!d.skinInstance || d.skinInstance == o.skinInstance) d.skinInstance.reset(OwnSkin(*skin));
		if (!d.skinInstance || !d.skinInstance->bones || !d.skinInstance->boneWorldTransforms) return logger::error("the hood's copy has no skin of its own"), false;
		if (d.shaderProperty && d.shaderProperty == o.shaderProperty) {
			if (auto* own = d.shaderProperty->Clone()) {
				d.shaderProperty.reset(static_cast<RE::BSShaderProperty*>(own));
				d.shaderProperty->SetupGeometry(source.get()), d.shaderProperty->FinishSetupGeometry(source.get());
			}
		}
	}
	source->controllers.reset(), source->collisionObject.reset();
	if (Settings::Get().debugLog) {
		V3 lo = here[0], hi = lo;
		for (const V3& p : here) lo = { std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z) }, hi = { std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z) };
		logger::info("hood '{}': {} points, {} triangles, {} bones, from {:.0f} {:.0f} {:.0f} to {:.0f} {:.0f} {:.0f}, head at {:.0f} {:.0f} {:.0f}", a_mesh->name.c_str(), here.size(), drawn.size(), nb, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z, head.t.x, head.t.y, head.t.z);
	}
	return true;
}

void Drape::Fit(const RE::TESForm* a_hood)
{
	std::vector<V3>        p;
	std::vector<hood::Tri> t;
	const V3               middle = head.t + V3{ 0, 1.5f, 5 };
	Dressed(a_hood, middle, p, t);
	work = std::async(std::launch::async, [p = std::move(p), t = std::move(t), middle, raw = raw, tri = tri]() -> std::shared_ptr<Work> {
		try {
			const auto start = std::chrono::steady_clock::now();
			auto w = std::make_shared<Work>();
			w->cloth = Folded::Make(raw, tri, middle, p, t);
			if (w->cloth.at.empty()) return nullptr;
			for (const auto& q : w->cloth.at.back()) {
				if (!(std::abs(q.x) + std::abs(q.y) + std::abs(q.z) < 1000)) return nullptr;
			}
			w->sway.Build(w->cloth.at.back(), w->cloth.free, w->cloth.body), w->cloth.body = {};
			w->ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
			return w;
		} catch (const std::exception&) {
			return nullptr;
		}
	});
}

bool Drape::Ready()
{
	if (work.valid() && work.wait_for(0s) == std::future_status::ready) {
		if (const auto w = work.get()) {
			cloth = std::make_shared<const Folded>(std::move(w->cloth)), sway = std::move(w->sway);
			if (Settings::Get().debugLog) logger::info("the hood's fold took {:.0f} ms, {:.1f} s to play{}", w->ms, cloth->Length(), cloth->face > 0 ? ", a cloth over his face first" : "");
			if (!made && !(made = Make())) failed = true;
		} else {
			logger::warn("the hood can't be folded");
			failed = !made;
		}
	}
	return made && cloth && !failed;
}

// How the surface lies at every drawn point: its normal, and which way the texture runs.
void Drape::Frames(const std::vector<V3>& a_node, std::vector<std::array<V3, 3>>& a_out) const
{
	std::vector<V3> n(a_node.size()), t(points.size());
	for (const auto& f : cloth->mesh.t) {
		const int a = points[f[0]].node, b = points[f[1]].node, c = points[f[2]].node;
		const V3  u = a_node[b] - a_node[a], v = a_node[c] - a_node[a], x = Cross(u, v);
		n[a] = n[a] + x, n[b] = n[b] + x, n[c] = n[c] + x;
		const float du = points[f[1]].uv[0] - points[f[0]].uv[0], dv = points[f[1]].uv[1] - points[f[0]].uv[1], eu = points[f[2]].uv[0] - points[f[0]].uv[0], ev = points[f[2]].uv[1] - points[f[0]].uv[1];
		const V3    along = Unit((u * ev - v * dv) * (du * ev - eu * dv < 0 ? -1.0f : 1.0f), {}) * Len(x);
		for (int i : f) t[i] = t[i] + along;
	}
	a_out.resize(points.size());
	for (std::size_t k = 0; k < points.size(); ++k) {
		const V3 z = Unit(n[points[k].node]), x = Unit(t[k] - z * Dot(t[k], z), Unit(Cross(z, { 0.3f, 1, 0.2f }), { 1, 0, 0 }));
		a_out[k] = { x, Cross(z, x), z };
	}
}

bool Drape::Make()
{
	const auto&       shape = cloth->mesh;
	const auto&       weld = cloth->weld;
	const std::size_t count = shape.p.size(), nb = bones.size();
	if (count > 65000 || shape.t.size() > 65000) return false;
	// The finer mesh between the points of the modelled one.
	points = first, points.resize(count), hold.resize(count * nb), rawN.resize(count), rawT.resize(count), rawB.resize(count);
	for (std::size_t k = first.size(); k < count; ++k) {
		const auto [a, b] = shape.half[k];
		for (int q = 0; q < 2; ++q) points[k].uv[q] = (points[a].uv[q] + points[b].uv[q]) * 0.5f;
		for (int q = 0; q < 4; ++q) points[k].color[q] = static_cast<std::uint8_t>((points[a].color[q] + points[b].color[q]) / 2);
		for (std::size_t q = 0; q < nb; ++q) hold[k * nb + q] = (hold[a * nb + q] + hold[b * nb + q]) * 0.5f;
		rawN[k] = Unit(rawN[a] + rawN[b]), rawT[k] = Unit(rawT[a] + rawT[b], {}), rawB[k] = Unit(rawB[a] + rawB[b], {});
	}
	holdNode.assign(cloth->at[0].size() * nb, 0.0f);
	for (std::size_t k = 0; k < count; ++k) {
		points[k].node = weld[k];
		std::copy_n(hold.begin() + k * nb, nb, holdNode.begin() + weld[k] * nb);
	}
	std::vector<std::array<V3, 3>> f;
	Frames(cloth->at[0], f);
	for (std::size_t k = 0; k < count; ++k) {
		const auto in = [&](const V3& v) { return V3{ Dot(v, f[k][0]), Dot(v, f[k][1]), Dot(v, f[k][2]) }; };
		points[k].n = in(rawN[k]), points[k].t = in(rawT[k]), points[k].b = in(rawB[k]);
	}

	node.reset(RE::NiNode::Create(0));
	if (!node) return false;
	node->name = "NGSHood";
	node->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kFixedBound);
	for (auto& part : parts) {
		if (!Make(part)) return false;
	}
	kept.clear();
	if (Settings::Get().debugLog) logger::info("hood ready: {} points, {} triangles, {} meshes", count, shape.t.size(), parts.size());
	return true;
}

bool Drape::Make(Part& a_part)
{
	const auto g = a_part.source;
	auto&      d = g->GetGeometryRuntimeData();
	auto*      worn = SkinOf(g.get());
	if (!worn) return false;
	// Its share of the points: the modelled ones, and those put between two of them.
	const auto&      shape = cloth->mesh;
	std::vector<int> here(points.size(), -1);
	for (std::size_t k = 0; k < points.size(); ++k) {
		int o = static_cast<int>(k);
		while (o >= static_cast<int>(first.size())) o = shape.half[o][0];
		if (o >= a_part.from && o < a_part.to) here[k] = static_cast<int>(a_part.mine.size()), a_part.mine.push_back(static_cast<int>(k));
	}
	const std::size_t count = a_part.mine.size();
	a_part.layer = std::make_shared<Layer>();
	auto& l = *a_part.layer;
	l.layout = Layout(worn->skinPartition->partitions.data()[0].buffData->vertexDesc);
	l.bytes.assign(count * l.layout.stride, 0);
	for (std::size_t k = 0; k < count; ++k) {
		auto* p = l.bytes.data() + k * l.layout.stride;
		const auto& o = points[a_part.mine[k]];
		At<std::uint16_t>(p, l.layout.uv) = ToHalf(o.uv[0]), At<std::uint16_t>(p, l.layout.uv + 2) = ToHalf(o.uv[1]);
		if (l.layout.hasColor) std::memcpy(p + l.layout.color, o.color, 4);
		At<std::uint16_t>(p, l.layout.skin) = ToHalf(1.0f);
	}
	for (const auto& t : shape.t) {
		if (here[t[0]] < 0) continue;
		for (int i : t) l.index.push_back(static_cast<std::uint16_t>(here[i]));
	}
	if (!l.Fill(*worn->skinPartition)) return logger::error("couldn't copy the hood's mesh"), false;
	auto* skin = d.skinInstance.get();
	skin->skinPartition = l.mine;
	for (std::uint32_t k = 0; k < skin->skinData->GetBoneCount(); ++k) {  // so that a point lands where we say, seen from our node
		auto* bone = RE::NiNode::Create(0);
		bone->name = "NGSHoodBone";
		bone->local = skin->skinData->GetBoneDataSkinToBone(k).Invert();
		node->AttachChild(bone, true);
		skin->bones[k] = bone, skin->boneWorldTransforms[k] = &bone->world;
	}
	skin->rootParent = node.get();
	g->GetFlags().set(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kFixedBound);
	g->SetAppCulled(false);
	if (g->parent) g->parent->DetachChild(g.get());
	g->local = {};
	node->AttachChild(g.get(), true);
	a_part.geometry = g, a_part.source.reset();
	return true;
}

void Drape::Attach(RE::NiNode* a_root)
{
	if (!node || !a_root) return;
	Detach();
	const auto nodes = PoseHook::Nodes();  // he may have a new body
	for (auto& b : bones) {
		if (const auto n = nodes.find(b.name); n != nodes.end()) b.node = n->second;
	}
	for (auto& part : parts) {
		if (auto& shader = part.geometry->GetGeometryRuntimeData().shaderProperty) shader->fadeNode = a_root->AsFadeNode();
	}
	a_root->AttachChild(node.get(), true);
	lies = false;
}

void Drape::Detach()
{
	if (node && node->parent) node->parent->DetachChild(node.get());
}

void Drape::Place(float a_hood, float dt)
{
	if (!node || !node->parent || !made || !cloth) return;
	const std::size_t nb = bones.size();
	const float       late = a_hood - cloth->face, both[2]{ Lower::Loose(late), Lower::Mouth(a_hood) };  // the hood, the cloth over his face
	const auto        home = bones[back].node->world;
	node->local = node->parent->world.Invert() * home;
	RE::NiUpdateData u{};
	u.flags.set(RE::NiUpdateData::Flag::kDirty);
	node->Update(u);
	std::vector<RE::NiTransform> now(nb);  // from rest to now, seen from our node
	const auto                   in = home.Invert();
	for (std::size_t b = 0; b < nb; ++b) now[b] = in * bones[b].node->world * ToNi(bones[b].rest).Invert();
	// Once it's down it moves a little as he does.
	const float sways = sway.ok ? Settings::Get().hoodSway * Smooth((late - 0.9f) / 0.6f) : 0.0f;
	if (sways > 0) sway.Step(ToXf(home) * Inv(bones[back].rest), dt);
	else sway.Reset();
	std::vector<V3> at(cloth->at[0].size());
	V3              lo{ 1e9f, 1e9f, 1e9f }, hi{ -1e9f, -1e9f, -1e9f };
	for (std::size_t k = 0; k < at.size(); ++k) {
		const RE::NiPoint3 x = P(cloth->Node(static_cast<int>(k), a_hood));
		const float        loose = both[cloth->mouth[k] ? 1 : 0];
		float              rest = 0;
		for (std::size_t b = 0; b < nb; ++b) {
			float w = holdNode[k * nb + b];
			if (bones[b].head) rest += w * loose, w *= 1 - loose;
			if (w > 0 && static_cast<int>(b) != back) at[k] = at[k] + V(now[b] * x) * w;
			if (static_cast<int>(b) == back) rest += w;
		}
		if (rest > 0) at[k] = at[k] + V(now[back] * x) * rest;
		if (sways > 0) at[k] = at[k] + V(now[back].rotate * P(sway.Off(static_cast<int>(k)))) * sways;
		const V3& p = at[k];
		lo = { std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z) }, hi = { std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z) };
	}
	std::vector<std::array<V3, 3>> f;
	Frames(at, f);
	bool sent = true;
	for (auto& part : parts) {
		auto& l = *part.layer;
		for (std::size_t q = 0; q < part.mine.size(); ++q) {
			const auto  k = static_cast<std::size_t>(part.mine[q]);
			auto*       p = l.bytes.data() + q * l.layout.stride;
			const auto& o = points[k];
			const auto  out = [&](const V3& v) { return f[k][0] * v.x + f[k][1] * v.y + f[k][2] * v.z; };
			const V3 &  x = at[o.node], n = out(o.n);
			At<float>(p, 0) = x.x, At<float>(p, 4) = x.y, At<float>(p, 8) = x.z;
			p[l.layout.normal] = ToByte(n.x), p[l.layout.normal + 1] = ToByte(n.y), p[l.layout.normal + 2] = ToByte(n.z);
			if (l.layout.hasTangent) {
				const V3 t = out(o.t), b = out(o.b);
				p[l.layout.tangent] = ToByte(t.x), p[l.layout.tangent + 1] = ToByte(t.y), p[l.layout.tangent + 2] = ToByte(t.z);
				At<float>(p, 12) = b.x, p[l.layout.normal + 3] = ToByte(b.y), p[l.layout.tangent + 3] = ToByte(b.z);
			}
		}
		sent &= l.Send();
	}
	RE::NiBound b;
	b.center = home * P((lo + hi) * 0.5f), b.radius = Len(hi - lo) * 0.5f * home.scale + 12;
	node->worldBound = b;
	for (auto& part : parts) part.geometry->worldBound = b;
	lies = sent;
}

Drape::~Drape()
{
	Detach();
	for (auto& part : parts)
		if (part.layer) retired.push_back(std::move(part.layer));  // freed by Tidy once the game has let go of it
}

void Drape::Tidy()
{
	std::erase_if(retired, [](auto& l) {
		if (l->mine && l->mine->GetRefCount() > 1) return false;
		l->Drop();
		return true;
	});
}

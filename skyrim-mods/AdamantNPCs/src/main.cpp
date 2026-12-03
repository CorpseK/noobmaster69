// AdamantNPCs - SKSE plugin (no ESP): NPCs get perks from the skill trees
// (made for "Adamant - A Perk Overhaul"), based on their own skill levels,
// like a SPID distribution but without a hand-written list.
//
// How (at kDataLoaded, in memory only, nothing is written to the save):
//  1. The Adamant plugin file is read from Data/ to find PERK and MGEF records
//     (new or overriding vanilla) that carry Papyrus scripts (VMAD). Perks with
//     a script fragment, or whose ability entries use a scripted effect, are
//     never given, so NPCs never run the mod's scripts.
//     Perks that only make sense for the player (activation choices, select
//     spell / text, quest stage entries) are skipped too.
//  2. For every humanoid NPC base record that passes the filters (not unique /
//     essential / follower / child, not a template-driven spell list) and every
//     allowed skill tree where the NPC's skill is high enough, the tree is
//     walked from the root: a perk (and its next ranks) can be given when the
//     NPC meets its skill requirement and owns a parent perk. Each perk has a
//     deterministic roll (same result every launch) whose chance drops for
//     higher requirements. Perks per tree and per NPC are capped.
//     The NPC's skill comes from its base record, so PC-leveled NPCs do not get
//     more perks when the player levels up.
//
// Config: Data/SKSE/Plugins/AdamantNPCs.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <array>
#include <deque>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <zlib.h>

// Windows API headers must come after CommonLib.
#include <Windows.h>

using namespace std::literals;

namespace
{
	void SetupLog()
	{
		auto logDir = SKSE::log::log_directory();
		if (!logDir) {
			return;
		}
		auto path = *logDir / "AdamantNPCs.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	std::string Trim(std::string_view a_str)
	{
		const auto first = a_str.find_first_not_of(" \t\r\n");
		if (first == std::string_view::npos) {
			return {};
		}
		const auto last = a_str.find_last_not_of(" \t\r\n");
		return std::string(a_str.substr(first, last - first + 1));
	}

	std::string Lower(std::string a_str)
	{
		for (auto& c : a_str) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return a_str;
	}

	constexpr std::array<const char*, 18> kSkillNames{ "OneHanded", "TwoHanded", "Marksman", "Block", "Smithing",
		"HeavyArmor", "LightArmor", "Pickpocket", "Lockpicking", "Sneak", "Alchemy", "Speechcraft", "Alteration",
		"Conjuration", "Destruction", "Illusion", "Restoration", "Enchanting" };

	struct Config
	{
		std::string plugin = "Adamant.esp";
		bool requirePlugin = true;
		std::array<bool, 18> trees{};
		int minLevel = 5;
		int minSkill = 25;
		int chanceFirst = 60;
		int chanceLast = 15;
		int maxPerTree = 3;
		int maxTotal = 8;
		bool skipUnique = true;
		bool skipEssential = true;
		bool skipFollowers = true;
		bool requireScriptCheck = true;
		bool verbose = false;
		std::vector<std::pair<std::string, RE::FormID>> exclude;  // plugin name, local ID

		static std::string Path()
		{
			return (std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "AdamantNPCs.ini").string();
		}

		static std::vector<std::pair<std::string, std::string>> ReadSection(const char* a_section)
		{
			std::vector<std::pair<std::string, std::string>> result;
			std::vector<char> buf(32 * 1024);
			const auto len = GetPrivateProfileSectionA(a_section, buf.data(), static_cast<DWORD>(buf.size()), Path().c_str());
			for (std::size_t pos = 0; pos < len;) {
				std::string_view line(buf.data() + pos);
				pos += line.size() + 1;
				if (line.empty() || line.front() == ';' || line.front() == '#') {
					continue;
				}
				const auto eq = line.find('=');
				if (eq == std::string_view::npos) {
					result.emplace_back(Trim(line), "");
				} else {
					auto value = Trim(line.substr(eq + 1));
					if (const auto semi = value.find(';'); semi != std::string::npos) {
						value = Trim(std::string_view(value).substr(0, semi));
					}
					result.emplace_back(Trim(line.substr(0, eq)), std::move(value));
				}
			}
			return result;
		}

		void Load()
		{
			const auto path = Path();
			char buf[1024]{};
			GetPrivateProfileStringA("General", "sPlugin", plugin.c_str(), buf, sizeof(buf), path.c_str());
			plugin = Trim(buf);
			auto readInt = [&](const char* a_key, int a_default) {
				return static_cast<int>(GetPrivateProfileIntA("General", a_key, a_default, path.c_str()));
			};
			auto readBool = [&](const char* a_key, bool a_default) {
				return readInt(a_key, a_default ? 1 : 0) != 0;
			};
			requirePlugin = readBool("bRequirePlugin", requirePlugin);
			minLevel = readInt("iMinLevel", minLevel);
			minSkill = std::clamp(readInt("iMinSkill", minSkill), 0, 100);
			chanceFirst = std::clamp(readInt("iChanceFirstPerk", chanceFirst), 0, 100);
			chanceLast = std::clamp(readInt("iChanceLastPerk", chanceLast), 0, 100);
			maxPerTree = std::max(readInt("iMaxPerksPerTree", maxPerTree), 0);
			maxTotal = std::max(readInt("iMaxPerksTotal", maxTotal), 0);
			skipUnique = readBool("bSkipUnique", skipUnique);
			skipEssential = readBool("bSkipEssential", skipEssential);
			skipFollowers = readBool("bSkipFollowers", skipFollowers);
			requireScriptCheck = readBool("bRequireScriptCheck", requireScriptCheck);
			verbose = readBool("bVerboseLog", verbose);

			// sSkillTrees=OneHanded,TwoHanded,...
			const std::string defaults =
				"OneHanded,TwoHanded,Marksman,Block,HeavyArmor,LightArmor,Sneak,Alteration,Conjuration,Destruction,Illusion,Restoration";
			buf[0] = '\0';
			GetPrivateProfileStringA("General", "sSkillTrees", defaults.c_str(), buf, sizeof(buf), path.c_str());
			const auto list = Lower(Trim(buf));
			trees.fill(false);
			std::size_t start = 0;
			while (start <= list.size()) {
				const auto comma = list.find(',', start);
				const auto item = Trim(std::string_view(list).substr(start, comma == std::string::npos ? std::string::npos : comma - start));
				for (std::size_t i = 0; i < kSkillNames.size(); ++i) {
					if (item == Lower(kSkillNames[i])) {
						trees[i] = true;
					}
				}
				if (comma == std::string::npos) {
					break;
				}
				start = comma + 1;
			}

			// [ExcludePerk]  AnyName=0x00ABCD|Plugin.esp   (default plugin: Skyrim.esm)
			for (const auto& [key, value] : ReadSection("ExcludePerk")) {
				const auto text = value.empty() ? key : value;
				const auto bar = text.find('|');
				const auto idText = Trim(std::string_view(text).substr(0, bar));
				const auto file = bar == std::string::npos ? "Skyrim.esm"s : Trim(std::string_view(text).substr(bar + 1));
				try {
					exclude.emplace_back(file, static_cast<RE::FormID>(std::stoul(idText, nullptr, 16) & 0x00FFFFFF));
				} catch (...) {
				}
			}
		}
	};

	Config g_config;

	// --- Deterministic roll ----------------------------------------------------
	std::uint64_t Mix(std::uint64_t a_x)
	{
		a_x += 0x9E3779B97F4A7C15ull;
		a_x = (a_x ^ (a_x >> 30)) * 0xBF58476D1CE4E5B9ull;
		a_x = (a_x ^ (a_x >> 27)) * 0x94D049BB133111EBull;
		return a_x ^ (a_x >> 31);
	}

	// --- Read the plugin file: which PERK / MGEF records carry scripts (VMAD)? -
	namespace PluginScan
	{
		struct Reader
		{
			const std::vector<char>& data;

			template <class T>
			T Get(std::size_t a_pos) const
			{
				T v{};
				if (a_pos + sizeof(T) <= data.size()) {
					std::memcpy(&v, data.data() + a_pos, sizeof(T));
				}
				return v;
			}
			bool Is(std::size_t a_pos, const char* a_tag) const
			{
				return a_pos + 4 <= data.size() && std::memcmp(data.data() + a_pos, a_tag, 4) == 0;
			}
		};

		// True if the subrecord block has a VMAD with at least one script (or a perk fragment).
		bool HasScripts(const char* a_body, std::size_t a_size, bool a_perk)
		{
			std::size_t p = 0;
			std::uint32_t bigSize = 0;
			while (p + 6 <= a_size) {
				const char* tag = a_body + p;
				std::uint16_t size16 = 0;
				std::memcpy(&size16, a_body + p + 4, 2);
				p += 6;
				std::size_t size = size16;
				if (std::memcmp(tag, "XXXX", 4) == 0) {
					std::memcpy(&bigSize, a_body + p, 4);
					p += size;
					continue;
				}
				if (bigSize) {
					size = bigSize;
					bigSize = 0;
				}
				if (std::memcmp(tag, "VMAD", 4) == 0 && size >= 6 && p + 6 <= a_size) {
					std::uint16_t scriptCount = 0;
					std::memcpy(&scriptCount, a_body + p + 4, 2);
					// A PERK VMAD with no script but extra data still holds fragments: treat any VMAD as scripted.
					return a_perk || scriptCount > 0;
				}
				p += size;
			}
			return false;
		}

		// Scripted PERK / MGEF records in the plugin (new ones or overrides), resolved to forms.
		std::optional<std::unordered_set<RE::TESForm*>> ScriptedForms(const std::string& a_plugin)
		{
			const auto path = std::filesystem::current_path() / "Data" / a_plugin;
			std::ifstream file(path, std::ios::binary);
			if (!file) {
				SKSE::log::warn("Cannot open {} to check scripts", path.string());
				return std::nullopt;
			}
			std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			Reader r{ data };
			if (!r.Is(0, "TES4")) {
				SKSE::log::warn("{} is not a plugin file", path.string());
				return std::nullopt;
			}

			// Master list: the top byte of a form ID indexes it; == count means the plugin itself.
			const auto headerSize = r.Get<std::uint32_t>(4);
			std::vector<std::string> masters;
			{
				std::size_t p = 24;
				const std::size_t end = 24 + headerSize;
				while (p + 6 <= end && p + 6 <= data.size()) {
					const auto size = r.Get<std::uint16_t>(p + 4);
					if (r.Is(p, "MAST") && p + 6 + size <= data.size()) {
						masters.emplace_back(data.data() + p + 6, strnlen(data.data() + p + 6, size));
					}
					p += 6 + size;
				}
			}

			auto* dh = RE::TESDataHandler::GetSingleton();
			std::unordered_set<RE::TESForm*> scripted;
			std::size_t perks = 0, effects = 0, scriptedPerks = 0, scriptedEffects = 0;
			std::size_t p = 24 + headerSize;
			while (p + 24 <= data.size()) {
				const auto size = r.Get<std::uint32_t>(p + 4);
				if (r.Is(p, "GRUP")) {
					p += 24;  // descend
					continue;
				}
				const auto flags = r.Get<std::uint32_t>(p + 8);
				const auto formID = r.Get<std::uint32_t>(p + 12);
				const std::size_t bodyPos = p + 24;
				if (bodyPos + size > data.size()) {
					break;
				}
				const bool isPerk = r.Is(p, "PERK");
				if (isPerk || r.Is(p, "MGEF")) {
					(isPerk ? perks : effects)++;
					bool hasScripts = false;
					if (flags & 0x00040000) {  // compressed
						const auto rawSize = r.Get<std::uint32_t>(bodyPos);
						std::vector<char> raw(rawSize);
						uLongf outLen = rawSize;
						if (size >= 4 && uncompress(reinterpret_cast<Bytef*>(raw.data()), &outLen,
											 reinterpret_cast<const Bytef*>(data.data() + bodyPos + 4), size - 4) == Z_OK) {
							hasScripts = HasScripts(raw.data(), outLen, isPerk);
						} else {
							hasScripts = true;  // cannot tell: treat as scripted
						}
					} else {
						hasScripts = HasScripts(data.data() + bodyPos, size, isPerk);
					}
					if (hasScripts) {
						const auto index = formID >> 24;
						const auto& owner = index < masters.size() ? masters[index] : a_plugin;
						if (auto* form = dh->LookupForm(formID & 0x00FFFFFF, owner)) {
							scripted.insert(form);
							(isPerk ? scriptedPerks : scriptedEffects)++;
						}
					}
				}
				p = bodyPos + size;
			}
			SKSE::log::info("Read {}: {} perks ({} with scripts), {} magic effects ({} with scripts)", a_plugin, perks,
				scriptedPerks, effects, scriptedEffects);
			return scripted;
		}
	}

	// --- Perk checks ------------------------------------------------------------
	std::optional<std::unordered_set<RE::TESForm*>> g_scripted;
	std::unordered_set<RE::BGSPerk*> g_excluded;
	std::unordered_map<RE::BGSPerk*, std::string> g_skipReason;  // cached

	// Why a perk must not be given to NPCs ("" = fine).
	const std::string& PerkSkipReason(RE::BGSPerk* a_perk)
	{
		if (auto it = g_skipReason.find(a_perk); it != g_skipReason.end()) {
			return it->second;
		}
		std::string why;
		if (g_excluded.contains(a_perk)) {
			why = "[ExcludePerk]";
		} else if (g_scripted && g_scripted->contains(a_perk)) {
			why = "has script fragments";
		}
		for (auto* entry : a_perk->perkEntries) {
			if (!why.empty() || !entry) {
				break;
			}
			switch (entry->GetType()) {
			case RE::PERK_ENTRY_TYPE::kQuest:
				why = "quest stage entry";
				break;
			case RE::PERK_ENTRY_TYPE::kAbility:
				if (auto* spell = static_cast<RE::BGSAbilityPerkEntry*>(entry)->ability) {
					for (auto* effect : spell->effects) {
						auto* mgef = effect ? effect->baseEffect : nullptr;
						if (mgef && ((g_scripted && g_scripted->contains(mgef)) ||
										mgef->GetArchetype() == RE::EffectSetting::Archetype::kScript)) {
							why = std::format("ability effect '{}' has scripts", mgef->GetName());
							break;
						}
					}
				}
				break;
			case RE::PERK_ENTRY_TYPE::kEntryPoint:
				{
					using F = RE::BGSEntryPointFunction::ENTRY_POINT_FUNCTION;
					const auto fn = static_cast<RE::BGSEntryPointPerkEntry*>(entry)->entryData.function.get();
					if (fn == F::kAddActivateChoice || fn == F::kSelectSpell || fn == F::kSelectText ||
						fn == F::kSetText) {
						why = "player-only entry (activate / select / text)";
					}
					break;
				}
			default:
				break;
			}
		}
		return g_skipReason.emplace(a_perk, std::move(why)).first->second;
	}

	// Skill needed for the perk (GetBaseActorValue <skill> >= N in its conditions), 0 if none.
	float RequiredSkill(RE::BGSPerk* a_perk, RE::ActorValue a_skill)
	{
		for (auto* item = a_perk->perkConditions.head; item; item = item->next) {
			const auto& fd = item->data.functionData;
			const auto fn = fd.function.get();
			if (fn != RE::FUNCTION_DATA::FunctionID::kGetBaseActorValue && fn != RE::FUNCTION_DATA::FunctionID::kGetActorValue) {
				continue;
			}
			if (static_cast<RE::ActorValue>(reinterpret_cast<std::uintptr_t>(fd.params[0])) != a_skill) {
				continue;
			}
			if (item->data.flags.global) {
				return item->data.comparisonValue.g ? item->data.comparisonValue.g->value : 0.0f;
			}
			return item->data.comparisonValue.f;
		}
		return 0.0f;
	}

	struct TreePerk
	{
		RE::BGSPerk* perk;
		std::vector<RE::BGSPerk*> parents;  // rank-1 perks of parent nodes; empty = root child
	};
	std::array<std::vector<TreePerk>, 18> g_trees;  // per skill, breadth-first order

	std::size_t CollectTrees()
	{
		std::size_t total = 0;
		for (std::size_t i = 0; i < 18; ++i) {
			if (!g_config.trees[i]) {
				continue;
			}
			const auto av = static_cast<RE::ActorValue>(static_cast<int>(RE::ActorValue::kOneHanded) + static_cast<int>(i));
			auto* info = RE::ActorValueList::GetActorValueInfo(av);
			auto* root = info ? info->perkTree : nullptr;
			if (!root) {
				SKSE::log::warn("{}: no perk tree", kSkillNames[i]);
				continue;
			}
			std::set<RE::BGSSkillPerkTreeNode*> seen{ root };
			std::deque<RE::BGSSkillPerkTreeNode*> queue{ root };
			std::size_t usable = 0, skipped = 0;
			while (!queue.empty()) {
				auto* node = queue.front();
				queue.pop_front();
				for (auto* child : node->children) {
					if (child && seen.insert(child).second) {
						queue.push_back(child);
					}
				}
				if (node == root || !node->perk) {
					continue;
				}
				TreePerk tp{ node->perk, {} };
				for (auto* parent : node->parents) {
					if (parent && parent != root && parent->perk) {
						tp.parents.push_back(parent->perk);
					}
				}
				g_trees[i].push_back(std::move(tp));
				++usable;
				for (auto* rank = node->perk; rank; rank = rank->nextPerk) {
					if (const auto& why = PerkSkipReason(rank); !why.empty()) {
						++skipped;
						SKSE::log::info("  {} skip {:08X} '{}': {}", kSkillNames[i], rank->GetFormID(), rank->GetName(), why);
					} else if (g_config.verbose) {
						SKSE::log::info("  {} use  {:08X} '{}' (skill {})", kSkillNames[i], rank->GetFormID(),
							rank->GetName(), RequiredSkill(rank, av));
					}
					if (rank->nextPerk == node->perk) {
						break;
					}
				}
			}
			SKSE::log::info("{}: {} perk nodes, {} rank(s) skipped", kSkillNames[i], usable, skipped);
			total += usable;
		}
		return total;
	}

	// --- NPC filters -----------------------------------------------------------
	RE::BGSKeyword* g_actorTypeNPC = nullptr;
	RE::TESFaction* g_potentialFollower = nullptr;
	RE::TESFaction* g_currentFollower = nullptr;

	bool InFaction(RE::TESNPC* a_npc, RE::TESFaction* a_faction)
	{
		if (!a_faction) {
			return false;
		}
		for (auto& entry : a_npc->factions) {
			if (entry.faction == a_faction && entry.rank >= 0) {
				return true;
			}
		}
		return false;
	}

	std::string_view SkipReason(RE::TESNPC* a_npc)
	{
		if (a_npc->GetFormID() == 0x7) {
			return "player";
		}
		auto* race = a_npc->race;
		if (!race || !g_actorTypeNPC || !race->HasKeyword(g_actorTypeNPC)) {
			return "not humanoid";
		}
		if (race->IsChildRace()) {
			return "child";
		}
		if (a_npc->UsesTemplate() &&
			a_npc->actorData.templateUseFlags.all(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kSpells)) {
			return "spells from template";
		}
		if (g_config.skipUnique && a_npc->IsUnique()) {
			return "unique";
		}
		if (g_config.skipEssential && (a_npc->IsEssential() || a_npc->IsProtected())) {
			return "essential/protected";
		}
		if (g_config.skipFollowers && (InFaction(a_npc, g_potentialFollower) || InFaction(a_npc, g_currentFollower))) {
			return "follower";
		}
		const int level = a_npc->HasPCLevelMult() ? std::max<int>(a_npc->actorData.calcLevelMin, 1) : a_npc->actorData.level;
		if (level < g_config.minLevel) {
			return "level";
		}
		return {};
	}

	int Chance(float a_required)
	{
		const float t = std::clamp(a_required / 100.0f, 0.0f, 1.0f);
		return static_cast<int>(std::lround(g_config.chanceFirst + (g_config.chanceLast - g_config.chanceFirst) * t));
	}

	void Distribute()
	{
		std::map<RE::BGSPerk*, std::size_t> perPerk;
		std::size_t checked = 0, eligible = 0, npcsWithPerks = 0, perksGiven = 0;

		for (auto* npc : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESNPC>()) {
			if (!npc) {
				continue;
			}
			++checked;
			if (const auto reason = SkipReason(npc); !reason.empty()) {
				continue;
			}
			++eligible;

			int total = 0;
			std::string given;
			for (std::size_t i = 0; i < 18 && total < g_config.maxTotal; ++i) {
				if (!g_config.trees[i] || g_trees[i].empty()) {
					continue;
				}
				const float skill = npc->playerSkills.values[i];
				if (skill < static_cast<float>(g_config.minSkill)) {
					continue;
				}
				const auto av = static_cast<RE::ActorValue>(static_cast<int>(RE::ActorValue::kOneHanded) + static_cast<int>(i));
				int inTree = 0;
				for (const auto& tp : g_trees[i]) {
					if (inTree >= g_config.maxPerTree || total >= g_config.maxTotal) {
						break;
					}
					// Needs a parent perk (or sits right under the root).
					if (!tp.parents.empty()) {
						bool hasParent = false;
						for (auto* parent : tp.parents) {
							if (npc->GetPerkIndex(parent)) {
								hasParent = true;
								break;
							}
						}
						if (!hasParent) {
							continue;
						}
					}
					// Rank 1, then the next ranks while the NPC qualifies and the roll succeeds.
					for (auto* rank = tp.perk; rank && inTree < g_config.maxPerTree && total < g_config.maxTotal;
						 rank = rank->nextPerk) {
						if (npc->GetPerkIndex(rank)) {
							if (rank->nextPerk == tp.perk) {
								break;
							}
							continue;  // already has it (vanilla), go to next rank
						}
						if (!PerkSkipReason(rank).empty()) {
							break;
						}
						const float required = RequiredSkill(rank, av);
						if (required > skill) {
							break;
						}
						const auto roll = Mix((static_cast<std::uint64_t>(npc->GetFormID()) << 32) ^ rank->GetFormID());
						if (static_cast<int>(roll % 100) >= Chance(required)) {
							break;
						}
						if (!npc->AddPerk(rank, 1)) {
							break;
						}
						++inTree;
						++total;
						++perPerk[rank];
						if (g_config.verbose) {
							given += std::format(" [{}]", rank->GetName());
						}
						if (rank->nextPerk == tp.perk) {
							break;
						}
					}
				}
			}
			if (total > 0) {
				++npcsWithPerks;
				perksGiven += total;
				if (g_config.verbose) {
					SKSE::log::info("  {:08X} '{}' <-{}", npc->GetFormID(), npc->GetName(), given);
				}
			}
		}

		SKSE::log::info("NPCs: {} checked, {} eligible, {} got perks ({} perks in total)", checked, eligible,
			npcsWithPerks, perksGiven);
		for (auto& [perk, count] : perPerk) {
			SKSE::log::info("  '{}' {:08X}: {} NPC(s)", perk->GetName(), perk->GetFormID(), count);
		}
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type != SKSE::MessagingInterface::kDataLoaded) {
			return;
		}
		g_config.Load();
		std::string trees;
		for (std::size_t i = 0; i < 18; ++i) {
			if (g_config.trees[i]) {
				trees += std::string(trees.empty() ? "" : ",") + kSkillNames[i];
			}
		}
		SKSE::log::info(
			"Config: plugin='{}' trees={} minLevel={} minSkill={} chance {}%->{}% maxPerTree={} maxTotal={} "
			"skipUnique={} skipEssential={} skipFollowers={}",
			g_config.plugin, trees, g_config.minLevel, g_config.minSkill, g_config.chanceFirst, g_config.chanceLast,
			g_config.maxPerTree, g_config.maxTotal, g_config.skipUnique, g_config.skipEssential, g_config.skipFollowers);

		auto* dh = RE::TESDataHandler::GetSingleton();
		const bool loaded = dh->LookupModByName(g_config.plugin) != nullptr;
		if (!loaded && g_config.requirePlugin) {
			SKSE::log::warn("'{}' is not loaded - nothing to do (bRequirePlugin=1)", g_config.plugin);
			return;
		}
		if (loaded) {
			g_scripted = PluginScan::ScriptedForms(g_config.plugin);
			if (!g_scripted && g_config.requireScriptCheck) {
				SKSE::log::error("Could not check the plugin for scripts - no perk is given (bRequireScriptCheck=1)");
				return;
			}
		}
		for (const auto& [file, id] : g_config.exclude) {
			if (auto* perk = dh->LookupForm<RE::BGSPerk>(id, file)) {
				g_excluded.insert(perk);
			} else {
				SKSE::log::warn("[ExcludePerk] {:06X} in '{}' not found", id, file);
			}
		}
		g_actorTypeNPC = dh->LookupForm<RE::BGSKeyword>(0x013794, "Skyrim.esm"sv);
		g_potentialFollower = dh->LookupForm<RE::TESFaction>(0x05C84D, "Skyrim.esm"sv);
		g_currentFollower = dh->LookupForm<RE::TESFaction>(0x05C84E, "Skyrim.esm"sv);

		SKSE::log::info("Perk trees:");
		if (CollectTrees() == 0) {
			SKSE::log::warn("No perk tree found - nothing to do");
			return;
		}
		Distribute();
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 1, 0, 0 },
	.Name = "AdamantNPCs"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("AdamantNPCs v0.1.0 loading (game {})", a_skse->RuntimeVersion().string());

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}

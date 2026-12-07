// WintersunNPCs - SKSE plugin (no ESP): NPCs follow a deity from
// "Wintersun - Faiths of Skyrim" and get that deity's Follower gift (the first,
// weaker tier). Who follows whom is decided by rules in the INI (faction / race
// -> deity), e.g. Vigilants of Stendarr -> Stendarr, Stormcloaks -> Talos,
// vampires -> Molag Bal, Orcs -> Malacath.
//
// How (at kDataLoaded, in memory only, nothing is written to the save):
//  1. Read the Wintersun plugin file from Data/ to get EditorIDs of SPEL/PERK
//     records and to find MGEF/PERK records that carry Papyrus scripts (VMAD).
//     Read Skyrim.esm + DLC files (FACT/RACE groups only) so the INI can name
//     factions and races by EditorID.
//  2. For every rule, find the gift: by EditorID, by form ID, or by its in-game
//     name (spell name, effect name or perk name). Gifts that use scripts are
//     skipped (NPCs never run Wintersun scripts).
//  3. Every humanoid NPC base record that passes the filters is checked against
//     the rules in INI order; the first rule whose faction/race matches decides
//     (one deity per NPC). A deterministic roll (same every launch) of the rule's
//     chance gives the gift: ability -> base NPC spell list, perk -> base NPC perks.
//     Leveled NPCs (spells/perks from a template, e.g. most Stormcloak soldiers
//     and Vigilants) are skipped here: their template is not in the faction.
//     When such an actor loads, the engine has built a per-reference base NPC
//     (FF......) from its templates; the same rules (actor's own factions, race,
//     level, a roll on the reference ID) put the gift on that base (bLeveledNPCs).
//  4. Wintersun scales gifts with favor stored in the unused actor values
//     VoicePoints/VoiceRate. NPCs have 0 there, so a small hook on
//     Character::GetActorValue returns a configured favor for NPCs that hold a
//     gift (the player is a PlayerCharacter and is never affected).
//
// Config: Data/SKSE/Plugins/WintersunNPCs.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <array>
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
		auto path = *logDir / "WintersunNPCs.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	// --- Small string helpers ----------------------------------------------------
	std::string Trim(std::string_view a_str)
	{
		const auto first = a_str.find_first_not_of(" \t\r\n");
		if (first == std::string_view::npos) {
			return {};
		}
		const auto last = a_str.find_last_not_of(" \t\r\n");
		return std::string(a_str.substr(first, last - first + 1));
	}

	std::string Lower(std::string_view a_str)
	{
		std::string out(a_str);
		for (auto& c : out) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return out;
	}

	// Lower case, curly apostrophes (UTF-8 ’ ‘ ʼ) -> ', trimmed. For name matching.
	std::string NormName(std::string_view a_str)
	{
		std::string s(a_str);
		for (const auto* curly : { "\xE2\x80\x99", "\xE2\x80\x98", "\xCA\xBC" }) {
			for (auto pos = s.find(curly); pos != std::string::npos; pos = s.find(curly)) {
				s.replace(pos, std::strlen(curly), "'");
			}
		}
		return Lower(Trim(s));
	}

	std::vector<std::string> SplitList(std::string_view a_text)
	{
		std::vector<std::string> out;
		std::size_t start = 0;
		while (start <= a_text.size()) {
			auto end = a_text.find(',', start);
			if (end == std::string_view::npos) {
				end = a_text.size();
			}
			if (auto item = Trim(a_text.substr(start, end - start)); !item.empty()) {
				out.push_back(std::move(item));
			}
			start = end + 1;
		}
		return out;
	}

	std::optional<RE::FormID> ParseHex(std::string_view a_text)
	{
		auto t = Trim(a_text);
		if (t.size() < 3 || t[0] != '0' || (t[1] != 'x' && t[1] != 'X')) {
			return std::nullopt;
		}
		try {
			return static_cast<RE::FormID>(std::stoul(t, nullptr, 16) & 0x00FFFFFF);
		} catch (...) {
			return std::nullopt;
		}
	}

	// --- Config -------------------------------------------------------------------
	struct RuleConfig
	{
		std::string name;     // section name without "Rule."
		std::string deity;    // only for the log
		std::string ability;  // EditorID | 0xLocalID | in-game name
		std::vector<std::string> factions;
		std::vector<std::string> races;
		int chancePercent = 30;
		int minLevel = 1;
	};

	struct Config
	{
		std::string plugin = "Wintersun - Faiths of Skyrim.esp";
		std::vector<std::string> extraPlugins;  // extra files scanned for FACT/RACE EditorIDs
		bool skipUnique = false;
		bool skipEssential = true;
		bool skipProtected = false;
		bool skipFollowers = true;
		bool allowScripted = false;
		bool requireScriptCheck = true;
		int favorPercent = 30;
		float favorValue = -1.0f;  // < 0: derive from the gift's conditions
		float favorRateMax = 10.0f;  // VoiceRate at 100% favor (Wintersun: VoiceRate = favor * 0.1)
		bool verbose = false;
		bool leveledNPCs = true;
		std::vector<RuleConfig> rules;

		static std::string Path()
		{
			return (std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "WintersunNPCs.ini").string();
		}

		static std::string ReadString(const char* a_section, const char* a_key, const std::string& a_default)
		{
			char buf[1024]{};
			GetPrivateProfileStringA(a_section, a_key, a_default.c_str(), buf, sizeof(buf), Path().c_str());
			return Trim(buf);
		}

		static int ReadInt(const char* a_section, const char* a_key, int a_default)
		{
			return static_cast<int>(GetPrivateProfileIntA(a_section, a_key, a_default, Path().c_str()));
		}

		void Load()
		{
			plugin = ReadString("General", "sPlugin", plugin);
			extraPlugins = SplitList(ReadString("General", "sExtraPlugins", ""));
			auto readBool = [](const char* a_key, bool a_default) { return ReadInt("General", a_key, a_default ? 1 : 0) != 0; };
			skipUnique = readBool("bSkipUnique", skipUnique);
			skipEssential = readBool("bSkipEssential", skipEssential);
			skipProtected = readBool("bSkipProtected", skipProtected);
			skipFollowers = readBool("bSkipFollowers", skipFollowers);
			allowScripted = readBool("bAllowScripted", allowScripted);
			requireScriptCheck = readBool("bRequireScriptCheck", requireScriptCheck);
			favorPercent = std::clamp(ReadInt("Favor", "iFavorPercent", favorPercent), 0, 100);
			try {
				favorValue = std::stof(ReadString("Favor", "fFavorValue", "-1"));
			} catch (...) {
				favorValue = -1.0f;
			}
			try {
				favorRateMax = std::max(0.0f, std::stof(ReadString("Favor", "fFavorRateMax", "10")));
			} catch (...) {
				favorRateMax = 10.0f;
			}
			verbose = readBool("bVerboseLog", verbose);
			leveledNPCs = readBool("bLeveledNPCs", leveledNPCs);

			// Rules: every [Rule.<Name>] section, in file order.
			std::vector<char> names(64 * 1024);
			const auto len = GetPrivateProfileSectionNamesA(names.data(), static_cast<DWORD>(names.size()), Path().c_str());
			for (std::size_t pos = 0; pos < len;) {
				std::string section(names.data() + pos);
				pos += section.size() + 1;
				if (Lower(section).rfind("rule.", 0) != 0) {
					continue;
				}
				const auto* s = section.c_str();
				if (ReadInt(s, "Enabled", 1) == 0) {
					continue;
				}
				RuleConfig rule;
				rule.name = section.substr(5);
				rule.deity = ReadString(s, "Deity", rule.name);
				rule.ability = ReadString(s, "Ability", "");
				rule.factions = SplitList(ReadString(s, "Factions", ""));
				rule.races = SplitList(ReadString(s, "Races", ""));
				rule.chancePercent = std::clamp(ReadInt(s, "Chance", rule.chancePercent), 0, 100);
				rule.minLevel = ReadInt(s, "MinLevel", rule.minLevel);
				rules.push_back(std::move(rule));
			}
		}
	};

	Config g_config;

	// --- Deterministic roll -----------------------------------------------------
	std::uint64_t Mix(std::uint64_t a_x)
	{
		a_x += 0x9E3779B97F4A7C15ull;
		a_x = (a_x ^ (a_x >> 30)) * 0xBF58476D1CE4E5B9ull;
		a_x = (a_x ^ (a_x >> 27)) * 0x94D049BB133111EBull;
		return a_x ^ (a_x >> 31);
	}

	std::uint64_t HashText(std::string_view a_text)
	{
		std::uint64_t h = 1469598103934665603ull;
		for (const char c : a_text) {
			h = (h ^ static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(c)))) * 1099511628211ull;
		}
		return h;
	}

	// --- Plugin file reader ------------------------------------------------------
	// Streams a plugin file: top-level groups of unwanted record types are skipped
	// with a seek, so even Skyrim.esm is read in a fraction of a second.
	namespace PluginScan
	{
		struct Record
		{
			std::string type;   // "SPEL", "FACT", ...
			std::string owner;  // file the record belongs to (itself or one of its masters)
			RE::FormID localID;
			std::string edid;
			bool scripted;  // has a VMAD with at least one script
		};

		struct Result
		{
			std::vector<std::string> masters;
			std::vector<Record> records;
		};

		// EditorID + "has scripts" from a subrecord block.
		void ParseSubrecords(const char* a_body, std::size_t a_size, std::string& a_edid, bool& a_scripted)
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
				if (p + size > a_size) {
					break;
				}
				if (std::memcmp(tag, "EDID", 4) == 0 && size > 0) {
					a_edid.assign(a_body + p, strnlen(a_body + p, size));
				} else if (std::memcmp(tag, "VMAD", 4) == 0 && size >= 6) {
					std::uint16_t scriptCount = 0;
					std::memcpy(&scriptCount, a_body + p + 4, 2);
					a_scripted = scriptCount > 0;
				}
				p += size;
			}
		}

		std::optional<Result> Scan(const std::string& a_file, const std::set<std::string>& a_types)
		{
			const auto path = std::filesystem::current_path() / "Data" / a_file;
			std::ifstream f(path, std::ios::binary);
			if (!f) {
				return std::nullopt;
			}
			auto readAt = [&](std::uint64_t a_pos, char* a_out, std::size_t a_len) {
				f.clear();
				f.seekg(static_cast<std::streamoff>(a_pos));
				f.read(a_out, static_cast<std::streamsize>(a_len));
				return static_cast<std::size_t>(f.gcount()) == a_len;
			};
			auto u32 = [](const char* a_p) {
				std::uint32_t v;
				std::memcpy(&v, a_p, 4);
				return v;
			};

			char hdr[24];
			if (!readAt(0, hdr, 24) || std::memcmp(hdr, "TES4", 4) != 0) {
				return std::nullopt;
			}
			Result result;
			const auto headerSize = u32(hdr + 4);
			{
				std::vector<char> body(headerSize);
				if (!readAt(24, body.data(), headerSize)) {
					return std::nullopt;
				}
				std::size_t p = 0;
				while (p + 6 <= body.size()) {
					std::uint16_t size = 0;
					std::memcpy(&size, body.data() + p + 4, 2);
					if (std::memcmp(body.data() + p, "MAST", 4) == 0 && p + 6 + size <= body.size()) {
						result.masters.emplace_back(body.data() + p + 6, strnlen(body.data() + p + 6, size));
					}
					p += 6 + size;
				}
			}

			std::uint64_t pos = 24 + headerSize;
			std::vector<char> body, raw;
			while (readAt(pos, hdr, 24)) {
				const auto size = u32(hdr + 4);
				if (std::memcmp(hdr, "GRUP", 4) == 0) {
					const auto groupType = u32(hdr + 12);
					if (groupType == 0 && !a_types.contains(std::string(hdr + 8, 4))) {
						pos += size;  // skip the whole top-level group
					} else {
						pos += 24;  // descend
					}
					continue;
				}
				const std::string type(hdr, 4);
				const auto flags = u32(hdr + 8);
				const auto formID = u32(hdr + 12);
				if (a_types.contains(type)) {
					body.resize(size);
					if (!readAt(pos + 24, body.data(), size)) {
						break;
					}
					Record rec{ type, a_file, formID & 0x00FFFFFF, {}, false };
					if (flags & 0x00040000) {  // compressed
						const auto rawSize = size >= 4 ? u32(body.data()) : 0;
						raw.resize(rawSize);
						uLongf outLen = rawSize;
						if (size >= 4 && uncompress(reinterpret_cast<Bytef*>(raw.data()), &outLen,
											 reinterpret_cast<const Bytef*>(body.data() + 4), size - 4) == Z_OK) {
							ParseSubrecords(raw.data(), outLen, rec.edid, rec.scripted);
						} else {
							rec.scripted = true;  // cannot tell: treat as scripted
						}
					} else {
						ParseSubrecords(body.data(), body.size(), rec.edid, rec.scripted);
					}
					const auto fileIndex = formID >> 24;
					if (fileIndex < result.masters.size()) {
						rec.owner = result.masters[fileIndex];  // override of a master record
					}
					result.records.push_back(std::move(rec));
				}
				pos += 24 + size;
			}
			return result;
		}
	}

	// EditorID (lower case) -> (owning file, local ID), for FACT and RACE records.
	std::unordered_map<std::string, std::pair<std::string, RE::FormID>> g_masterEdids;

	void ScanMasters()
	{
		std::vector<std::string> files{ "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" };
		files.insert(files.end(), g_config.extraPlugins.begin(), g_config.extraPlugins.end());
		for (const auto& file : files) {
			auto scan = PluginScan::Scan(file, { "FACT", "RACE" });
			if (!scan) {
				SKSE::log::warn("Cannot read {} for faction/race EditorIDs", file);
				continue;
			}
			std::size_t added = 0;
			for (auto& rec : scan->records) {
				if (!rec.edid.empty() && g_masterEdids.try_emplace(Lower(rec.edid), rec.owner, rec.localID).second) {
					++added;
				}
			}
			SKSE::log::info("Read {}: {} faction/race EditorIDs", file, added);
		}
	}

	// "EditorID" or "File.esp|0x123456".
	template <class T>
	T* ResolveForm(const std::string& a_text)
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		if (const auto bar = a_text.find('|'); bar != std::string::npos) {
			const auto id = ParseHex(a_text.substr(bar + 1));
			return id ? dh->LookupForm<T>(*id, Trim(a_text.substr(0, bar))) : nullptr;
		}
		if (auto it = g_masterEdids.find(Lower(a_text)); it != g_masterEdids.end()) {
			if (auto* form = dh->LookupForm<T>(it->second.second, it->second.first)) {
				return form;
			}
		}
		auto* form = RE::TESForm::LookupByEditorID(a_text);  // works with powerofthree's Tweaks
		return form ? form->As<T>() : nullptr;
	}

	// --- Wintersun records ---------------------------------------------------------
	std::string g_pluginName;                                  // the loaded Wintersun file
	std::unordered_map<RE::FormID, std::string> g_edids;        // local ID -> EditorID
	std::unordered_set<RE::FormID> g_scripted;                  // local IDs of MGEF/PERK with scripts
	bool g_scriptInfo = false;                                  // plugin file was read

	bool FromPlugin(const RE::TESForm* a_form)
	{
		const auto* file = a_form ? a_form->GetFile(0) : nullptr;
		return file && _stricmp(std::string(file->GetFilename()).c_str(), g_pluginName.c_str()) == 0;
	}

	std::string EdidOf(const RE::TESForm* a_form)
	{
		if (!FromPlugin(a_form)) {
			return {};
		}
		auto it = g_edids.find(a_form->GetLocalFormID());
		return it != g_edids.end() ? it->second : std::string{};
	}

	bool FindPlugin()
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		if (dh->LookupModByName(g_config.plugin)) {
			g_pluginName = g_config.plugin;
			return true;
		}
		for (auto* file : dh->files) {
			if (!file) {
				continue;
			}
			const auto name = std::string(file->GetFilename());
			if (Lower(name).rfind("wintersun - faiths of skyrim.", 0) == 0) {
				g_pluginName = name;
				SKSE::log::info("'{}' is not loaded, using '{}'", g_config.plugin, name);
				return true;
			}
		}
		return false;
	}

	void ReadWintersunFile()
	{
		auto scan = PluginScan::Scan(g_pluginName, { "SPEL", "PERK", "MGEF" });
		if (!scan) {
			SKSE::log::warn("Cannot read Data/{} - EditorIDs and script check unavailable", g_pluginName);
			return;
		}
		g_scriptInfo = true;
		std::size_t own = 0;
		for (auto& rec : scan->records) {
			if (rec.owner != g_pluginName) {
				continue;  // overrides of vanilla records
			}
			++own;
			if (!rec.edid.empty()) {
				g_edids[rec.localID] = rec.edid;
			}
			if (rec.scripted && rec.type != "SPEL") {
				g_scripted.insert(rec.localID);
			}
		}
		SKSE::log::info("Read {}: {} SPEL/PERK/MGEF records, {} with scripts", g_pluginName, own, g_scripted.size());
	}

	// --- Gift checks -----------------------------------------------------------------
	bool EffectScripted(const RE::EffectSetting* a_mgef)
	{
		if (!a_mgef) {
			return false;
		}
		if (a_mgef->GetArchetype() == RE::EffectSetting::Archetype::kScript) {
			return true;
		}
		return FromPlugin(a_mgef) && g_scripted.contains(a_mgef->GetLocalFormID());
	}

	bool SpellScripted(RE::SpellItem* a_spell, std::string& a_why)
	{
		bool scripted = false;
		for (auto* effect : a_spell->effects) {
			auto* mgef = effect ? effect->baseEffect : nullptr;
			if (EffectScripted(mgef)) {
				scripted = true;
				a_why += std::format(" [{} has scripts]", mgef->GetName());
			}
		}
		return scripted;
	}

	bool PerkScripted(RE::BGSPerk* a_perk, std::string& a_why)
	{
		bool scripted = false;
		if (FromPlugin(a_perk) && g_scripted.contains(a_perk->GetLocalFormID())) {
			scripted = true;
			a_why += " [perk has script fragments]";
		}
		for (auto* entry : a_perk->perkEntries) {
			if (entry && entry->GetType() == RE::PERK_ENTRY_TYPE::kAbility) {
				if (auto* ability = static_cast<RE::BGSAbilityPerkEntry*>(entry)->ability) {
					scripted = SpellScripted(ability, a_why) || scripted;
				}
			}
		}
		return scripted;
	}

	// Favor info found in a gift's conditions.
	struct FavorInfo
	{
		float pointsMax = 0.0f;           // highest VoicePoints compared against
		std::set<float> rateEquals;       // VoiceRate == N
		bool playerOnly = false;          // GetIsID/GetIsReference player == 1
		bool rateMult = false;            // perk entry "x (1 + VoiceRate * N)" and similar
		bool pointsMult = false;          // same with VoicePoints
	};

	void ScanConditions(RE::TESConditionItem* a_head, FavorInfo& a_info)
	{
		using F = RE::FUNCTION_DATA::FunctionID;
		for (auto* item = a_head; item; item = item->next) {
			const auto& d = item->data;
			const auto fn = d.functionData.function.get();
			const float value = d.flags.global ? (d.comparisonValue.g ? d.comparisonValue.g->value : 0.0f) : d.comparisonValue.f;
			if (fn == F::kGetActorValue || fn == F::kGetBaseActorValue || fn == F::kGetPermanentActorValue) {
				const auto av = static_cast<RE::ActorValue>(reinterpret_cast<std::uintptr_t>(d.functionData.params[0]));
				if (av == RE::ActorValue::kVoicePoints) {
					a_info.pointsMax = std::max(a_info.pointsMax, value);
				} else if (av == RE::ActorValue::kVoiceRate && d.flags.opCode == RE::CONDITION_ITEM_DATA::OpCode::kEqualTo) {
					a_info.rateEquals.insert(value);
				}
			} else if (fn == F::kGetIsID || fn == F::kGetIsReference) {
				const auto* form = static_cast<RE::TESForm*>(d.functionData.params[0]);
				using Op = RE::CONDITION_ITEM_DATA::OpCode;
				// "== 1" / "!= 0" means "only the player"; "== 0" (e.g. "target is not the player") does not.
				const bool positive = (d.flags.opCode == Op::kEqualTo && value != 0.0f) ||
				                      (d.flags.opCode == Op::kNotEqualTo && value == 0.0f);
				if (positive && form && (form->GetFormID() == 0x7 || form->GetFormID() == 0x14)) {
					a_info.playerOnly = true;
				}
			}
		}
	}

	void ScanSpell(RE::SpellItem* a_spell, FavorInfo& a_info)
	{
		for (auto* effect : a_spell->effects) {
			if (!effect) {
				continue;
			}
			ScanConditions(effect->conditions.head, a_info);
			if (effect->baseEffect) {
				ScanConditions(effect->baseEffect->conditions.head, a_info);
			}
		}
	}

	void ScanPerk(RE::BGSPerk* a_perk, FavorInfo& a_info)
	{
		ScanConditions(a_perk->perkConditions.head, a_info);
		for (auto* entry : a_perk->perkEntries) {
			if (!entry) {
				continue;
			}
			if (entry->GetType() == RE::PERK_ENTRY_TYPE::kEntryPoint) {
				auto* ep = static_cast<RE::BGSEntryPointPerkEntry*>(entry);
				for (auto& cond : ep->conditions) {
					ScanConditions(cond.head, a_info);
				}
				// Wintersun scales its perks with "Multiply 1 + Actor Value Mult" on VoiceRate.
				using Fn = RE::BGSEntryPointPerkEntry::Function;
				const auto fn = ep->entryData.function.get();
				const bool avMult = fn == Fn::kAddActorValueMult || fn == Fn::kSetToActorValueMult ||
				                    fn == Fn::kMultiplyActorValueMult || fn == Fn::kMultiplyOnePlusActorValueMult;
				if (avMult && ep->functionData &&
					ep->functionData->GetType() == RE::BGSEntryPointFunctionData::ENTRY_POINT_FUNCTION_DATA::kTwoValue) {
					// BGSEntryPointFunctionDataTwoValue: float data1 (actor value) at 0x08, float data2 at 0x0C
					const float avf = *reinterpret_cast<const float*>(reinterpret_cast<const std::byte*>(ep->functionData) + 0x08);
					const auto av = static_cast<RE::ActorValue>(static_cast<std::int32_t>(avf));
					if (av == RE::ActorValue::kVoiceRate) {
						a_info.rateMult = true;
					} else if (av == RE::ActorValue::kVoicePoints) {
						a_info.pointsMult = true;
					}
				}
			} else if (entry->GetType() == RE::PERK_ENTRY_TYPE::kAbility) {
				if (auto* ability = static_cast<RE::BGSAbilityPerkEntry*>(entry)->ability) {
					ScanSpell(ability, a_info);
				}
			}
		}
	}

	// --- Rules -----------------------------------------------------------------------
	struct Rule
	{
		const RuleConfig* cfg;
		RE::SpellItem* spell = nullptr;
		RE::BGSPerk* perk = nullptr;
		std::vector<RE::TESFaction*> factions;
		std::unordered_set<RE::TESRace*> races;
		std::size_t givenLeveled = 0;       // leveled actors given the gift at load
		float favorPoints = 0.0f;           // returned for VoicePoints (0 = no override)
		std::optional<float> favorRate;     // returned for VoiceRate
		std::size_t given = 0;
	};
	std::vector<Rule> g_rules;

	// Finds the gift named by a rule. Prefers an unscripted ability spell, then an unscripted perk.
	bool ResolveGift(Rule& a_rule)
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		const auto& text = a_rule.cfg->ability;
		std::vector<RE::SpellItem*> spells;
		std::vector<RE::BGSPerk*> perks;

		if (auto id = ParseHex(text)) {
			if (auto* form = dh->LookupForm(*id, g_pluginName)) {
				if (auto* spell = form->As<RE::SpellItem>()) {
					spells.push_back(spell);
				} else if (auto* perk = form->As<RE::BGSPerk>()) {
					perks.push_back(perk);
				}
			}
		} else {
			const auto key = NormName(text);
			for (auto* spell : dh->GetFormArray<RE::SpellItem>()) {
				if (!spell || !FromPlugin(spell) || spell->GetSpellType() != RE::MagicSystem::SpellType::kAbility) {
					continue;
				}
				bool match = NormName(EdidOf(spell)) == key || NormName(spell->GetName()) == key;
				for (auto* effect : spell->effects) {
					if (!match && effect && effect->baseEffect && NormName(effect->baseEffect->GetName()) == key) {
						match = true;
					}
				}
				if (match) {
					spells.push_back(spell);
				}
			}
			for (auto* perk : dh->GetFormArray<RE::BGSPerk>()) {
				if (perk && FromPlugin(perk) && (NormName(EdidOf(perk)) == key || NormName(perk->GetName()) == key)) {
					perks.push_back(perk);
				}
			}
		}

		if (spells.empty() && perks.empty()) {
			SKSE::log::warn("[{}] gift '{}' not found in {} - rule skipped (set Ability= to an EditorID or 0xID from the list above)",
				a_rule.cfg->name, text, g_pluginName);
			return false;
		}
		std::string why;
		for (auto* spell : spells) {
			std::string w;
			if (!SpellScripted(spell, w) || g_config.allowScripted) {
				a_rule.spell = spell;
				break;
			}
			why += std::format(" spell {:06X} '{}'{};", spell->GetLocalFormID(), spell->GetName(), w);
		}
		if (!a_rule.spell) {
			for (auto* perk : perks) {
				std::string w;
				if (!PerkScripted(perk, w) || g_config.allowScripted) {
					a_rule.perk = perk;
					break;
				}
				why += std::format(" perk {:06X} '{}'{};", perk->GetLocalFormID(), perk->GetName(), w);
			}
		}
		if (!a_rule.spell && !a_rule.perk) {
			SKSE::log::info("[{}] skip gift '{}': uses scripts:{}", a_rule.cfg->name, text, why);
			return false;
		}
		if (spells.size() + perks.size() > 1) {
			SKSE::log::info("[{}] '{}' matched {} records, using the first usable one", a_rule.cfg->name, text,
				spells.size() + perks.size());
		}
		return true;
	}

	void ComputeFavor(Rule& a_rule)
	{
		FavorInfo info;
		if (a_rule.spell) {
			ScanSpell(a_rule.spell, info);
		}
		if (a_rule.perk) {
			ScanPerk(a_rule.perk, info);
		}
		if (g_config.favorValue >= 0.0f) {
			a_rule.favorPoints = g_config.favorValue * static_cast<float>(g_config.favorPercent) / 100.0f;
		} else if (info.pointsMax > 0.0f) {
			a_rule.favorPoints = info.pointsMax * static_cast<float>(g_config.favorPercent) / 100.0f;
		}
		if (info.rateEquals.size() == 1) {
			a_rule.favorRate = *info.rateEquals.begin();
		} else if (info.rateMult && g_config.favorPercent > 0) {
			a_rule.favorRate = g_config.favorRateMax * static_cast<float>(g_config.favorPercent) / 100.0f;
		}
		std::string favor = a_rule.favorPoints > 0.0f ? std::format("VoicePoints={:.2f}", a_rule.favorPoints)
		                    : a_rule.favorRate     ? ""s
		                                           : "no favor scaling found"s;
		if (info.pointsMax > 0.0f) {
			favor += std::format(" (conditions go up to {:.2f})", info.pointsMax);
		}
		if (a_rule.favorRate) {
			favor += std::format("{}VoiceRate={:.2f}{}", favor.empty() ? "" : ", ", *a_rule.favorRate,
				info.rateMult ? " (perk scales with VoiceRate)" : "");
		} else if (info.rateEquals.size() > 1) {
			favor += std::format(", {} different VoiceRate values (not overridden)", info.rateEquals.size());
		}
		if (info.pointsMult && a_rule.favorPoints <= 0.0f) {
			favor += ", perk scales with VoicePoints (set fFavorValue)";
		}
		if (info.playerOnly) {
			favor += ", WARNING: has player-only conditions (may do nothing on NPCs)";
		}
		auto* form = a_rule.spell ? static_cast<RE::TESForm*>(a_rule.spell) : a_rule.perk;
		SKSE::log::info("[{}] {} -> {} {:06X} '{}' ({}) - {}", a_rule.cfg->name, a_rule.cfg->deity,
			a_rule.spell ? "ability" : "perk", form->GetLocalFormID(), form->GetName(), EdidOf(form), favor);
	}

	bool BuildRule(const RuleConfig& a_cfg)
	{
		Rule rule{ &a_cfg };
		for (const auto& f : a_cfg.factions) {
			if (auto* faction = ResolveForm<RE::TESFaction>(f)) {
				rule.factions.push_back(faction);
			} else {
				SKSE::log::warn("[{}] faction '{}' not found", a_cfg.name, f);
			}
		}
		for (const auto& r : a_cfg.races) {
			if (auto* race = ResolveForm<RE::TESRace>(r)) {
				rule.races.insert(race);
			} else {
				SKSE::log::warn("[{}] race '{}' not found", a_cfg.name, r);
			}
		}
		if (rule.factions.empty() && rule.races.empty()) {
			SKSE::log::warn("[{}] no faction/race found - rule skipped", a_cfg.name);
			return false;
		}
		if (!ResolveGift(rule)) {
			return false;
		}
		ComputeFavor(rule);
		g_rules.push_back(std::move(rule));
		return true;
	}

	// Lists every ability/perk of the plugin so the INI can be fixed from the log.
	void DumpGifts()
	{
		auto* dh = RE::TESDataHandler::GetSingleton();
		SKSE::log::info("Abilities in {} (for Ability= in the INI):", g_pluginName);
		for (auto* spell : dh->GetFormArray<RE::SpellItem>()) {
			if (!spell || !FromPlugin(spell) || spell->GetSpellType() != RE::MagicSystem::SpellType::kAbility) {
				continue;
			}
			std::string why;
			const bool scripted = SpellScripted(spell, why);
			SKSE::log::info("  SPEL {:06X} {} '{}'{}", spell->GetLocalFormID(), EdidOf(spell), spell->GetName(),
				scripted ? why : "");
		}
		SKSE::log::info("Perks in {}:", g_pluginName);
		for (auto* perk : dh->GetFormArray<RE::BGSPerk>()) {
			if (!perk || !FromPlugin(perk)) {
				continue;
			}
			std::string why;
			const bool scripted = PerkScripted(perk, why);
			SKSE::log::info("  PERK {:06X} {} '{}'{}", perk->GetLocalFormID(), EdidOf(perk), perk->GetName(),
				scripted ? why : "");
		}
	}

	// --- NPC filters -------------------------------------------------------------------
	RE::BGSKeyword* g_actorTypeNPC = nullptr;
	RE::TESFaction* g_potentialFollower = nullptr;
	RE::TESFaction* g_currentFollower = nullptr;

	// Factions of an NPC, following templates that provide factions.
	const RE::BSTArray<RE::FACTION_RANK>& FactionsOf(RE::TESNPC* a_npc)
	{
		auto* npc = a_npc;
		for (int depth = 0; depth < 8; ++depth) {
			if (!npc->UsesTemplate() || !npc->actorData.templateUseFlags.all(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kFactions)) {
				break;
			}
			auto* next = npc->baseTemplateForm ? npc->baseTemplateForm->As<RE::TESNPC>() : nullptr;
			if (!next) {
				break;
			}
			npc = next;
		}
		return npc->factions;
	}

	bool InFaction(RE::TESNPC* a_npc, RE::TESFaction* a_faction)
	{
		if (!a_faction) {
			return false;
		}
		for (auto& entry : FactionsOf(a_npc)) {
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
		if (g_config.skipEssential && a_npc->IsEssential()) {
			return "essential";
		}
		if (g_config.skipProtected && a_npc->IsProtected()) {
			return "protected";
		}
		if (g_config.skipFollowers && (InFaction(a_npc, g_potentialFollower) || InFaction(a_npc, g_currentFollower))) {
			return "follower";
		}
		return {};
	}

	bool LevelOK(RE::TESNPC* a_npc, int a_minLevel)
	{
		if (a_minLevel <= 1) {
			return true;
		}
		if (a_npc->HasPCLevelMult()) {
			const auto max = a_npc->actorData.calcLevelMax;
			return max == 0 || max >= a_minLevel;  // PC-leveled: the level it can reach
		}
		return a_npc->actorData.level >= a_minLevel;
	}

	bool Matches(const Rule& a_rule, RE::TESNPC* a_npc)
	{
		if (!a_rule.races.empty() && a_rule.races.contains(a_npc->race)) {
			return true;
		}
		return std::ranges::any_of(a_rule.factions, [&](auto* f) { return InFaction(a_npc, f); });
	}

	void Distribute()
	{
		std::size_t checked = 0, eligible = 0, matched = 0, given = 0;
		for (auto* npc : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESNPC>()) {
			if (!npc) {
				continue;
			}
			++checked;
			if (!SkipReason(npc).empty()) {
				continue;
			}
			++eligible;
			for (auto& rule : g_rules) {
				if (!Matches(rule, npc)) {
					continue;
				}
				// First matching rule decides: one deity per NPC.
				++matched;
				if (!LevelOK(npc, rule.cfg->minLevel)) {
					break;
				}
				const auto roll = Mix(npc->GetFormID() ^ HashText(rule.cfg->name));
				if (static_cast<int>(roll % 100) >= rule.cfg->chancePercent) {
					break;
				}
				bool added = false;
				if (rule.spell) {
					auto* spells = npc->GetSpellList();
					added = spells && spells->AddSpell(rule.spell);
				} else if (rule.perk) {
					added = npc->AddPerk(rule.perk, 1);
				}
				if (added) {
					++rule.given;
					++given;
					if (g_config.verbose) {
						SKSE::log::info("  {:08X} '{}' -> {} ({})", npc->GetFormID(), npc->GetName(), rule.cfg->deity,
							rule.cfg->name);
					}
				}
				break;
			}
		}
		SKSE::log::info("NPCs: {} checked, {} eligible, {} matched a rule, {} got a gift", checked, eligible, matched, given);
		for (auto& rule : g_rules) {
			SKSE::log::info("  [{}] {}: {} NPC(s)", rule.cfg->name, rule.cfg->deity, rule.given);
		}
	}

	// --- Favor hook ---------------------------------------------------------------------
	// Character's ActorValueOwner vtable (index 5): 01 GetActorValue, 02 GetPermanentActorValue,
	// 03 GetBaseActorValue. Only VoicePoints/VoiceRate of non-player actors holding a gift change.
	std::optional<float> FavorFor(RE::ActorValueOwner* a_owner, RE::ActorValue a_av)
	{
		if (a_av != RE::ActorValue::kVoicePoints && a_av != RE::ActorValue::kVoiceRate) {
			return std::nullopt;
		}
		auto* actor = static_cast<RE::Actor*>(a_owner);
		for (auto& rule : g_rules) {
			if (!rule.spell && !rule.perk) {
				continue;
			}
			const bool has = rule.spell ? actor->HasSpell(rule.spell) : actor->HasPerk(rule.perk);
			if (!has) {
				continue;
			}
			if (a_av == RE::ActorValue::kVoicePoints && rule.favorPoints > 0.0f) {
				return rule.favorPoints;
			}
			if (a_av == RE::ActorValue::kVoiceRate && rule.favorRate) {
				return *rule.favorRate;
			}
			return std::nullopt;
		}
		return std::nullopt;
	}

	template <std::size_t Index>
	struct AVHook
	{
		static float thunk(RE::ActorValueOwner* a_this, RE::ActorValue a_av)
		{
			if (auto v = FavorFor(a_this, a_av)) {
				return *v;
			}
			return func(a_this, a_av);
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Character[5] };
			func = vtbl.write_vfunc(Index, thunk);
		}
	};

	void InstallFavorHook()
	{
		const bool needed = std::ranges::any_of(g_rules, [](const Rule& r) {
			return (r.given > 0 || g_config.leveledNPCs) && (r.favorPoints > 0.0f || r.favorRate);
		});
		if (!needed) {
			SKSE::log::info("Favor hook not needed (no gift with favor scaling, or iFavorPercent=0)");
			return;
		}
		AVHook<1>::Install();
		AVHook<2>::Install();
		AVHook<3>::Install();
		SKSE::log::info("Favor hook installed (VoicePoints/VoiceRate of NPCs holding a gift)");
	}

	// --- Leveled NPCs, at load -----------------------------------------------------------
	bool g_leveledActive = false;

	void ProcessLeveled(RE::Actor* a_actor)
	{
		if (!a_actor || a_actor->IsPlayerRef() || a_actor->IsDeleted()) {
			return;
		}
		auto* base = a_actor->GetActorBase();
		if (!base || !base->IsDynamicForm()) {
			return;  // not a per-reference leveled base: handled (or skipped) at data load
		}
		auto* lev = a_actor->extraList.GetByType<RE::ExtraLeveledCreature>();
		auto* orig = lev && lev->originalBase ? lev->originalBase->As<RE::TESNPC>() : nullptr;
		if (!orig || !orig->UsesTemplate() ||
			!orig->actorData.templateUseFlags.all(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kSpells)) {
			return;  // its base record already went through Distribute()
		}
		auto* race = a_actor->GetRace();
		if (!race || !g_actorTypeNPC || !race->HasKeyword(g_actorTypeNPC) || race->IsChildRace() || a_actor->IsChild()) {
			return;
		}
		if ((g_config.skipUnique && (orig->IsUnique() || base->IsUnique())) ||
			(g_config.skipEssential && (a_actor->IsEssential() || orig->IsEssential())) ||
			(g_config.skipProtected && (a_actor->IsProtected() || orig->IsProtected())) ||
			(g_config.skipFollowers && (a_actor->IsPlayerTeammate() || a_actor->IsInFaction(g_potentialFollower) ||
											a_actor->IsInFaction(g_currentFollower)))) {
			return;
		}
		for (auto& rule : g_rules) {
			const bool match = rule.races.contains(race) ||
			                   std::ranges::any_of(rule.factions, [&](auto* f) { return a_actor->IsInFaction(f); });
			if (!match) {
				continue;
			}
			// First matching rule decides: one deity per NPC.
			if (a_actor->GetLevel() < rule.cfg->minLevel) {
				return;
			}
			const auto roll = Mix(a_actor->GetFormID() ^ HashText(rule.cfg->name));
			if (static_cast<int>(roll % 100) >= rule.cfg->chancePercent) {
				return;
			}
			bool added = false;
			if (rule.perk && !a_actor->HasPerk(rule.perk)) {
				added = base->AddPerk(rule.perk, 1);
				if (added) {
					a_actor->ApplyPerksFromBase();
				}
			} else if (rule.spell && !a_actor->HasSpell(rule.spell)) {
				auto* spells = base->GetSpellList();
				added = spells && spells->AddSpell(rule.spell);
				if (added) {
					a_actor->AddSpell(rule.spell);
				}
			}
			if (added) {
				++rule.givenLeveled;
				if (g_config.verbose) {
					SKSE::log::info("  leveled {:08X} '{}' (base {:08X} {}) -> {} ({})", a_actor->GetFormID(),
						a_actor->GetName(), orig->GetFormID(), EdidOf(orig), rule.cfg->deity, rule.cfg->name);
				}
			}
			return;
		}
	}

	struct LoadSink : RE::BSTEventSink<RE::TESObjectLoadedEvent>
	{
		RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_event,
			RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
		{
			if (a_event && a_event->loaded) {
				if (auto* form = RE::TESForm::LookupByID(a_event->formID)) {
					ProcessLeveled(form->As<RE::Actor>());
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	LoadSink g_loadSink;

	void SweepLoadedActors()
	{
		auto* lists = RE::ProcessLists::GetSingleton();
		if (!lists) {
			return;
		}
		const auto before = std::ranges::fold_left(g_rules, std::size_t{ 0 }, [](auto n, const Rule& r) { return n + r.givenLeveled; });
		for (auto& handle : lists->highActorHandles) {
			if (auto actor = handle.get()) {
				ProcessLeveled(actor.get());
			}
		}
		const auto after = std::ranges::fold_left(g_rules, std::size_t{ 0 }, [](auto n, const Rule& r) { return n + r.givenLeveled; });
		SKSE::log::info("Leveled NPCs: {} got a gift on this load ({} since start)", after - before, after);
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type == SKSE::MessagingInterface::kPostLoadGame || a_msg->type == SKSE::MessagingInterface::kNewGame) {
			if (g_leveledActive) {
				SweepLoadedActors();
			}
			return;
		}
		if (a_msg->type != SKSE::MessagingInterface::kDataLoaded) {
			return;
		}
		g_config.Load();
		SKSE::log::info("Config: plugin='{}' rules={} skipUnique={} skipEssential={} skipProtected={} skipFollowers={} favor={}% fFavorValue={} fFavorRateMax={}",
			g_config.plugin, g_config.rules.size(), g_config.skipUnique, g_config.skipEssential, g_config.skipProtected,
			g_config.skipFollowers, g_config.favorPercent, g_config.favorValue, g_config.favorRateMax);

		if (!FindPlugin()) {
			SKSE::log::warn("'{}' is not loaded - nothing to do", g_config.plugin);
			return;
		}
		ReadWintersunFile();
		if (!g_scriptInfo && g_config.requireScriptCheck && !g_config.allowScripted) {
			SKSE::log::error("Could not check the plugin for scripts - no gift is given (bRequireScriptCheck=1)");
			return;
		}
		ScanMasters();

		auto* dh = RE::TESDataHandler::GetSingleton();
		g_actorTypeNPC = dh->LookupForm<RE::BGSKeyword>(0x013794, "Skyrim.esm"sv);
		g_potentialFollower = dh->LookupForm<RE::TESFaction>(0x05C84D, "Skyrim.esm"sv);
		g_currentFollower = dh->LookupForm<RE::TESFaction>(0x05C84E, "Skyrim.esm"sv);

		DumpGifts();
		SKSE::log::info("Rules:");
		for (const auto& cfg : g_config.rules) {
			BuildRule(cfg);
		}
		if (g_rules.empty()) {
			SKSE::log::warn("No usable rule - nothing to do");
			return;
		}
		Distribute();
		if (g_config.leveledNPCs) {
			if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
				events->AddEventSink<RE::TESObjectLoadedEvent>(&g_loadSink);
				g_leveledActive = true;
				SKSE::log::info("Leveled NPCs: gifts are given when they load (bLeveledNPCs=1)");
			}
		}
		InstallFavorHook();
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 3, 0, 0 },
	.Name = "WintersunNPCs"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("WintersunNPCs v0.3.0 loading (game {})", a_skse->RuntimeVersion().string());

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}

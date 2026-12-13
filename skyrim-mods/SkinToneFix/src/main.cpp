// SkinToneFix - SKSE plugin (no ESP): tones down near-white NPC body skin tones.
//
// The game blends the NPC skin tone (TESNPC QNAM, "bodyTintColor") into the body texture
// like soft light: 0.5 keeps the texture, values near 1.0 push the skin to white. NPCs made
// for ENB often use near-white tones and glow without ENB.
//
// At kDataLoaded every NPC listed in Data/SKSE/Plugins/SkinToneFix_NPCs.txt ("plugin|formid",
// written by skin_tone_fix.py together with matching edited FaceTint textures) gets each
// channel above 0.5 pulled toward 0.5:  t' = 0.5 + (t - 0.5) * K.  K is read from the
// "# K=..." first line of that file so body and face always match.
// Memory only: nothing is written to the save.

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <fstream>
#include <string>

using namespace std::literals;

namespace
{
	void SetupLog()
	{
		auto logDir = SKSE::log::log_directory();
		if (!logDir) {
			return;
		}
		auto path = *logDir / "SkinToneFix.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	std::uint8_t Compress(std::uint8_t a_value, float a_k)
	{
		const float t = a_value / 255.0f;
		if (t <= 0.5f) {
			return a_value;
		}
		const float out = 0.5f + (t - 0.5f) * a_k;
		return static_cast<std::uint8_t>(std::clamp(out * 255.0f + 0.5f, 0.0f, 255.0f));
	}

	void Apply()
	{
		const auto path = std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "SkinToneFix_NPCs.txt";
		std::ifstream file(path);
		if (!file) {
			SKSE::log::error("Missing {}", path.string());
			return;
		}
		auto dh = RE::TESDataHandler::GetSingleton();
		float k = 0.3f;
		int changed = 0, missing = 0;
		std::string line;
		while (std::getline(file, line)) {
			if (!line.empty() && line.back() == '\r') {
				line.pop_back();
			}
			if (line.rfind("# K=", 0) == 0) {
				k = std::stof(line.substr(4));
				SKSE::log::info("K = {}", k);
				continue;
			}
			const auto bar = line.find('|');
			if (line.empty() || line[0] == '#' || bar == std::string::npos) {
				continue;
			}
			const auto plugin = line.substr(0, bar);
			RE::FormID id = 0;
			try {
				id = static_cast<RE::FormID>(std::stoul(line.substr(bar + 1), nullptr, 16) & 0xFFFFFF);
			} catch (...) {
				continue;
			}
			auto npc = dh->LookupForm<RE::TESNPC>(id, plugin);
			if (!npc) {
				++missing;
				continue;
			}
			auto& c = npc->bodyTintColor;
			const auto before = c;
			c.red = Compress(c.red, k);
			c.green = Compress(c.green, k);
			c.blue = Compress(c.blue, k);
			++changed;
			SKSE::log::info("{:08X} '{}' tint {},{},{} -> {},{},{}", npc->GetFormID(), npc->GetName(), before.red,
				before.green, before.blue, c.red, c.green, c.blue);
		}
		SKSE::log::info("Done: {} NPCs changed, {} not found (plugin not loaded or not an NPC)", changed, missing);
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 1, 0, 0 },
	.Name = "SkinToneFix"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("SkinToneFix v0.1.0 loading (game {})", a_skse->RuntimeVersion().string());
	SKSE::GetMessagingInterface()->RegisterListener([](SKSE::MessagingInterface::Message* a_msg) {
		if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
			Apply();
		}
	});
	return true;
}

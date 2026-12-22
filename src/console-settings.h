// SPDX-License-Identifier: GPL-2.0-or-later
// The "settings" block of a console description: where the emulator keeps its
// settings, how Arcadia shows them and how it remaps controller buttons.
// The format is described in README.md, "Settings in a console description".
#pragma once
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

// One setting in the emulator's settings file.
struct SettingField
{
	std::string section, key;
	std::string kind;                 // bool, integer, number, string, enum, array
	std::string initial;              // value used when the file has none
	std::vector<std::string> choices; // for enum
	std::vector<std::string> labels;  // what each choice is called, same order
	std::string title;
};

// A game button Arcadia can remap. key is the emulator's name for it;
// defaultControl is the SDL controller name of its default ("a", "lefttrigger"),
// empty when the emulator decides.
struct RemapAction
{
	std::string label, key, defaultControl;
};

enum class SettingsFormat
{
	Toml,      // Coppermine, Titan
	Ini,       // Holly, Gekko: [section] and key = value
	MupenIni,  // Reality, Scarab: Mupen64Plus conventions (True/False, quoted strings)
	Yaml,      // Kraken: config.yml, nested maps; a section is the map path, "Video / Vulkan"
	Xml,       // Espresso: settings.xml; a section is the element path, "content/Graphic"; "@key" is an attribute
};

// How the emulator stores controller bindings; each needs its own code in Arcadia.
enum class BindingStorage
{
	None,       // no remapping in Arcadia
	SdlNames,   // SDL controller names in [<section>], Reality and Scarab
	Coppermine, // input.gamepad_mappings in coppermine.toml
	Titan,      // Input.PortN.<pad>.Binds in Titan.toml
	Holly,      // mappings/<controller>.cfg
	Wyvern,     // "SDL-<port>/<button>" in [<section>], Wyvern (PCSX2's binding names)
};

struct ConsoleSettings
{
	bool present = false;
	std::string file;  // relative to the console's data folder, "/" separated
	SettingsFormat format = SettingsFormat::Ini;
	std::string trueText = "yes", falseText = "no"; // what a switch writes
	std::string catalog;  // file in assets\, empty for none
	std::string first;    // "section.key" selected first in the full list
	// All settings can be changed in Arcadia or the emulator's game menu, so
	// Arcadia offers no "Open <emulator> settings" or "Start without a game".
	bool inArcadia = false;
	bool directPages = false;

	// Full list shown as pages (by each catalogue entry's "page") instead of one list.
	std::vector<std::string> pages;
	std::map<std::string, std::vector<std::string>> groupOrder; // page -> groups listed first
	std::map<std::string, std::string> pageActions;              // page -> launch button text
	std::string aboutLog;                                        // log read by the About page
	std::vector<std::string> aboutLines;                         // its lines worth showing

	SettingField fullscreen, volume;
	int volumeScale = 1;  // the stored value for 100%
	std::string volumeLabel = "Volume";
	std::vector<SettingField> video, audio, ports;
	std::string portsHeading = "Controller ports";

	std::map<std::string, std::string> labels;                         // "section.key" -> name
	std::map<std::string, std::map<std::string, std::string>> choiceLabels; // "section.key" -> value -> name
	std::vector<std::string> checkRawChoices; // "section.key" checked in file edits (MupenIni)

	BindingStorage bindings = BindingStorage::None;
	std::string bindingSection; // SdlNames and Wyvern: section, {n} is the port number
	int bindingPorts = 1;
	bool backIsGameButton = false; // otherwise Back stays the emulator's hotkey button
	std::string bindingNote;
	std::vector<RemapAction> actions;
};

// Reads a "settings" block; throws std::exception with a short reason.
ConsoleSettings parseConsoleSettings(const nlohmann::json &block);

// {n} -> port number, {index} -> port number - 1, {letter} -> A, B... in a port template.
std::string portText(const std::string &tmpl, int port);

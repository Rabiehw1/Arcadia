// SPDX-License-Identifier: GPL-2.0-or-later
#include "emulator-settings.h"
#include "desk.h"
#include "paths.h"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <imgui.h>
#include <map>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include <toml++/toml.hpp>

namespace {
using Json = nlohmann::json;

struct Field {
  std::string section, key, kind, initial;
  std::vector<std::string> choices;
  std::string name() const { return section + "." + key; }
  std::string label() const {
    static const std::map<std::string, std::string> labels{
        {"sys.mem_limit", "Xbox memory (MiB)"},
        {"display.renderer", "Graphics renderer"},
        {"config.pvr.rend", "Graphics renderer"},
        {"config.rend.Resolution", "Render resolution"},
        {"display.quality.surface_scale", "Render resolution scale"},
        {"display.window.vsync", "Vertical sync"},
        {"config.rend.vsync", "Vertical sync"},
        {"config.aica.Volume", "Audio volume"},
        {"audio.volume_limit", "Audio volume limit"}};
    auto it = labels.find(name());
    return it == labels.end() ? name() : it->second + "  (" + name() + ")";
  }
  std::string choiceLabel(const std::string &option) const {
    if (key == "pvr.rend") {
      static const char *renderers[] = {"OpenGL",
                                        "DirectX 9",
                                        "DirectX 11",
                                        "OpenGL (per-pixel sorting)",
                                        "Vulkan",
                                        "Vulkan (per-pixel sorting)",
                                        "DirectX 11 (per-pixel sorting)"};
      if (option.size() == 1 && option[0] >= '0' && option[0] <= '6')
        return renderers[option[0] - '0'];
    }
    return option;
  }
};
struct Entry {
  std::string value;
  size_t start, end;
};
using Entries = std::map<std::pair<std::string, std::string>, Entry>;

std::string trim(const std::string &s) {
  auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == s.npos ? "" : s.substr(a, b - a + 1);
}

// Holly reads the last assignment in each section. Track byte offsets so
// replacing a field preserves the rest of its INI file verbatim.
Entries iniEntries(const std::string &source) {
  Entries entries;
  std::string section;
  for (size_t a = 0; a < source.size();) {
    auto b = source.find('\n', a);
    if (b == source.npos)
      b = source.size();
    auto end = b;
    if (end > a && source[end - 1] == '\r')
      --end;
    auto line = trim(source.substr(a, end - a));
    if (!line.empty() && line[0] == '[' && line.find(']') != line.npos)
      section = line.substr(1, line.find(']') - 1);
    else if (!line.empty() && line[0] != ';') {
      auto eq = source.find('=', a);
      if (eq < end) {
        auto key = trim(source.substr(a, eq - a));
        auto pos = eq + 1;
        while (pos < end && (source[pos] == ' ' || source[pos] == '\t'))
          ++pos;
        if (!key.empty())
          entries[{section, key}] = {trim(source.substr(pos, end - pos)), pos,
                                     end};
      }
    }
    a = b + 1;
  }
  return entries;
}

size_t offset(const std::string &s, toml::source_position p) {
  size_t i = 0;
  for (unsigned n = 1; n < p.line && i < s.size(); ++n) {
    auto e = s.find('\n', i);
    i = e == s.npos ? s.size() : e + 1;
  }
  for (unsigned n = 1; n < p.column && i < s.size(); ++n) {
    ++i;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xc0) == 0x80)
      ++i;
  }
  return i;
}

std::string jsonText(const Json &j) {
  return j.is_string() ? j.get<std::string>() : j.is_null() ? "" : j.dump();
}

struct Editor {
  bool xbox = false, loaded = false, raw = false, dirty = false;
  int frame = -2, selected = -1;
  fs::path file;
  std::string base, draft, value, notice, error;
  std::vector<Field> fields;
  toml::table table;
  Entries ini;
  ImGuiTextFilter filter;

  std::string current(const Field &f) const {
    if (!xbox) {
      auto it = ini.find({f.section, f.key});
      return it == ini.end() ? f.initial : it->second.value;
    }
    auto node = table.at_path(f.name());
    if (!node)
      return f.initial;
    if (auto s = node.value<std::string>())
      return *s;
    std::ostringstream out;
    out << toml::toml_formatter(*node.node());
    return out.str();
  }
  void select(int i) {
    selected = i;
    value = fields.empty() ? "" : current(fields[i]);
    dirty = false;
  }
  void load(const Console &c) {
    xbox = c.id == "xbox";
    file = paths::consoleRoot(c.id) / "data" /
           (xbox ? "coppermine.toml" : "emu.cfg");
    loaded = false;
    error.clear();
    try {
      base.clear();
      if (fs::exists(file) && !paths::readFile(file, base))
        throw std::runtime_error("Could not read the profile.");
      draft = base;
      if (!fs::exists(file)) {
        auto it = c.initialFiles.find(paths::toUtf8(file.filename()));
        if (it != c.initialFiles.end())
          draft = it->second;
      }
      std::string schema;
      if (!paths::readFile(
              paths::exeDir() / "assets" / (c.id + "-settings.json"), schema))
        throw std::runtime_error("The settings catalog is missing.");
      fields.clear();
      for (const auto &j : Json::parse(schema))
        fields.push_back({j.at("section"), j.at("key"), j.at("kind"),
                          jsonText(j.at("default")), j.at("choices")});
      if (xbox) {
        try {
          table = toml::parse(draft);
        } catch (const toml::parse_error &e) {
          raw = true;
          error = e.what();
          table.clear();
        }
      } else {
        ini = iniEntries(draft);
        for (const auto &[key, entry] : ini)
          if (std::none_of(fields.begin(), fields.end(), [&](const Field &f) {
                return f.section == key.first && f.key == key.second;
              }))
            fields.push_back({key.first, key.second, "string", "", {}});
      }
      loaded = true;
      if (selected < 0) {
        const auto first =
            std::find_if(fields.begin(), fields.end(), [&](const Field &f) {
              return f.key == (xbox ? "mem_limit" : "pvr.rend");
            });
        selected = first == fields.end() ? 0 : int(first - fields.begin());
      }
      select(std::min(selected, int(fields.size()) - 1));
    } catch (const std::exception &e) {
      error = e.what();
    }
  }
  std::string change(const Field &f) {
    std::string literal = value;
    if (f.kind == "enum" &&
        std::find(f.choices.begin(), f.choices.end(), value) == f.choices.end())
      throw std::runtime_error("Choose a listed value.");
    if (f.kind == "integer") {
      long long n;
      auto parsed =
          std::from_chars(value.data(), value.data() + value.size(), n);
      if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
        throw std::runtime_error("Enter a whole number.");
    }
    if (f.kind == "number" || f.kind == "float") {
      std::istringstream in(value);
      double n;
      if (!(in >> n) || !in.eof() || !std::isfinite(n))
        throw std::runtime_error("Enter a finite number.");
    }
    if (xbox && (f.kind == "enum" || f.kind == "string"))
      literal = Json(value).dump();
    std::string result = draft;
    if (xbox) {
      auto test = toml::parse("value = " + literal);
      if (test.size() != 1 || (f.kind == "array" && !test["value"].is_array()))
        throw std::runtime_error("Enter a TOML array.");
      auto existing = table.at_path(f.name());
      if (existing) {
        const auto region = existing.node()->source();
        auto a = offset(draft, region.begin), b = offset(draft, region.end);
        result.replace(a, b - a, literal);
        auto checked = toml::parse(result);
        if (checked.at_path(f.name()) != test["value"])
          throw std::runtime_error(
              "Edit this value in the configuration file view.");
        return result;
      }
    } else {
      auto it = ini.find({f.section, f.key});
      if (it != ini.end()) {
        result.replace(it->second.start, it->second.end - it->second.start,
                       literal);
        return result;
      }
    }
    const auto nl = result.find("\r\n") == result.npos ? "\n" : "\r\n";
    const auto heading = "[" + f.section + "]";
    const auto assignment = f.key + " = " + literal + nl;
    for (size_t a = 0; a < result.size();) {
      auto b = result.find('\n', a);
      if (b == result.npos)
        b = result.size();
      auto line = trim(result.substr(a, b - a));
      if (line == heading) {
        result.insert(std::min(b + 1, result.size()),
                      (b == result.size() ? std::string(nl) : "") + assignment);
        return result;
      }
      a = b + 1;
    }
    return result + nl + heading + nl + assignment;
  }
  void save(const Console &c) {
    try {
      std::string disk;
      if (fs::exists(file) && !paths::readFile(file, disk))
        throw std::runtime_error("Could not read the profile.");
      if (disk != base)
        throw std::runtime_error(
            "The emulator changed this file. Reload it before saving.");
      auto result = raw ? draft : change(fields.at(selected));
      if (xbox)
        (void)toml::parse(result);
      else if (raw) {
        std::istringstream input(result);
        std::string line;
        unsigned n = 0;
        while (std::getline(input, line)) {
          ++n;
          line = trim(line);
          if (line.empty() || line[0] == ';')
            continue;
          if (line[0] == '[' ? line.find(']') == line.npos
                             : line.find('=') == line.npos)
            throw std::runtime_error("Invalid INI entry on line " +
                                     std::to_string(n));
        }
      }
      if (!paths::writeFileAtomic(file, result))
        throw std::runtime_error("Could not save the profile.");
      dirty = false;
      load(c);
      notice = "Saved. Changes apply on the next launch.";
    } catch (const std::exception &e) {
      notice = e.what();
    }
  }
};
} // namespace

void emulatorSettings(const Console &c) {
  if (c.id != "xbox" && c.id != "dreamcast")
    return;
  if (!ImGui::CollapsingHeader("Emulator configuration",
                               ImGuiTreeNodeFlags_DefaultOpen))
    return;
  static std::map<std::string, Editor> editors;
  auto &e = editors[c.id];
  int frame = ImGui::GetFrameCount();
  if (e.frame != frame - 1 && !e.dirty)
    e.load(c);
  e.frame = frame;
  if (!e.error.empty())
    ImGui::TextWrapped("%s", e.error.c_str());
  if (e.loaded) {
    if (!e.raw && !e.fields.empty()) {
      e.filter.Draw("Filter settings");
      const auto &f = e.fields[e.selected];
      ImGui::BeginDisabled(e.dirty);
      if (ImGui::BeginCombo("Setting", f.label().c_str())) {
        for (int i = 0; i < int(e.fields.size()); ++i) {
          auto label = e.fields[i].label();
          if (e.filter.PassFilter(label.c_str()) &&
              ImGui::Selectable(label.c_str(), i == e.selected))
            e.select(i);
        }
        ImGui::EndCombo();
      }
      ImGui::EndDisabled();
      if (f.kind == "bool") {
        bool enabled = e.value == "true" || e.value == "yes" ||
                       e.value == "1" || e.value == "on";
        if (ImGui::Checkbox("Enabled", &enabled)) {
          e.value =
              e.xbox ? (enabled ? "true" : "false") : (enabled ? "yes" : "no");
          e.dirty = true;
        }
      } else if (!f.choices.empty()) {
        if (ImGui::BeginCombo("Value", f.choiceLabel(e.value).c_str())) {
          for (const auto &opt : f.choices)
            if (ImGui::Selectable(f.choiceLabel(opt).c_str(), e.value == opt)) {
              e.value = opt;
              e.dirty = true;
            }
          ImGui::EndCombo();
        }
      } else {
        auto key = f.key;
        std::transform(key.begin(), key.end(), key.begin(),
                       [](unsigned char ch) { return char(std::tolower(ch)); });
        bool secret =
            key.find("token") != key.npos || key.find("password") != key.npos;
        if (ImGui::InputText("Value", &e.value,
                             secret ? ImGuiInputTextFlags_Password : 0))
          e.dirty = true;
      }
    } else if (e.raw && ImGui::InputTextMultiline("##file", &e.draft,
                                                  ImVec2(-1, desk::px(180))))
      e.dirty = true;
    ImGui::BeginDisabled(!e.dirty);
    if (ImGui::Button("Save changes"))
      e.save(c);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(e.dirty);
    if (ImGui::Button(e.raw ? "Show settings" : "Edit configuration file")) {
      e.raw = !e.raw;
      e.load(c);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
  }
  if (ImGui::Button(e.dirty ? "Discard edits and reload" : "Reload settings")) {
    e.dirty = false;
    e.notice.clear();
    e.load(c);
  }
  if (!e.notice.empty())
    ImGui::TextWrapped("%s", e.notice.c_str());
}

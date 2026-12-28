#include "pbpch.h"

#include "Platform.h"
#include "Platform/CMake/CMakePlatform.h"

#include <set>
#include <stdexcept>
#include <string.h>

namespace Prebuild {
bool Platform::StrEqual(const std::string &in, const std::string &check) {
  return in == check;
}

// The readers below throw on bad input. They expect the value on top of the stack
std::string GetStringVariable(lua_State *L, const std::string &variableName) {
  // Numbers count as strings here, so dialect = 20 works
  if (!lua_isstring(L, -1)) {
    throw std::runtime_error("\"" + variableName + "\" must be a string, got " + luaL_typename(L, -1));
  }
  return lua_tostring(L, -1);
}

std::vector<std::string> GetTableVariables(lua_State *L,
                                           const std::string &variableName) {
  // A single string is the same as a list with one entry
  if (lua_isstring(L, -1))
    return {lua_tostring(L, -1)};

  if (!lua_istable(L, -1)) {
    throw std::runtime_error("\"" + variableName + "\" must be a string or a list of strings, got " + luaL_typename(L, -1));
  }

  std::vector<std::string> out;
  lua_pushnil(L);
  int index = lua_gettop(L) - 1;

  while (lua_next(L, index) != 0) {
    if (!lua_isstring(L, -1)) {
      throw std::runtime_error("\"" + variableName + "\" can only contain strings, found " + luaL_typename(L, -1));
    }
    out.push_back(lua_tostring(L, -1));
    lua_pop(L, 1);
  }
  return out;
}

// Option names end up in CMake's if(), so only letters, digits and _ are allowed
static bool IsValidOptionName(const std::string &name) {
  if (name.empty() || isdigit(static_cast<unsigned char>(name[0])))
    return false;
  for (char c : name) {
    if (!isalnum(static_cast<unsigned char>(c)) && c != '_')
      return false;
  }
  return true;
}

static void WarnUnknownOption(const std::string &where, const std::string &key) {
  Utils::PrintWarning(where + ": Unknown option \"" + key + "\", ignoring it");
}

// Reads the key during lua_next. Only strings are allowed, since lua_tostring
// would convert a number in place and break lua_next
static std::string GetKey(lua_State *L) {
  if (lua_type(L, -2) != LUA_TSTRING) {
    throw std::runtime_error("every value needs a name, like name = \"value\"");
  }
  return lua_tostring(L, -2);
}

// Reads External = { path = "folder", ignore_prebuild_files = true }, the table on top of the stack
static void GetExternalVariables(lua_State *L, const std::string &where, std::string &path, bool &ignorePrebuildFiles) {
  lua_pushnil(L);
  const int tableIndex = lua_gettop(L) - 1;
  while (lua_next(L, tableIndex) != 0) {
    std::string key = GetKey(L);
    if (key == "path") {
      path = GetStringVariable(L, "path");
    } else if (key == "ignore_prebuild_files") {
      if (!lua_isboolean(L, -1))
        throw std::runtime_error(std::string("\"ignore_prebuild_files\" must be true or false, got ") + luaL_typename(L, -1));
      ignorePrebuildFiles = lua_toboolean(L, -1);
    } else {
      WarnUnknownOption(where, key);
    }
    lua_pop(L, 1);
  }

  if (path.empty())
    throw std::runtime_error("needs a path, like { path = \"folder\" }");
}

// Called by Lua whenever a prebuild.lua assigns a global that isn't stored yet.
// Keywords are recorded in order (and never stored, so assigning the same one
// again ends up here too), anything else becomes a normal variable.
// Lua errors can skip C++ destructors, so no C++ objects in here.
static int RecordDeclaration(lua_State *L) {
  // Arguments: 1 = environment, 2 = name, 3 = value
  const char *name = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : "";
  if (strcmp(name, "Workspace") != 0 && strcmp(name, "Project") != 0 &&
      strcmp(name, "External") != 0) {
    lua_rawset(L, 1);
    return 0;
  }

  // declarations[#declarations + 1] = { name, value }
  int declarations = lua_upvalueindex(1);
  lua_createtable(L, 2, 0);
  lua_pushvalue(L, 2);
  lua_rawseti(L, -2, 1);
  lua_pushvalue(L, 3);
  lua_rawseti(L, -2, 2);
  lua_rawseti(L, declarations, lua_rawlen(L, declarations) + 1);
  return 0;
}

Platform::Platform(const Utils::System &system,
                   const std::filesystem::path &searchDirectory)
    : m_System(system), m_SearchDirectory(searchDirectory) {
  // Create Lua State for liblua, closed automatically on every return
  std::unique_ptr<lua_State, decltype(&lua_close)> luaState(luaL_newstate(), lua_close);
  lua_State *state = luaState.get();
  if (!state) {
    throw std::runtime_error("Failed to create lua state");
  }

  // Open all required (standard) libraries
  luaL_openlibs(state);

  std::vector<ProjectFileConfig> fileConfigs = {};
  bool workspace_initialized = false;

  // The root directory comes first, Externals are added to the end as we find them
  std::vector<std::filesystem::path> directories = {m_SearchDirectory};
  std::set<std::filesystem::path> visited = {std::filesystem::weakly_canonical(m_SearchDirectory)};

  // Nothing is written until every file has loaded, so an error (exception) leaves
  // the existing CMakeLists.txt files alone
  for (size_t i = 0; i < directories.size(); i++) {
    // Copied, since adding to directories can move its contents
    const std::filesystem::path directory = directories[i];
    const std::filesystem::path filePath = directory / "prebuild.lua";
    const std::string fileName = filePath.generic_string();
    const bool isRoot = i == 0;

    if (!std::filesystem::exists(filePath)) {
      if (isRoot) {
        throw std::runtime_error("Could not find " + fileName);
      }
      std::cout << "No prebuild.lua in " << directory.generic_string()
                << ": Assuming it's a Non-Prebuild project!" << std::endl;
      continue;
    }

    LoadFile(state, filePath);

    ProjectFileConfig fileConfig = {};
    fileConfig.Directory = directory;

    // LoadFile left the list of declarations on top of the stack
    const int declarations = lua_gettop(state);
    const lua_Integer count = lua_rawlen(state, declarations);
    for (lua_Integer n = 1; n <= count; n++) {
      lua_rawgeti(state, declarations, n);
      lua_rawgeti(state, -1, 1);
      const std::string keyword = lua_tostring(state, -1);
      lua_pop(state, 1);
      // The declared value is now on top of the stack
      lua_rawgeti(state, -1, 2);

      if (keyword == "External") {
        std::string external;
        bool ignorePrebuildFiles = false;
        if (lua_isstring(state, -1)) {
          // External = "folder" is short for External = { path = "folder" }
          external = lua_tostring(state, -1);
        } else if (lua_istable(state, -1)) {
          const std::string where = fileName + ": External";
          try {
            GetExternalVariables(state, where, external, ignorePrebuildFiles);
          } catch (const std::runtime_error &e) {
            throw std::runtime_error(where + ": " + e.what());
          }
        } else {
          throw std::runtime_error(fileName + ": External must be a path, or a table like { path = \"folder\" }");
        }

        const std::filesystem::path externalPath = directory / external;
        if (visited.insert(std::filesystem::weakly_canonical(externalPath)).second) {
          fileConfig.Externals.push_back(external);
          if (!ignorePrebuildFiles) {
            directories.push_back(externalPath);
          } else if (!std::filesystem::exists(externalPath / "CMakeLists.txt")) {
            // Its own CMakeLists.txt is used as it is, so it has to exist
            throw std::runtime_error(fileName + ": External \"" + external + "\" ignores prebuild files, but has no CMakeLists.txt");
          }
        } else {
          Utils::PrintWarning(fileName + ": External \"" + external + "\" is already included, skipping");
        }
      } else if (!lua_istable(state, -1)) {
        throw std::runtime_error(fileName + ": " + keyword + " must be a table!");
      } else if (keyword == "Project") {
        const std::string where = fileName + ": Project " + std::to_string(fileConfig.Projects.size() + 1);
        try {
          ProjectConfig project = GetProjectVariables(state, where);
          project.WorkingDirectory = directory;
          fileConfig.Projects.push_back(project);
        } catch (const std::runtime_error &e) {
          // Say which file and project it was
          throw std::runtime_error(where + ": " + e.what());
        }
      } else if (isRoot && !workspace_initialized) {
        const std::string where = fileName + ": Workspace";
        try {
          m_WorkspaceConfig = GetWorkspaceVariables(state, where);
        } catch (const std::runtime_error &e) {
          throw std::runtime_error(where + ": " + e.what());
        }
        m_WorkspaceConfig.WorkingDirectory = m_SearchDirectory;
        workspace_initialized = true;
      } else {
        Utils::PrintWarning(fileName + ": Only the first Workspace in the root file is used, ignoring this one");
      }

      // Pop the value and its { name, value } pair
      lua_pop(state, 2);
    }
    lua_pop(state, 1);

    // Without a workspace there is no root directory to generate into
    if (!workspace_initialized) {
      throw std::runtime_error("No Workspace found in " + fileName);
    }

    fileConfigs.push_back(fileConfig);
  }

  CheckTestLinks(fileConfigs);
  CheckFilters(fileConfigs);

  auto platform = Create(m_WorkspaceConfig, fileConfigs);
}

void Platform::CheckTestLinks(const std::vector<ProjectFileConfig> &fileConfigs) {
  std::set<std::string> programs;
  for (auto &file : fileConfigs) {
    for (auto &project : file.Projects) {
      if (project.Kind == KindType::CONSOLEAPP || project.Kind == KindType::TEST)
        programs.insert(project.Name);
    }
  }

  for (auto &file : fileConfigs) {
    for (auto &project : file.Projects) {
      if (project.Kind != KindType::TEST)
        continue;

      std::vector<std::string> links = project.Links;
      for (auto &filter : project.Filters)
        links.insert(links.end(), filter.Links.begin(), filter.Links.end());

      for (auto &link : links) {
        if (programs.count(link) != 0)
          throw std::runtime_error(project.Name + ": Can't link \"" + link + "\", since it's a program. Move the code to test into a StaticLib, and link that in both");
      }
    }
  }
}

// Only warnings, since an external can be shared between workspaces
void Platform::CheckFilters(const std::vector<ProjectFileConfig> &fileConfigs) {
  const std::vector<std::string> &configurations = m_WorkspaceConfig.Configurations;
  std::set<std::string> options;
  for (auto &option : m_WorkspaceConfig.Options)
    options.insert(option.Name);

  for (auto &file : fileConfigs) {
    for (auto &project : file.Projects) {
      for (auto &filter : project.Filters) {
        if (filter.Type == "configuration" && !configurations.empty() &&
            std::find(configurations.begin(), configurations.end(), filter.Param) == configurations.end()) {
          Utils::PrintWarning(project.Name + ": Filter \"" + filter.Param + "\" is not in the configurations of the Workspace, so it's never used");
        }
        if (filter.Type == "option" && options.count(filter.Param) == 0) {
          Utils::PrintWarning(project.Name + ": Option \"" + filter.Param + "\" is not in the options of the Workspace, so it has no description and is off unless set with -D" + filter.Param + "=ON");
        }
      }
    }
  }
}

void Platform::LoadFile(lua_State *L, const std::filesystem::path &filePath) {
  lua_newtable(L);
  const int declarations = lua_gettop(L);

  // Compiles the file without running it
  bool ok = luaL_loadfile(L, filePath.string().c_str()) == LUA_OK;
  if (ok) {
    // The environment replaces the globals for this file only
    lua_newtable(L);

    lua_newtable(L);
    lua_pushglobaltable(L);
    lua_setfield(L, -2, "__index"); // Still allows ipairs, string, etc.
    lua_pushvalue(L, declarations);
    lua_pushcclosure(L, RecordDeclaration, 1);
    lua_setfield(L, -2, "__newindex");
    lua_setmetatable(L, -2);

    // The first upvalue of a loaded file is always its environment
    lua_setupvalue(L, -2, 1);
    ok = lua_pcall(L, 0, 0, 0) == LUA_OK;
  }

  if (!ok) {
    const char *error = lua_tostring(L, -1);
    throw std::runtime_error(error ? error : "Unknown lua error");
  }
}

// Expects the Workspace table on top of the stack, and leaves it there
Platform::WorkspaceConfig Platform::GetWorkspaceVariables(lua_State *L, const std::string &where) {
  WorkspaceConfig cfg;
  lua_pushnil(L);
  int tableIndex = lua_gettop(L) - 1;

  while (lua_next(L, tableIndex) != 0) {
    std::string key = GetKey(L);
    if (StrEqual(key, "name")) {
      cfg.Name = GetStringVariable(L, "name");
    } else if (StrEqual(key, "cmakeversion")) {
      // As a number, 3.20 would turn into 3.2
      if (lua_type(L, -1) != LUA_TSTRING)
        throw std::runtime_error("\"cmakeversion\" must be in quotes, like \"3.20\"");
      cfg.CMakeVersion = lua_tostring(L, -1);
    } else if (StrEqual(key, "configurations")) {
      cfg.Configurations = GetTableVariables(L, "configurations");
    } else if (StrEqual(key, "defines")) {
      cfg.Defines = GetTableVariables(L, "defines");
    } else if (StrEqual(key, "flags")) {
      cfg.CompileFlags = GetTableVariables(L, "flags");
    } else if (StrEqual(key, "asmflags")) {
      cfg.AssemblerFlags = GetTableVariables(L, "asmflags");
    } else if (StrEqual(key, "options")) {
      cfg.Options = GetOptions(L, where);
    } else {
      WarnUnknownOption(where, key);
    }
    lua_pop(L, 1);
  }

  return cfg;
}

// Expects the options list on top of the stack, and leaves it there
std::vector<Platform::OptionConfig> Platform::GetOptions(lua_State *L, const std::string &workspaceWhere) {
  if (!lua_istable(L, -1))
    throw std::runtime_error(std::string("\"options\" must be a list of tables, got ") + luaL_typename(L, -1));

  std::vector<OptionConfig> options;
  lua_pushnil(L);
  const int listIndex = lua_gettop(L) - 1;

  while (lua_next(L, listIndex) != 0) {
    const std::string where = "Option " + std::to_string(options.size() + 1);
    if (!lua_istable(L, -1))
      throw std::runtime_error(where + ": each option must be a table, like { name = \"SHARED\" }, got " + luaL_typename(L, -1));

    OptionConfig option;
    lua_pushnil(L);
    const int optionIndex = lua_gettop(L) - 1;
    while (lua_next(L, optionIndex) != 0) {
      std::string key = GetKey(L);
      if (StrEqual(key, "name"))
        option.Name = GetStringVariable(L, "name");
      else if (StrEqual(key, "description"))
        option.Description = GetStringVariable(L, "description");
      else
        WarnUnknownOption(workspaceWhere + ": " + where, key);
      lua_pop(L, 1);
    }

    if (!IsValidOptionName(option.Name))
      throw std::runtime_error(where + ": \"" + option.Name + "\" is not a valid option name, use only letters, digits and _");
    for (auto &other : options) {
      if (other.Name == option.Name)
        throw std::runtime_error(where + ": \"" + option.Name + "\" is declared twice");
    }
    options.push_back(option);
    lua_pop(L, 1);
  }
  return options;
}

// Expects the Project table on top of the stack, and leaves it there
Platform::ProjectConfig Platform::GetProjectVariables(lua_State *L, const std::string &where) {
  ProjectConfig cfg;
  lua_pushnil(L);
  int tableIndex = lua_gettop(L) - 1;

  while (lua_next(L, tableIndex) != 0) {
    std::string key = GetKey(L);
    if (StrEqual(key, "name")) {
      cfg.Name = GetStringVariable(L, "name");
    } else if (StrEqual(key, "language")) {
      cfg.Language = StringToLanguageType(GetStringVariable(L, "language"));
    } else if (StrEqual(key, "dialect")) {
      cfg.Dialect = GetStringVariable(L, "dialect");
    } else if (StrEqual(key, "kind")) {
      cfg.Kind = StringToKindType(GetStringVariable(L, "kind"));
    } else if (StrEqual(key, "pch")) {
      cfg.PrecompiledHeader = GetStringVariable(L, "pch");
    } else if (StrEqual(key, "files")) {
      std::vector<std::string> tmp = GetTableVariables(L, "files");
      for (auto file : tmp) {
        cfg.Files.push_back(file);
      }
    } else if (StrEqual(key, "includedirs")) {
      std::vector<std::string> tmp = GetTableVariables(L, "includedirs");
      for (auto file : tmp) {
        cfg.IncludedDirectories.push_back(file);
      }
    } else if (StrEqual(key, "required")) {
      cfg.Required = GetTableVariables(L, "required");
    } else if (StrEqual(key, "links")) {
      cfg.Links = GetTableVariables(L, "links");
    } else if (StrEqual(key, "defines")) {
      cfg.Defines = GetTableVariables(L, "defines");
    } else if (StrEqual(key, "flags")) {
      cfg.CompileFlags = GetTableVariables(L, "flags");
    } else if (StrEqual(key, "asmflags")) {
      cfg.AssemblerFlags = GetTableVariables(L, "asmflags");
    }

    else if (StrEqual(key, "filters")) {
      if (!lua_istable(L, -1)) {
        throw std::runtime_error(std::string("\"filters\" must be a list of tables, got ") + luaL_typename(L, -1));
      }
      lua_pushnil(L);
      int configIndex = lua_gettop(L) - 1;

      while (lua_next(L, configIndex) != 0) {
        cfg.Filters.push_back(ProcessFilter(L, where + ": Filter " + std::to_string(cfg.Filters.size() + 1)));
        lua_pop(L, 1);
      }
    } else {
      WarnUnknownOption(where, key);
    }

    lua_pop(L, 1);
  }

  if (cfg.Language == LanguageType::ASM && !cfg.Dialect.empty())
    Utils::PrintWarning(where + ": \"dialect\" does nothing in an ASM project, ignoring it");

  // Checked here, since the kind can come after the filters in the table
  const bool isLibrary = cfg.Kind == KindType::STATICLIB || cfg.Kind == KindType::SHAREDLIB;
  for (size_t i = 0; i < cfg.Filters.size(); i++) {
    if (cfg.Filters[i].Kind && !isLibrary)
      throw std::runtime_error("Filter " + std::to_string(i + 1) + ": \"kind\" only works in StaticLib and SharedLib projects, since other projects can't link a program");
  }

  return cfg;
}

Platform::FilterConfig Platform::ProcessFilter(lua_State *L, const std::string &where) {
  if (!lua_istable(L, -1)) {
    throw std::runtime_error(std::string("each filter must be a table, got ") + luaL_typename(L, -1));
  }

  FilterConfig cfg;
  lua_pushnil(L);
  int configIndex = lua_gettop(L) - 1;

  while (lua_next(L, configIndex) != 0) {
    std::string key = GetKey(L);

    if (StrEqual(key, "type")) {
      cfg.Type = GetStringVariable(L, "type");
    } else if (StrEqual(key, "param")) {
      cfg.Param = GetStringVariable(L, "param");
    } else if (StrEqual(key, "kind")) {
      cfg.Kind = StringToKindType(GetStringVariable(L, "kind"));
      if (cfg.Kind != KindType::STATICLIB && cfg.Kind != KindType::SHAREDLIB)
        throw std::runtime_error("\"kind\" in a filter can only be StaticLib or SharedLib");
    } else if (StrEqual(key, "required")) {
      cfg.Required = GetTableVariables(L, "required");
    } else if (StrEqual(key, "files")) {
      std::vector<std::string> tmp = GetTableVariables(L, "files");
      for (auto &file : tmp)
        cfg.Files.push_back(file);
    } else if (StrEqual(key, "includedirs")) {
      std::vector<std::string> tmp = GetTableVariables(L, "includedirs");
      for (auto &dir : tmp)
        cfg.IncludedDirectories.push_back(dir);
    } else if (StrEqual(key, "defines")) {
      cfg.Defines = GetTableVariables(L, "defines");
    } else if (StrEqual(key, "flags")) {
      cfg.CompileFlags = GetTableVariables(L, "flags");
    } else if (StrEqual(key, "asmflags")) {
      cfg.AssemblerFlags = GetTableVariables(L, "asmflags");
    } else if (StrEqual(key, "links")) {
      cfg.Links = GetTableVariables(L, "links");
    } else {
      WarnUnknownOption(where, key);
    }

    lua_pop(L, 1);
  }

  if (cfg.Type == "system") {
    if (cfg.Param != "linux" && cfg.Param != "windows" && cfg.Param != "macos")
      throw std::runtime_error("unknown system filter \"" + cfg.Param + "\", expected linux, windows or macos");
  } else if (cfg.Type == "configuration") {
    if (cfg.Param.empty())
      throw std::runtime_error("a configuration filter needs a param, like param = \"Debug\"");
    // CMake looks for packages and creates targets before the configuration is known
    if (!cfg.Required.empty())
      throw std::runtime_error("\"required\" only works in system and option filters, move it to the project");
    if (cfg.Kind)
      throw std::runtime_error("\"kind\" only works in system and option filters");
  } else if (cfg.Type == "option") {
    if (!IsValidOptionName(cfg.Param))
      throw std::runtime_error("\"" + cfg.Param + "\" is not a valid option name, use only letters, digits and _");
  } else {
    throw std::runtime_error("unknown filter type \"" + cfg.Type + "\", expected system, configuration or option");
  }
  return cfg;
}

Platform::LanguageType
Platform::StringToLanguageType(const std::string &langStr) {
  if (langStr == "C")
    return LanguageType::C;
  if (langStr == "C++")
    return LanguageType::CXX;
  if (langStr == "ASM")
    return LanguageType::ASM;
  throw std::runtime_error("unknown language \"" + langStr + "\", expected C, C++ or ASM");
}

Platform::KindType Platform::StringToKindType(const std::string &kindStr) {
  if (kindStr == "StaticLib")
    return KindType::STATICLIB;
  if (kindStr == "SharedLib")
    return KindType::SHAREDLIB;
  if (kindStr == "ConsoleApp")
    return KindType::CONSOLEAPP;
  if (kindStr == "Test")
    return KindType::TEST;
  throw std::runtime_error("unknown kind \"" + kindStr + "\", expected ConsoleApp, StaticLib, SharedLib or Test");
}

Scope<Platform> Platform::Create(const WorkspaceConfig &workspaceConfig,
                 const std::vector<ProjectFileConfig> &fileConfigs) {
  switch (m_System) {
  case Utils::System::CMAKE:
    return CreateScope<CMakePlatform>(workspaceConfig, fileConfigs);
  default:
    return nullptr;
  }
}

} // namespace Prebuild

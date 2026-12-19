#include "Platform.h"
#include "Platform/CMake/CMakePlatform.h"
#include "pbpch.h"

#include <set>
#include <string.h>

void stackdump(lua_State *L) {
  int i;
  int top = lua_gettop(L);
  std::cout << "--- Stack Dump (Top: " << top << ") ---" << std::endl;
  for (i = 1; i <= top; i++) {
    int t = lua_type(L, i);
    std::cout << i << ": ";
    switch (t) {
    case LUA_TSTRING:
      std::cout << "string: '" << lua_tostring(L, i) << "'";
      break;
    case LUA_TBOOLEAN:
      std::cout << "boolean: " << (lua_toboolean(L, i) ? "true" : "false");
      break;
    case LUA_TNUMBER:
      std::cout << "number: " << lua_tonumber(L, i);
      break;
    case LUA_TTABLE:
      std::cout << "table: (addr:" << lua_topointer(L, i) << ")";
      break;
    case LUA_TNIL:
      std::cout << "nil";
      break;
    default:
      std::cout << lua_typename(L, t);
      break;
    }
    std::cout << std::endl;
  }
  std::cout << "--- End Stack Dump ---" << std::endl;
}

namespace Prebuild {
static const char *PathKeywords[1] = {
    "${WORKSPACEDIR}",
};

struct Optional {
  int Value = 0;
  bool HasChanged = false;

  Optional operator++(int) {
    ++Value;
    HasChanged = true;
    return *this;
  }

  Optional operator--(int) {
    --Value;
    HasChanged = true;
    return *this;
  }

  operator bool() { return HasChanged; }
};

bool Platform::StrEqual(const std::string &in, const std::string &check) {
  if (strncmp(in.c_str(), check.c_str(), check.length()) == 0)
    return true;
  return false;
}

std::string GetStringVariable(lua_State *L, const std::string &variableName) {
  if (!lua_isstring(L, -1)) {
    return std::string();
  }
  return lua_tostring(L, -1);
}

std::vector<std::string> GetTableVariables(lua_State *L,
                                           const std::string variableName) {
  std::vector<std::string> out;
  if (!lua_istable(L, -1) && lua_isstring(L, -1)) {
    out.push_back(GetStringVariable(L, variableName));
  } else {
    lua_pushnil(L);
    int index = lua_gettop(L) - 1;

    while (lua_next(L, index) != 0) {
      if (lua_isstring(L, -1)) {
        out.push_back(lua_tostring(L, -1));
      }
      lua_pop(L, 1);
    }
  }
  return out;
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
    Utils::PrintError("Failed to create lua state");
    return;
  }

  // Open all required (standard) libraries
  luaL_openlibs(state);

  std::vector<ProjectFileConfig> fileConfigs = {};
  bool workspace_initialized = false;

  // The root directory comes first, Externals are added to the end as we find them
  std::vector<std::filesystem::path> directories = {m_SearchDirectory};
  std::set<std::filesystem::path> visited = {std::filesystem::weakly_canonical(m_SearchDirectory)};

  // Nothing is written until every file has loaded, so any error can just return
  for (size_t i = 0; i < directories.size(); i++) {
    // Copied, since adding to directories can move its contents
    const std::filesystem::path directory = directories[i];
    const std::filesystem::path filePath = directory / "prebuild.lua";
    const std::string fileName = filePath.generic_string();
    const bool isRoot = i == 0;

    if (!std::filesystem::exists(filePath)) {
      if (isRoot) {
        Utils::PrintError("Could not find " + fileName);
        return;
      }
      std::cout << "No prebuild.lua in " << directory.generic_string()
                << ": Assuming it's a Non-Prebuild project!" << std::endl;
      continue;
    }

    if (!LoadFile(state, filePath))
      return;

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
        if (!lua_isstring(state, -1)) {
          Utils::PrintError(fileName + ": External must be a string!");
          return;
        }
        const std::string external = lua_tostring(state, -1);
        const std::filesystem::path externalPath = directory / external;
        if (visited.insert(std::filesystem::weakly_canonical(externalPath)).second) {
          fileConfig.Externals.push_back(external);
          directories.push_back(externalPath);
        } else {
          Utils::PrintWarning(fileName + ": External \"" + external + "\" is already included, skipping");
        }
      } else if (!lua_istable(state, -1)) {
        Utils::PrintError(fileName + ": " + keyword + " must be a table!");
        return;
      } else if (keyword == "Project") {
        fileConfig.Projects.push_back(GetProjectVariables(state));
      } else if (isRoot && !workspace_initialized) {
        m_WorkspaceConfig = GetWorkspaceVariables(state);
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
      Utils::PrintError("No Workspace found in " + fileName);
      return;
    }

    fileConfigs.push_back(fileConfig);
  }

  auto platform = Create(m_WorkspaceConfig, fileConfigs);
}

bool Platform::LoadFile(lua_State *L, const std::filesystem::path &filePath) {
  const int top = lua_gettop(L);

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
    Utils::PrintError(error ? error : "Unknown lua error");
    lua_settop(L, top);
    return false;
  }
  return true;
}

// Expects the Workspace table on top of the stack, and leaves it there
Platform::WorkspaceConfig Platform::GetWorkspaceVariables(lua_State *L) {
  WorkspaceConfig cfg;
  lua_pushnil(L);
  int tableIndex = lua_gettop(L) - 1;

  while (lua_next(L, tableIndex) != 0) {
    std::string key = lua_tostring(L, -2);
    if (StrEqual(key, "name")) {
      cfg.Name = GetStringVariable(L, "name");
    } else if (StrEqual(key, "architecture")) {
      cfg.Architecture = StringToArchitectureType(GetStringVariable(L, "architecture"));
    } else if (StrEqual(key, "configurations")) {
      cfg.Configurations = GetTableVariables(L, "configurations");
    } else if (StrEqual(key, "defines")) {
      cfg.Defines = GetTableVariables(L, "defines");
    } else if (StrEqual(key, "flags")) {
      cfg.CompileFlags = GetTableVariables(L, "flags");
    }
    lua_pop(L, 1);
  }

  if (cfg.Configurations.empty()) {
    cfg.Configurations = {"Debug", "Release"};
  }
  return cfg;
}

// Expects the Project table on top of the stack, and leaves it there
Platform::ProjectConfig Platform::GetProjectVariables(lua_State *L) {
  ProjectConfig cfg;
  lua_pushnil(L);
  int tableIndex = lua_gettop(L) - 1;

  while (lua_next(L, tableIndex) != 0) {
    std::string key = lua_tostring(L, -2);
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
    } else if (StrEqual(key, "links")) {
      cfg.Links = GetTableVariables(L, "links");
    } else if (StrEqual(key, "defines")) {
      cfg.Defines = GetTableVariables(L, "defines");
    } else if (StrEqual(key, "flags")) {
      cfg.CompileFlags = GetTableVariables(L, "flags");
    }

    else if (StrEqual(key, "filters")) {
      if (lua_istable(L, -1)) {
        lua_pushnil(L);
        int configIndex = lua_gettop(L) - 1;

        while (lua_next(L, configIndex) != 0) {
          FilterConfig filter = ProcessFilter(L);
          cfg.Filters.push_back(filter);
          lua_pop(L, 1);
        }
      }
    }

    lua_pop(L, 1);
  }

  return cfg;
}

Platform::FilterConfig Platform::ProcessFilter(lua_State *L) {
  FilterConfig cfg;
  if (lua_istable(L, -1)) {
    lua_pushnil(L);
    int configIndex = lua_gettop(L) - 1;

    while (lua_next(L, configIndex) != 0) {
      std::string key = lua_tostring(L, -2);

      if (StrEqual(key, "type")) {
        cfg.Type = GetStringVariable(L, "type");
      } else if (StrEqual(key, "param")) {
        cfg.Param = GetStringVariable(L, "param");
      } else if (StrEqual(key, "files")) {
        std::vector<std::string> tmp = GetTableVariables(L, "files");
        for (auto &file : tmp)
          cfg.Files.push_back(file);
      } else if (StrEqual(key, "defines")) {
        cfg.Defines = GetTableVariables(L, "defines");
      } else if (StrEqual(key, "flags")) {
        cfg.CompileFlags = GetTableVariables(L, "flags");
      } else if (StrEqual(key, "links")) {
        cfg.Links = GetTableVariables(L, "links");
      }

      lua_pop(L, 1);
    }
  }
  return cfg;
}

Platform::ArchitectureType
Platform::StringToArchitectureType(const std::string &archStr) {
  if (StrEqual(archStr, "x86"))
    return ArchitectureType::X86;
  if (StrEqual(archStr, "x64"))
    return ArchitectureType::X64;

  return ArchitectureType::X64;
}

Platform::LanguageType
Platform::StringToLanguageType(const std::string &langStr) {
  if (langStr == "C")
    return LanguageType::C;
  if (langStr == "C++")
    return LanguageType::CXX;
  return LanguageType::CXX;
}

Platform::KindType Platform::StringToKindType(const std::string &kindStr) {
  if (kindStr == "StaticLib")
    return KindType::STATICLIB;
  if (kindStr == "SharedLib")
    return KindType::SHAREDLIB;
  if (kindStr == "ConsoleApp")
    return KindType::CONSOLEAPP;
  return KindType::CONSOLEAPP;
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

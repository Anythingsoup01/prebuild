#pragma once
#include "Core.h"
#include "Core/Utils.h"

#include <lua.hpp>

const size_t NPOS = std::string::npos;

namespace Prebuild {
class Platform {
public:
  enum class KindType {
    STATICLIB,
    SHAREDLIB,
    CONSOLEAPP,
    TEST,
  };

  enum class LanguageType {
    C,
    CXX,
    ASM,
  };

public:
  // A switch set with cmake -DNAME=ON, used by option filters
  struct OptionConfig {
    std::string Name;
    std::string Description;
  };

  struct WorkspaceConfig {
    std::filesystem::path WorkingDirectory;
    std::string Name;
    // Oldest CMake version allowed to build the generated files
    std::string CMakeVersion = "3.20";

    // Allowed build types, the first is the default. Empty leaves it up to CMake
    std::vector<std::string> Configurations;
    std::vector<std::string> Defines;
    std::vector<std::string> CompileFlags;
    std::vector<std::string> AssemblerFlags;
    std::vector<OptionConfig> Options;

    std::vector<std::string> Externals;
  };

  struct ProjectConfig;

  struct FilterConfig {
    std::string Type;
    std::string Param;
    // Replaces the kind of the project, only StaticLib or SharedLib
    std::optional<KindType> Kind;
    std::vector<std::string> Required;
    std::vector<std::filesystem::path> Files;
    std::vector<std::filesystem::path> IncludedDirectories;
    std::vector<std::string> Defines;
    std::vector<std::string> Links;
    std::vector<std::string> CompileFlags;
    std::vector<std::string> AssemblerFlags;
    ProjectConfig *ParentProject;
  };

  struct ProjectConfig {
    std::string Name;
    std::string Dialect;
    LanguageType Language = LanguageType::CXX;
    KindType Kind = KindType::CONSOLEAPP;

    std::string PrecompiledHeader;

    // Packages that have to be installed
    std::vector<std::string> Required;

    std::filesystem::path WorkingDirectory;

    std::vector<std::filesystem::path> Files;
    std::vector<std::filesystem::path> IncludedDirectories;
    std::vector<std::string> Defines;
    std::vector<std::string> Links;
    std::vector<std::string> CompileFlags;
    std::vector<std::string> AssemblerFlags;

    std::vector<FilterConfig> Filters;
  };

  struct ProjectFileConfig {
    std::filesystem::path Directory;
    std::vector<ProjectConfig> Projects;
    std::vector<std::string> Externals;
  };

  WorkspaceConfig m_WorkspaceConfig;

public:
  Platform() = default;
  Platform(const Utils::System &system,
           const std::filesystem::path &searchDirectory =
               std::filesystem::current_path());
  virtual ~Platform() {}
  static bool StrEqual(const std::string &in, const std::string &check);

private:
  // Runs a prebuild.lua, leaving a list of its { keyword, value } declarations on
  // top of the Lua stack. Throws if the file has an error.
  void LoadFile(lua_State *L, const std::filesystem::path &filePath);

  // where is the file and block being read, for warnings
  WorkspaceConfig GetWorkspaceVariables(lua_State *L, const std::string &where);
  ProjectConfig GetProjectVariables(lua_State *L, const std::string &where);

  std::vector<OptionConfig> GetOptions(lua_State *L, const std::string &where);
  FilterConfig ProcessFilter(lua_State *L, const std::string &where);

  LanguageType StringToLanguageType(const std::string &langStr);
  KindType StringToKindType(const std::string &kindStr);

  // Throws if a test links a program, which only works with libraries
  void CheckTestLinks(const std::vector<ProjectFileConfig> &fileConfigs);
  // Warns about filters that are never used or use an undeclared option
  void CheckFilters(const std::vector<ProjectFileConfig> &fileConfigs);

  Scope<Platform> Create(const WorkspaceConfig &workspaceConfig,
                         const std::vector<ProjectFileConfig> &fileConfigs);

private:
  Utils::System m_System;
  std::filesystem::path m_SearchDirectory;
};
} // namespace Prebuild

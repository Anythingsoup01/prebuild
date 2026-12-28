#include "pbpch.h"

#include "CMakePlatform.h"
#include "Core/Utils.h"

#include <map>
#include <set>
#include <stdexcept>

namespace Prebuild {
// Which option in the prebuild.lua has the flags for a language
enum class FlagType {
  COMPILER,  // flags
  ASSEMBLER, // asmflags
};

struct SourceLanguage {
  std::string Name; // What CMake calls it
  std::vector<std::string> Extensions;
  FlagType Flags;
};

// Every language Prebuild can enable, in the order CMake enables them. To support
// another one, add a line here. Files with a listed extension enable their language
static const std::vector<SourceLanguage> SourceLanguages = {
    // No extensions, these are enabled by the language of a project
    {"C", {}, FlagType::COMPILER},
    {"CXX", {}, FlagType::COMPILER},
    // Has to come after C and CXX, since it uses their compiler
    {"ASM", {".s", ".S"}, FlagType::ASSEMBLER},
    {"ASM_NASM", {".asm", ".nasm"}, FlagType::ASSEMBLER},
};

// Returns nullptr for files that are left up to CMake, such as .cpp
static const SourceLanguage *FindLanguage(const std::filesystem::path &file) {
  const std::string extension = file.extension().string();
  for (auto &language : SourceLanguages) {
    if (std::find(language.Extensions.begin(), language.Extensions.end(), extension) != language.Extensions.end())
      return &language;
  }
  return nullptr;
}

// Keeps a value with spaces (or other special characters) as one CMake argument
static std::string QuoteAlways(const std::string &value) {
  std::string out = "\"";
  for (char c : value) {
    if (c == '"' || c == '\\')
      out += '\\';
    out += c;
  }
  return out + "\"";
}

static std::string Quote(const std::string &value) {
  if (value.find_first_of(" \t()#") == NPOS)
    return value;
  return QuoteAlways(value);
}

// Makes a value apply only if a CMake generator expression is true
static std::string OnlyIf(const std::string &expression, std::string value) {
  // A plain '>' would end the expression early
  if (value.find("$<") == NPOS) {
    for (size_t i = value.find('>'); i != NPOS; i = value.find('>', i)) {
      value.replace(i, 1, "$<ANGLE-R>");
      i += strlen("$<ANGLE-R>");
    }
  }
  return "$<" + expression + ":" + value + ">";
}

// Makes a value apply to one configuration only, or to all of them if config is empty.
// CMake picks the configuration while building, so this also works for Visual
// Studio and Xcode, where CMAKE_BUILD_TYPE isn't set
static std::string ForConfig(const std::string &value, const std::string &config) {
  if (config.empty())
    return value;
  return OnlyIf("$<CONFIG:" + config + ">", value);
}

// Assemblers don't understand compiler flags, so each flag is only given to
// the languages it's meant for
static std::string ForLanguages(const std::string &flag, FlagType type) {
  std::string names;
  for (auto &language : SourceLanguages) {
    if (language.Flags == type)
      names += (names.empty() ? "" : ",") + language.Name;
  }
  return OnlyIf("$<COMPILE_LANGUAGE:" + names + ">", flag);
}

CMakePlatform::CMakePlatform(const WorkspaceConfig &workspaceConfig,
                             const std::vector<ProjectFileConfig> &fileConfigs)
    : m_WorkspaceConfig(workspaceConfig), m_FileConfigs(fileConfigs) {
  Build();
}

// The language that has to be enabled for a project, and that can link it.
// ASM projects use C, since CMake can't link with an assembler. The assemblers
// themselves are enabled by the files
static std::string LanguageName(Platform::LanguageType language) {
  return language == Platform::LanguageType::CXX ? "CXX" : "C";
}

// BUILDING CMAKELISTS
// -----------------------------------------------------------------------

void CMakePlatform::Build() {
  // Instead of using stringstream to hold the entire file buffer, we will
  // break it into each "chunk" so it can be appended correctly
  std::vector<std::string> rootFileBlocks = {};

  // Path and contents of every file, only written once all of them are ready
  std::vector<std::pair<std::filesystem::path, std::string>> outputs = {};

  // Looping over each File Config
  for (auto &cfg : m_FileConfigs) {
    std::stringstream ss;
    // Looping over each project in the File Config
    for (auto &proj : cfg.Projects) {
      // These are a global so the entire project can compile dependencies of different languages and link them
      m_Languages[""].insert(LanguageName(proj.Language));
      std::string block = BuildProject(proj, cfg.Directory);

      if (cfg.Directory.string() == m_WorkspaceConfig.WorkingDirectory.string()) {
        rootFileBlocks.push_back(block);
      } else {
        ss << block << "\n\n";
      }
    }

    for (auto &ext : cfg.Externals) {
      std::string block = "add_subdirectory(" + Quote(ext) + ")\n";

      if (cfg.Directory.string() == m_WorkspaceConfig.WorkingDirectory.string()) {
        rootFileBlocks.push_back(block);
      } else {
        ss << block << "\n\n";
      }
    }

    if (ss.str().empty()) {
      continue;
    }

    outputs.push_back({cfg.Directory / "CMakeLists.txt", ss.str()});
  }

  std::stringstream ss;
  ss << "cmake_minimum_required(VERSION " << m_WorkspaceConfig.CMakeVersion << ")\n"
     << "set(CMAKE_EXPORT_COMPILE_COMMANDS ON)\n"
     << "project(" << m_WorkspaceConfig.Name << " LANGUAGES";
  for (auto &language : SourceLanguages) {
    if (m_Languages[""].count(language.Name) != 0)
      ss << " " << language.Name;
  }
  ss << ")\n";
  ss << BuildConfigurations() << BuildEnableTesting() << BuildOptions() << BuildEnableLanguages() << BuildRequired();
  if (!m_WorkspaceConfig.Defines.empty()) {
    ss << "set(GDEFINES\n";
    for (auto &def : m_WorkspaceConfig.Defines)
      ss << "    " << Quote(def) << std::endl;
    ss << ")\n\n";
  }
  if (!m_WorkspaceConfig.CompileFlags.empty() || !m_WorkspaceConfig.AssemblerFlags.empty()) {
    ss << "add_compile_options(\n";
    for (auto &flag : m_WorkspaceConfig.CompileFlags)
      ss << "    " << Quote(ForLanguages(flag, FlagType::COMPILER)) << "\n";
    for (auto &flag : m_WorkspaceConfig.AssemblerFlags)
      ss << "    " << Quote(ForLanguages(flag, FlagType::ASSEMBLER)) << "\n";
    ss << ")\n\n";
  }

  for (auto &block : rootFileBlocks) {
    ss << block << "\n";
  }
  outputs.push_back({m_WorkspaceConfig.WorkingDirectory / "CMakeLists.txt", ss.str()});

  for (auto &[path, contents] : outputs) {
    std::ofstream out(path);
    out << contents;
    out.close();
    if (!out)
      throw std::runtime_error("Could not write " + path.generic_string());
  }
}

// False when another project includes this one
static const char *TopLevelCondition = "CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR";

// Sets which build types exist, the first one is used if none is chosen
std::string CMakePlatform::BuildConfigurations() {
  if (m_WorkspaceConfig.Configurations.empty())
    return std::string();

  std::string list;
  for (auto &configuration : m_WorkspaceConfig.Configurations)
    list += " " + Quote(configuration);

  std::stringstream out;
  // A project that includes this one picks the build type itself
  out << "\nif(" << TopLevelCondition << ")\n"
      << "set(PREBUILD_CONFIGURATIONS" << list << ")\n"
      << "get_property(PREBUILD_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)\n"
      // Visual Studio, Xcode... where it's chosen while building
      << "if(PREBUILD_MULTI_CONFIG)\n"
      << "set(CMAKE_CONFIGURATION_TYPES ${PREBUILD_CONFIGURATIONS})\n"
      // Makefiles, Ninja... where it's chosen with CMAKE_BUILD_TYPE
      << "elseif(NOT CMAKE_BUILD_TYPE)\n"
      << "set(CMAKE_BUILD_TYPE " << Quote(m_WorkspaceConfig.Configurations.front()) << ")\n"
      << "elseif(NOT CMAKE_BUILD_TYPE IN_LIST PREBUILD_CONFIGURATIONS)\n"
      << "message(FATAL_ERROR \"Unknown configuration ${CMAKE_BUILD_TYPE}, expected one of: ${PREBUILD_CONFIGURATIONS}\")\n"
      << "endif()\n"
      << "endif()\n\n";
  return out.str();
}

// Has to be in the root file, for ctest to work from the build folder
std::string CMakePlatform::BuildEnableTesting() {
  for (auto &file : m_FileConfigs) {
    for (auto &project : file.Projects) {
      if (project.Kind == KindType::TEST)
        return std::string("if(") + TopLevelCondition + ")\nenable_testing()\nendif()\n\n";
    }
  }
  return std::string();
}

// Before BuildRequired, which can use them
std::string CMakePlatform::BuildOptions() {
  if (m_WorkspaceConfig.Options.empty())
    return std::string();

  std::stringstream out;
  for (auto &option : m_WorkspaceConfig.Options)
    out << "option(" << option.Name << " " << QuoteAlways(option.Description) << " OFF)\n";
  out << "\n";
  return out.str();
}

static std::string SystemCondition(const std::string &system) {
  if (system == "linux")
    return "UNIX AND NOT APPLE";
  if (system == "windows")
    return "WIN32";
  return "APPLE";
}

// What goes in the if() of a system or option filter
static std::string FilterCondition(const Platform::FilterConfig &filter) {
  if (filter.Type == "option")
    return filter.Param;
  return SystemCondition(filter.Param);
}

// What goes in the if() around everything a project or filter needs from the root
// file, empty if it's always needed. Leave out the filter for the project itself
static std::string RootCondition(const Platform::ProjectConfig &project, const Platform::FilterConfig *filter = nullptr) {
  std::string condition = project.Kind == Platform::KindType::TEST ? TopLevelCondition : "";
  // The configuration isn't known yet when CMake reads the root file
  if (filter && filter->Type != "configuration")
    condition += (condition.empty() ? "" : " AND ") + FilterCondition(*filter);
  return condition;
}

// Languages that are only needed for one system, option or for tests. The others
// are in project(). After BuildOptions, since the conditions can use them
std::string CMakePlatform::BuildEnableLanguages() {
  std::stringstream out;
  for (auto &[condition, names] : m_Languages) {
    std::stringstream block;
    for (auto &language : SourceLanguages) {
      if (names.count(language.Name) != 0 && m_Languages[""].count(language.Name) == 0)
        block << "enable_language(" << language.Name << ")\n";
    }
    if (block.tellp() > 0)
      out << "if(" << condition << ")\n" << block.str() << "endif()\n";
  }
  if (out.tellp() > 0)
    out << "\n";
  return out.str();
}

// In the root file, so a package is also found by projects in other folders
// that link to the one that needs it
std::string CMakePlatform::BuildRequired() {
  std::stringstream out;
  std::set<std::string> always;
  for (auto &file : m_FileConfigs) {
    for (auto &project : file.Projects) {
      if (project.Kind == KindType::TEST)
        continue;
      for (auto &package : project.Required) {
        // Not quoted, so a version or components can be added to the name
        if (always.insert(package).second)
          out << "find_package(" << package << " REQUIRED)\n";
      }
    }
  }

  // Packages that are only needed for one system or for tests, grouped by condition
  std::map<std::string, std::set<std::string>> conditional;
  auto add = [&](const std::string &condition, const std::vector<std::string> &packages) {
    for (auto &package : packages) {
      if (always.count(package) == 0)
        conditional[condition].insert(package);
    }
  };
  for (auto &file : m_FileConfigs) {
    for (auto &project : file.Projects) {
      if (project.Kind == KindType::TEST)
        add(RootCondition(project), project.Required);
      for (auto &filter : project.Filters) {
        if (filter.Type != "configuration")
          add(RootCondition(project, &filter), filter.Required);
      }
    }
  }
  for (auto &[condition, packages] : conditional) {
    out << "if (" << condition << ")\n";
    for (auto &package : packages)
      out << "find_package(" << package << " REQUIRED)\n";
    out << "endif()\n";
  }

  if (out.tellp() > 0)
    out << "\n";
  return out.str();
}

// PROJECT_SOURCE_DIR stays correct when another project includes this one,
// CMAKE_SOURCE_DIR would be the folder of that other project
static const char *WorkspaceKeyword = "${WORKSPACEDIR}";
static const char *CMakeWorkspaceDir = "${PROJECT_SOURCE_DIR}";

static bool UsesWorkspaceDir(const std::filesystem::path &path) {
  return !path.empty() && *path.begin() == WorkspaceKeyword;
}

// Swaps a leading ${WORKSPACEDIR} for its CMake equivalent
static std::filesystem::path ExpandKeyword(const std::filesystem::path &path) {
  if (!UsesWorkspaceDir(path))
    return path;
  return CMakeWorkspaceDir / path.lexically_relative(WorkspaceKeyword);
}

// '*' matches within one folder, '**' matches across folders.
// "**/" can also match no folder at all, so "src/**/*.cpp" includes "src/main.cpp"
static bool MatchesWildcard(const char *pattern, const char *path) {
  if (*pattern == '\0')
    return *path == '\0';

  if (*pattern != '*')
    return *pattern == *path && MatchesWildcard(pattern + 1, path + 1);

  const bool crossFolders = pattern[1] == '*';
  const char *rest = pattern + (crossFolders ? 2 : 1);
  if (crossFolders && *rest == '/' && MatchesWildcard(rest + 1, path))
    return true;

  // Try letting the wildcard consume 0, 1, 2... characters
  for (;; path++) {
    if (MatchesWildcard(rest, path))
      return true;
    if (*path == '\0' || (*path == '/' && !crossFolders))
      return false;
  }
}

// Returns the files matching a wildcard, sorted and written the way CMake needs them
static std::vector<std::string> FindFiles(const std::filesystem::path &file, const std::filesystem::path &projectDir, const std::filesystem::path &workspaceDir) {
  const bool usesWorkspace = UsesWorkspaceDir(file);
  const std::filesystem::path pattern = usesWorkspace ? file.lexically_relative(WorkspaceKeyword) : file;

  // Split "src/core/**/*.cpp" into the folder "src/core" and the wildcard "**/*.cpp"
  std::filesystem::path folder;
  std::string wildcard;
  for (auto &part : pattern) {
    if (wildcard.empty() && part.string().find('*') == NPOS) {
      folder /= part;
    } else {
      if (!wildcard.empty())
        wildcard += "/";
      wildcard += part.string();
    }
  }

  // Where to look on disk, and what to write in front of each result
  std::filesystem::path searchPath = usesWorkspace ? workspaceDir : projectDir;
  if (!folder.empty())
    searchPath /= folder;
  const std::filesystem::path prefix = usesWorkspace ? CMakeWorkspaceDir / folder : folder;

  // Without "**" there is no need to look deeper than the wildcard itself goes
  const bool recursive = wildcard.find("**") != NPOS;
  const int maxDepth = std::count(wildcard.begin(), wildcard.end(), '/');

  std::vector<std::string> out;
  std::filesystem::recursive_directory_iterator it(searchPath), end;
  for (; it != end; ++it) {
    if (!recursive && it.depth() >= maxDepth)
      it.disable_recursion_pending();
    if (!it->is_regular_file())
      continue;

    const std::filesystem::path found = it->path().lexically_relative(searchPath);
    if (MatchesWildcard(wildcard.c_str(), found.generic_string().c_str()))
      out.push_back((prefix / found).generic_string());
  }

  // The order on disk isn't guaranteed
  std::sort(out.begin(), out.end());
  return out;
}

std::string CMakePlatform::BuildProjectFiles(const std::string &projName, const std::vector<std::filesystem::path>& files, const std::filesystem::path &relPath, const std::string &condition, const std::string &config) {
  std::stringstream out;
  std::map<std::string, std::vector<std::string>> languageFiles;

  auto addFile = [&](const std::string &path) {
    out << Quote(ForConfig(path, config)) << "\n";
    if (const SourceLanguage *language = FindLanguage(path)) {
      m_Languages[condition].insert(language->Name);
      languageFiles[language->Name].push_back(path);
    }
  };

  out << "target_sources(" << projName << " PRIVATE\n";
  for (auto &file : files) {
    if (file.string().find('*') == NPOS) {
      addFile(ExpandKeyword(file).generic_string());
      continue;
    }

    try {
      std::vector<std::string> found = FindFiles(file, relPath, m_WorkspaceConfig.WorkingDirectory);
      if (found.empty())
        Utils::PrintWarning(projName + ": No files match \"" + file.generic_string() + "\"");
      for (auto &path : found)
        addFile(path);
    } catch (const std::filesystem::filesystem_error &e) {
      throw std::runtime_error(projName + ": Could not search \"" + file.generic_string() + "\": " + e.what());
    }
  }

  out << ")\n";

  // Languages can share an extension, like .asm. Without this, the one CMake
  // enabled last would get the file
  for (auto &[language, paths] : languageFiles) {
    out << "set_source_files_properties(\n";
    for (auto &path : paths)
      out << Quote(path) << "\n";
    out << "PROPERTIES LANGUAGE " << language << ")\n";
  }

  return out.str();
}

// Goes by the extensions in the prebuild.lua, which wildcards like "src/*.asm" also have
static bool OnlyHasAssembly(const Platform::ProjectConfig &proj) {
  std::vector<std::filesystem::path> files = proj.Files;
  for (auto &filter : proj.Filters)
    files.insert(files.end(), filter.Files.begin(), filter.Files.end());

  for (auto &file : files) {
    const SourceLanguage *language = FindLanguage(file);
    if (!language || language->Flags != FlagType::ASSEMBLER)
      return false;
  }
  return !files.empty();
}

// Filters can replace the kind of a library, the first one that matches is used
std::string CMakePlatform::BuildProjectKind(const ProjectConfig &proj) {
  std::stringstream out;
  bool first = true;
  for (auto &filter : proj.Filters) {
    if (!filter.Kind)
      continue;
    out << (first ? "if(" : "elseif(") << FilterCondition(filter) << ")\n"
        << BuildProjectKind(proj.Name, *filter.Kind);
    first = false;
  }

  if (first)
    return BuildProjectKind(proj.Name, proj.Kind);

  out << "else()\n" << BuildProjectKind(proj.Name, proj.Kind) << "endif()\n";
  return out.str();
}

std::string CMakePlatform::BuildProjectKind(const std::string &projName, const KindType &projKind) {
  std::stringstream out;
  switch (projKind) {
    case KindType::STATICLIB: {
      out << "add_library(" << projName << " STATIC)\n";
      break;
    }
    case KindType::SHAREDLIB: {
      out << "add_library(" << projName << " SHARED)\n";
      break;
    }
    case KindType::TEST:
    case KindType::CONSOLEAPP: {
      out << "add_executable(" << projName << ")\n";
      break;
    }
  }
  return out.str();
}

std::string CMakePlatform::BuildProjectLanguage(const std::string &projName, const LanguageType &projLang, const std::string &projDialect) {
  // Assembly has no standard to set
  if (projLang == LanguageType::ASM)
    return std::string();

  std::stringstream out;

  out << "set_property(TARGET " << projName << " ";
  switch (projLang) {
    case LanguageType::C: {
      out << "PROPERTY C_STANDARD " << projDialect;
    break;
    }
    case LanguageType::CXX: {
      out << "PROPERTY CXX_STANDARD " << projDialect;
      break;
    }
    case LanguageType::ASM:
      break;
  }
  out << ")\n";
  return out.str();
}

std::string CMakePlatform::BuildProjectIncludeDirs(const std::string &projName, const std::vector<std::filesystem::path> &projIncludeDirs, const std::string &config) {
  std::stringstream out;
  out << "target_include_directories(" << projName << " PRIVATE\n";
  for (auto &dir : projIncludeDirs) {
    std::filesystem::path path = ExpandKeyword(dir);
    // CMake only resolves relative folders outside of $<CONFIG:...>
    const bool startsWithVariable = path.generic_string().compare(0, 2, "${") == 0;
    if (!config.empty() && path.is_relative() && !startsWithVariable)
      path = "${CMAKE_CURRENT_SOURCE_DIR}" / path;
    out << Quote(ForConfig(path.generic_string(), config)) << "\n";
  }

  out << ")\n";

  return out.str();
}

std::string CMakePlatform::BuildProjectLinks(const std::string &projName, const std::vector<std::string> projLinks, const std::string &config) {
  std::stringstream out;
  out << "target_link_libraries(" << projName << "\n";

  for (auto &src : projLinks) {
    out << Quote(ForConfig(src, config)) << "\n";
  }

  out << ")\n";
  return out.str();
}

std::string CMakePlatform::BuildTestIncludeDirs(const std::string &projName, const std::vector<std::string> &links, const std::string &config) {
  std::stringstream out;
  for (auto &file : m_FileConfigs) {
    for (auto &project : file.Projects) {
      // Links can also be system libraries, which have no include directories here
      if (std::find(links.begin(), links.end(), project.Name) == links.end())
        continue;
      out << "target_include_directories(" << projName << " PRIVATE "
          << Quote(ForConfig("$<TARGET_PROPERTY:" + project.Name + ",INCLUDE_DIRECTORIES>", config)) << ")\n";
    }
  }
  return out.str();
}

std::string CMakePlatform::BuildProjectFlags(const std::string &projName, const std::vector<std::string> &projFlags, const std::vector<std::string> &projAsmFlags, const std::string &config) {
  std::stringstream out;
  out << "target_compile_options(" << projName << " PRIVATE\n";
  for (auto &flag : projFlags)
    out << Quote(ForLanguages(ForConfig(flag, config), FlagType::COMPILER)) << "\n";
  for (auto &flag : projAsmFlags)
    out << Quote(ForLanguages(ForConfig(flag, config), FlagType::ASSEMBLER)) << "\n";
  out << ")\n";
  return out.str();
}

std::string CMakePlatform::BuildProjectDefines(const std::string &projName, const std::vector<std::string> projDefines, const std::string &config) {
  std::stringstream out;
  out << "target_compile_definitions(" << projName << " PUBLIC\n";
  for (auto &define : projDefines)
    out << Quote(ForConfig(define, config)) << "\n";
  out << ")\n";
  return out.str();
}

std::string CMakePlatform::BuildProject(ProjectConfig &proj, const std::filesystem::path &relPath) {
  std::stringstream out;
  const bool isTest = proj.Kind == KindType::TEST;

  // Other projects that include this one don't need its tests
  if (isTest)
    out << "if(" << TopLevelCondition << ")\n";

  out << BuildProjectKind(proj) << "\n";
  out << BuildProjectLanguage(proj.Name, proj.Language, proj.Dialect);
  // CMake can't link with an assembler, so use the compiler of the project's language
  if (proj.Language == LanguageType::ASM || OnlyHasAssembly(proj))
    out << "set_property(TARGET " << proj.Name << " PROPERTY LINKER_LANGUAGE " << LanguageName(proj.Language) << ")\n";

  if (!proj.Files.empty()) {
    out << BuildProjectFiles(proj.Name, proj.Files, relPath, RootCondition(proj)) << "\n";
  }
 
  if (!proj.PrecompiledHeader.empty()) {
    out << "target_precompile_headers(" << proj.Name << " PRIVATE "
       << Quote(ExpandKeyword(proj.PrecompiledHeader).generic_string()) << ")\n\n";
  }

  if (!proj.IncludedDirectories.empty()) {
    out << BuildProjectIncludeDirs(proj.Name, proj.IncludedDirectories) << "\n";
  }

  if (!proj.Links.empty()) {
    out << BuildProjectLinks(proj.Name, proj.Links) << "\n";
    if (isTest)
      out << BuildTestIncludeDirs(proj.Name, proj.Links) << "\n";
  }
  if (!proj.CompileFlags.empty() || !proj.AssemblerFlags.empty()) {
    out << BuildProjectFlags(proj.Name, proj.CompileFlags, proj.AssemblerFlags) << "\n";
  }

  if (!proj.Defines.empty()) {
    out << BuildProjectDefines(proj.Name, proj.Defines) << "\n";
  }

  if (!m_WorkspaceConfig.Defines.empty() && !proj.Name.empty()) {
    out << "target_compile_definitions(" << proj.Name << " PUBLIC ${GDEFINES})\n";
  }

  for (auto &filter : proj.Filters) {
    filter.ParentProject = &proj;
    out << BuildFilter(filter);
  }

  // Runs in the folder of the prebuild.lua, so tests can open files next to it
  if (isTest) {
    out << "add_test(NAME " << proj.Name << " COMMAND " << proj.Name << " WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})\n"
        << "endif()\n";
  }

  return out.str();
}

std::string CMakePlatform::BuildFilter(const FilterConfig &cfg) {
  std::stringstream out;

  // System and option filters wrap everything in an if(), configuration filters mark each value
  const bool isConfiguration = StrEqual(cfg.Type, "configuration");
  const std::string config = isConfiguration ? cfg.Param : "";

  if (!cfg.Files.empty()) {
    out << BuildProjectFiles(cfg.ParentProject->Name, cfg.Files, cfg.ParentProject->WorkingDirectory, RootCondition(*cfg.ParentProject, &cfg), config) << "\n";
  }

  if (!cfg.IncludedDirectories.empty()) {
    out << BuildProjectIncludeDirs(cfg.ParentProject->Name, cfg.IncludedDirectories, config) << "\n";
  }

  if (!cfg.Defines.empty()) {
    out << BuildProjectDefines(cfg.ParentProject->Name, cfg.Defines, config) << "\n";
  }

  if (!cfg.Links.empty()) {
    out << BuildProjectLinks(cfg.ParentProject->Name, cfg.Links, config) << "\n";
    if (cfg.ParentProject->Kind == KindType::TEST)
      out << BuildTestIncludeDirs(cfg.ParentProject->Name, cfg.Links, config) << "\n";
  }

  if (!cfg.CompileFlags.empty() || !cfg.AssemblerFlags.empty()) {
    out << BuildProjectFlags(cfg.ParentProject->Name, cfg.CompileFlags, cfg.AssemblerFlags, config) << "\n";
  }

  // A filter that only changes the kind has nothing left to write here
  if (isConfiguration || out.tellp() == 0)
    return out.str();
  return "if (" + FilterCondition(cfg) + ")\n\n" + out.str() + "endif()\n";
}

} // namespace Prebuild

-- An external has no Workspace of its own, it uses the one from the root file.
-- Paths are relative to this folder.
Project = {
  name = "example-lib",
  kind = "StaticLib",
  language = "C++",
  dialect = "17",

  files = {
    "src/*.cpp",
  },

  includedirs = {
    "include",
    -- ${WORKSPACEDIR} is the folder of the root file
    "${WORKSPACEDIR}/include",
  },

  -- CMake stops if one of these isn't installed. Can have a version: "ZLIB 1.2"
  required = {
    "Threads",
  },

  links = {
    "Threads::Threads",
  },

  defines = {
    "EXAMPLE_LIB",
  },

  -- Only passed to the compiler for this project, one flag per entry
  flags = {
    "-Wextra",
  },

  -- The same for assembly files, which don't get the flags above
  -- asmflags = { "-g" },

  -- Filters add to the values above, but only for one system, configuration or option.
  -- They can have files, includedirs, defines, links, flags and asmflags.
  -- System and option filters can also have required and kind
  filters = {
    {
      type = "system",
      param = "linux", -- linux, windows or macos

      files = { "src/linux/*.cpp" },
      defines = { "EXAMPLE_LINUX" },
    },
    {
      type = "system",
      param = "windows",

      files = { "src/windows/*.cpp" },
    },
    {
      type = "configuration",
      param = "Debug", -- Debug, Release, RelWithDebInfo...

      -- A single value doesn't need a list
      defines = "EXAMPLE_DEBUG",
    },
    {
      type = "option",
      param = "EXAMPLE_SHARED", -- An option from the Workspace, when it's on

      -- Replaces the kind above, StaticLib or SharedLib only
      kind = "SharedLib",
      defines = "EXAMPLE_SHARED",
    },
  },
}

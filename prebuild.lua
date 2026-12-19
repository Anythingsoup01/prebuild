Workspace = {
  name = "Prebuild",
}

Project = {
  name = "prebuild",
  language = "C++",
  dialect = "20",
  kind = "ConsoleApp",

  pch = "Prebuild/src/pbpch.h",

  files = {
    "Prebuild/src/**.cpp",
  },

  includedirs = {
    "Prebuild/src",
    "vendor/lua/src",
  },

  links = {
    "lua",
  },
}

External = "vendor/lua"

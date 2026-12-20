Project = {
  name = "Test-Ext",
  kind = "StaticLib",
  language = "C",
  dialect = "99",

  required = {
    "Threads",
  },

  links = {
    "Threads::Threads",
  },

  files = {
    "src/**.c",
  },

  includedirs = {
    "include",
    "${WORKSPACEDIR}/include"
  },

  defines = {
    "TEST_DEFINES"
  }
}


set(PHIRAP_NAPPGUI_FOLDER "/usr/local/nappgui")
set(PHIRAP_GO_FOLDERS /opt/homebrew/bin /usr/local/bin /usr/local/go/bin)
set(DEPLOYMENT_TARGET_OSX "14.0" CACHE STRING "Oldest macOS version")

find_program(PHIRAP_BREW NAMES brew PATHS /opt/homebrew/bin /usr/local/bin)
if(PHIRAP_BREW)
  foreach(formula openssl@3 expat zlib libstrophe libotr libgcrypt libgpg-error tdlib webp)
    execute_process(
      COMMAND "${PHIRAP_BREW}" --prefix ${formula}
      OUTPUT_VARIABLE folder
      OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET)
    if(folder AND IS_DIRECTORY "${folder}")
      list(APPEND CMAKE_PREFIX_PATH "${folder}")
      if(IS_DIRECTORY "${folder}/lib/pkgconfig")
        set(ENV{PKG_CONFIG_PATH} "${folder}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
      endif()
      if(formula STREQUAL "openssl@3" AND NOT OPENSSL_ROOT_DIR)
        set(OPENSSL_ROOT_DIR "${folder}")
      endif()
    endif()
  endforeach()
else()
  message(STATUS "Homebrew: not found; XMPP and Telegram libraries must be in CMAKE_PREFIX_PATH")
endif()

macro(phirap_find_xmpp)
  phirap_find_strophe()
endmacro()

macro(phirap_find_telegram)
  phirap_find_tdjson()
endmacro()

function(phirap_platform_target target)
  phirap_use_webp_pkgconfig(${target})
  phirap_use_library_folders(${target})
  target_link_libraries(${target} curl)
  phirap_curl_enabled(${target})
endfunction()

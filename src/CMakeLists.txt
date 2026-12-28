nap_desktop_app(phirap "" NRC_NONE)
target_include_directories(phirap PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(phirap PRIVATE
  PHIRAP_TELEGRAM_APP_API_ID="${PHIRAP_TELEGRAM_APP_API_ID}"
  PHIRAP_TELEGRAM_APP_API_HASH="${PHIRAP_TELEGRAM_APP_API_HASH}")

if(PHIRAP_XMPP_TARGET)
  target_compile_definitions(phirap PRIVATE PHIRAP_HAVE_XMPP=1)
  target_link_libraries(phirap ${PHIRAP_XMPP_TARGET})
endif()

if(PHIRAP_TELEGRAM_TARGET)
  target_compile_definitions(phirap PRIVATE PHIRAP_HAVE_TELEGRAM=1)
  target_link_libraries(phirap ${PHIRAP_TELEGRAM_TARGET})
endif()

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(PHIRAP_WEBP QUIET libwebp)
  if(PHIRAP_WEBP_FOUND)
    target_compile_definitions(phirap PRIVATE PHIRAP_HAVE_WEBP=1)
    target_include_directories(phirap SYSTEM PRIVATE ${PHIRAP_WEBP_INCLUDE_DIRS})
    target_link_libraries(phirap ${PHIRAP_WEBP_LINK_LIBRARIES})
  endif()
  if(UNIX AND NOT APPLE)
    pkg_check_modules(PHIRAP_GTK QUIET gtk+-3.0)
    if(PHIRAP_GTK_FOUND)
      target_compile_definitions(phirap PRIVATE PHIRAP_HAVE_DROP=1)
      target_include_directories(phirap SYSTEM PRIVATE ${PHIRAP_GTK_INCLUDE_DIRS})
      target_link_libraries(phirap ${PHIRAP_GTK_LINK_LIBRARIES})
      pkg_check_modules(PHIRAP_ENCHANT QUIET enchant-2)
      if(PHIRAP_ENCHANT_FOUND)
        target_compile_definitions(phirap PRIVATE PHIRAP_HAVE_SPELL=1)
        target_include_directories(phirap SYSTEM PRIVATE ${PHIRAP_ENCHANT_INCLUDE_DIRS})
        target_link_libraries(phirap ${PHIRAP_ENCHANT_LINK_LIBRARIES})
      endif()
    endif()
  endif()
endif()

set(PHIRAP_BACKEND_RPATH ${PHIRAP_XMPP_RPATH} ${PHIRAP_TELEGRAM_RPATH})
if(PHIRAP_BACKEND_RPATH)
  list(REMOVE_DUPLICATES PHIRAP_BACKEND_RPATH)
  set_property(TARGET phirap APPEND PROPERTY BUILD_RPATH ${PHIRAP_BACKEND_RPATH})
  set_property(TARGET phirap APPEND PROPERTY INSTALL_RPATH ${PHIRAP_BACKEND_RPATH})
endif()

if(PHIRAP_ENABLE_WHATSAPP)
  find_program(PHIRAP_GO NAMES go PATHS /usr/local/go/bin /opt/homebrew/bin)
  if(PHIRAP_GO)
    message(STATUS "WhatsApp helper: enabled (${PHIRAP_GO})")
    add_custom_target(phirap_whatsapp ALL
      COMMAND "${CMAKE_COMMAND}"
        "-DGO=${PHIRAP_GO}"
        "-DSOURCE=${CMAKE_SOURCE_DIR}/whatsapp"
        "-DOUTPUT=$<TARGET_FILE_DIR:phirap>/phirap-whatsapp${CMAKE_EXECUTABLE_SUFFIX}"
        -P "${CMAKE_SOURCE_DIR}/tools/build_whatsapp.cmake"
      VERBATIM)
    add_dependencies(phirap_whatsapp phirap)
  else()
    message(STATUS "WhatsApp helper: disabled (Go not found)")
  endif()
else()
  message(STATUS "WhatsApp helper: disabled by PHIRAP_ENABLE_WHATSAPP=OFF")
endif()

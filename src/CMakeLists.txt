nap_desktop_app(phirap "" NRC_NONE)
target_include_directories(phirap PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(phirap PRIVATE
  PHIRAP_TELEGRAM_APP_API_ID="${PHIRAP_TELEGRAM_APP_API_ID}"
  PHIRAP_TELEGRAM_APP_API_HASH="${PHIRAP_TELEGRAM_APP_API_HASH}")

if(PHIRAP_XMPP_TARGET)
  target_compile_definitions(phirap PRIVATE PHIRAP_HAVE_XMPP=1)
  target_link_libraries(phirap ${PHIRAP_XMPP_TARGET})
  phirap_use_otr(phirap)
endif()

if(PHIRAP_TELEGRAM_TARGET)
  target_compile_definitions(phirap PRIVATE PHIRAP_HAVE_TELEGRAM=1)
  target_link_libraries(phirap ${PHIRAP_TELEGRAM_TARGET})
endif()

phirap_platform_target(phirap)
phirap_add_whatsapp(phirap)

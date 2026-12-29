set(PHIRAP_NAPPGUI_FOLDER "C:/nappgui")
set(PHIRAP_GO_FOLDERS "C:/Program Files/Go/bin")
if(MSVC)
  add_compile_options(/utf-8)
endif()

macro(phirap_find_xmpp)
  find_package(OpenSSL QUIET)
  find_package(expat CONFIG QUIET)
  if(OPENSSL_FOUND AND TARGET expat::expat)
    include("${CMAKE_SOURCE_DIR}/cmake/libstrophe.cmake")
    set(PHIRAP_XMPP_TARGET phirap_libstrophe)
  endif()
endmacro()

macro(phirap_find_telegram)
  phirap_find_tdjson_library()
endmacro()

function(phirap_platform_target target)
  find_package(WebP CONFIG QUIET)
  if(TARGET WebP::webp)
    target_compile_definitions(${target} PRIVATE PHIRAP_HAVE_WEBP=1)
    target_link_libraries(${target} WebP::webp)
    message(STATUS "WebP pictures: enabled")
  else()
    message(STATUS "WebP pictures: disabled (libwebp not found)")
  endif()

  find_package(CURL CONFIG QUIET)
  if(TARGET CURL::libcurl)
    target_link_libraries(${target} CURL::libcurl)
    phirap_curl_enabled(${target})
  else()
    message(STATUS "Sending files over XMPP: disabled (libcurl not found)")
  endif()

  if(PHIRAP_XMPP_TARGET)
    set(certificates "${CMAKE_BINARY_DIR}/cacert.pem")
    file(DOWNLOAD "https://curl.se/ca/cacert-2026-12-03.pem" "${certificates}"
      EXPECTED_HASH SHA256=e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12
      TLS_VERIFY ON)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${certificates}" "$<TARGET_FILE_DIR:${target}>/cacert.pem"
      VERBATIM)
  endif()
endfunction()

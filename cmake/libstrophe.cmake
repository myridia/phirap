include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

message(STATUS "libstrophe 0.14.0: downloading the source")
FetchContent_Declare(libstrophe
  URL "https://github.com/strophe/libstrophe/releases/download/0.14.0/libstrophe-0.14.0.tar.gz"
  URL_HASH SHA256=d079668474d5c3aa4555347c33e77014a1071629603557cc506a6bc6f82e01f5)
FetchContent_MakeAvailable(libstrophe)

set(PHIRAP_STROPHE_RESOLVER "${libstrophe_SOURCE_DIR}/src/resolver.c")
file(READ "${PHIRAP_STROPHE_RESOLVER}" PHIRAP_STROPHE_TEXT)
string(REPLACE "sock_error() == WSAEWOULDBLOCK" "WSAGetLastError() == WSAEWOULDBLOCK"
  PHIRAP_STROPHE_FIXED "${PHIRAP_STROPHE_TEXT}")
if(NOT "${PHIRAP_STROPHE_FIXED}" STREQUAL "${PHIRAP_STROPHE_TEXT}")
  file(WRITE "${PHIRAP_STROPHE_RESOLVER}" "${PHIRAP_STROPHE_FIXED}")
endif()

set(PHIRAP_STROPHE_COMPAT "${CMAKE_BINARY_DIR}/libstrophe-compat")
file(WRITE "${PHIRAP_STROPHE_COMPAT}/netinet/in.h" "#include <winsock2.h>\n#include <ws2tcpip.h>\n")
file(WRITE "${PHIRAP_STROPHE_COMPAT}/strings.h" "#include <string.h>\n#define strcasecmp _stricmp\n#define strncasecmp _strnicmp\n")

set(PHIRAP_STROPHE_FILES "")
foreach(name auth compression_dummy conn crypto ctx deprecated event handler hash jid md5
    parser_expat rand resolver sasl scram sha1 sha256 sha512 sock stanza tls tls_openssl util uuid)
  list(APPEND PHIRAP_STROPHE_FILES "${libstrophe_SOURCE_DIR}/src/${name}.c")
endforeach()

add_library(phirap_libstrophe STATIC ${PHIRAP_STROPHE_FILES})
target_include_directories(phirap_libstrophe
  PUBLIC "${libstrophe_SOURCE_DIR}"
  PRIVATE "${libstrophe_SOURCE_DIR}/src")
if(MSVC)
  target_include_directories(phirap_libstrophe PRIVATE "${PHIRAP_STROPHE_COMPAT}")
  target_compile_options(phirap_libstrophe PRIVATE /W0)
  target_compile_definitions(phirap_libstrophe PRIVATE __LITTLE_ENDIAN__=1 ssize_t=__int64)
endif()
target_compile_definitions(phirap_libstrophe PRIVATE
  HAVE_SNPRINTF HAVE_VSNPRINTF
  LIBXMPP_VERSION_MAJOR=0 LIBXMPP_VERSION_MINOR=14
  _CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
target_link_libraries(phirap_libstrophe PUBLIC
  OpenSSL::SSL OpenSSL::Crypto expat::expat ws2_32 iphlpapi dnsapi winmm crypt32)

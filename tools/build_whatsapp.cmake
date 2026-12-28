message(STATUS "WhatsApp helper: building ${OUTPUT} (the first build downloads the Go libraries and takes a few minutes)")
set(ENV{CGO_ENABLED} "0")
execute_process(
  COMMAND "${GO}" build -buildvcs=false -trimpath "-ldflags=-s -w" -o "${OUTPUT}" .
  WORKING_DIRECTORY "${SOURCE}"
  RESULT_VARIABLE RESULT)
if(NOT RESULT EQUAL 0)
  file(REMOVE "${OUTPUT}")
  if(REQUIRED)
    message(FATAL_ERROR "The WhatsApp helper could not be built.")
  endif()
  message(WARNING "The WhatsApp helper could not be built. Phirap works without it, but WhatsApp stays off.")
endif()

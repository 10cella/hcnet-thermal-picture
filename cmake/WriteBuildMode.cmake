foreach(required MODE OUTPUT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${required} is required")
    endif()
endforeach()

file(WRITE "${OUTPUT}" "${MODE}\n")

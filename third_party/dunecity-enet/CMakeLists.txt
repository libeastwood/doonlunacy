add_library(doon-enet STATIC
  src/callbacks.c src/compress.c src/host.c src/list.c src/packet.c src/peer.c
  src/protocol.c src/unix.c src/win32.c)
target_include_directories(doon-enet PUBLIC include)
if(WIN32)
  target_link_libraries(doon-enet PUBLIC ws2_32 winmm)
else()
  target_compile_definitions(doon-enet PRIVATE HAS_SOCKLEN_T HAS_FCNTL HAS_INET_PTON HAS_INET_NTOP HAS_MSGHDR_FLAGS)
endif()

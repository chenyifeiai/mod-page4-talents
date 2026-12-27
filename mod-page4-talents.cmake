#
# Copy Page 4 Talents Lua scripts (01/02/03) beside ALE when MOD_ALE_FOUND is enabled.
# Auto-discovered by core/modules/CMakeLists.txt:312-315:
#   include("${CMAKE_SOURCE_DIR}/modules/${SOURCE_MODULE}/${SOURCE_MODULE}.cmake" OPTIONAL)
# Modeled after modules/mod-guild-levels/mod-guild-levels.cmake (using module-unique _P4T_* vars).
#
# Placement matches mod-page4-talents/lua/ -> bin/lua_scripts/page4_talents/ so ALE loads
# .ext addons (incl. AIO) first, then 01 -> 02 -> 03 in deterministic lexicographical order.
#
if(MOD_ALE_FOUND)
  set(_P4T_LUA_SRC "${CMAKE_SOURCE_DIR}/modules/mod-page4-talents/lua")
  if(EXISTS "${_P4T_LUA_SRC}")
    if(WIN32)
      if(MSVC)
        set(_P4T_MSVC_CFG "$(ConfigurationName)/")
      else()
        set(_P4T_MSVC_CFG "")
      endif()
      add_custom_command(
        TARGET modules
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_BINARY_DIR}/bin/${_P4T_MSVC_CFG}lua_scripts/page4_talents"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${_P4T_LUA_SRC}"
                "${CMAKE_BINARY_DIR}/bin/${_P4T_MSVC_CFG}lua_scripts/page4_talents")
    else()
      add_custom_command(
        TARGET modules
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_BINARY_DIR}/bin/lua_scripts/page4_talents"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${_P4T_LUA_SRC}"
                "${CMAKE_BINARY_DIR}/bin/lua_scripts/page4_talents")
    endif()
    install(DIRECTORY "${_P4T_LUA_SRC}/"
            DESTINATION "${CMAKE_INSTALL_PREFIX}/bin/lua_scripts/page4_talents")
  endif()
endif()

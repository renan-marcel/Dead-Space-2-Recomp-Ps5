# PS5 title (configured only with ps5/toolchain.cmake): docs/PS5.md
#
# The game target's link goes to ps5/tools/link-launcher.sh, which links it with RADV through
# ps5/tools/link.sh into ${DS2_PS5_DIST}/<titleId>/ (eboot.bin, sce_sys/, sce_module/libc.prx).
# The build's environment needs PS5_PAYLOAD_SDK and PS5_VULKAN (RADV_ARCHIVE optional).
set(DS2_PS5_DIST "${CMAKE_BINARY_DIR}/dist" CACHE PATH "Where the PS5 title folder goes")
set(DS2_PS5_SCE_SYS "${CMAKE_CURRENT_LIST_DIR}/sce_sys" CACHE PATH "The title's param.json and art")

function(ds2_ps5_title target)
    # libc names the console's modules do not export, kept local by link.sh's version map
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/platform/ps5_libc.cpp")
    set_target_properties(${target} PROPERTIES
        # Quoted: RULE_LAUNCH_LINK is pasted into the shell command as is, and the checkout path may hold spaces
        RULE_LAUNCH_LINK "bash \"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tools/link-launcher.sh\" \"${DS2_PS5_SCE_SYS}\" \"${DS2_PS5_DIST}\" --")
endfunction()

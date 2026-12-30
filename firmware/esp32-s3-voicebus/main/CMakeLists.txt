# SPDX-License-Identifier: Apache-2.0
get_filename_component(R "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(E "${R}/engine")
set(V "${R}/voicebus")
set(S main.c "${E}/kt.c" "${E}/g2p.c" "${V}/voicebus.c")
if(CONFIG_VB_DUAL)
    list(APPEND S dual.c)
    set(DUAL -DKT_DUAL)
endif()
idf_component_register(SRCS ${S} INCLUDE_DIRS "${E}" "${V}"
                       PRIV_REQUIRES esp_timer esp_psram esp_driver_i2s esp_driver_gpio heap)
set_source_files_properties("${E}/kt.c" PROPERTIES COMPILE_OPTIONS
    "-O2;-ffp-contract=off;-DKT_PIE;${DUAL};-DKT_TICK;-DKT_WEIGHTS=\"kt_weights.h\";-include;esp_attr.h;-DKT_RAM_ATTR=EXT_RAM_BSS_ATTR")
set_source_files_properties("${E}/g2p.c" PROPERTIES COMPILE_OPTIONS "-Os")

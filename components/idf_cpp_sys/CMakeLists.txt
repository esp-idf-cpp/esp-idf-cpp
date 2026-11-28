set(_sys_reqs
    idf_cpp_core
    esp_system
    esp_app_format
    esp_bootloader_format
    esp_stdio
)

if(CONFIG_SOC_USB_OTG_CONSOLE_SUPPORTED AND CONFIG_ESP_CONSOLE_USB_CDC)
    list(APPEND _sys_reqs esp_usb_cdc_rom_console)
    if(CONFIG_VFS_SUPPORT_IO)
        list(APPEND _sys_reqs vfs)
    endif()
endif()

idf_component_register(
    INCLUDE_DIRS "include"
    REQUIRES ${_sys_reqs}
)

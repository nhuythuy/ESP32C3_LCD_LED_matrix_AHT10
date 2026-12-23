#pragma once
// What the indoor_page usermod shares with others (the OLED) through WLED's usermod data
// exchange: UsermodManager::getUMData(&data, USERMOD_ID_INDOOR). Pure constants, so any
// usermod can include it without linking against indoor_page.

constexpr uint8_t USERMOD_ID_INDOOR = 200;  // custom; WLED's own IDs stop below 100

// Indices into um_data_t::u_data.
constexpr uint8_t INDOOR_UM_TEMP  = 0;  // float, deg C (the preview value while previewing)
constexpr uint8_t INDOOR_UM_HUM   = 1;  // float, % relative humidity
constexpr uint8_t INDOOR_UM_VALID = 2;  // uint8_t, 1 while there is a reading worth showing
constexpr uint8_t INDOOR_UM_SIZE  = 3;

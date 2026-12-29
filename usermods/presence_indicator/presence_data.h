#pragma once
// What the presence_indicator usermod shares with others (mqtt_report) through WLED's usermod
// data exchange: UsermodManager::getUMData(&data, USERMOD_ID_PRESENCE). Pure constants, like
// indoor_page/indoor_data.h.

constexpr uint8_t USERMOD_ID_PRESENCE = 201;  // custom; WLED's own IDs stop below 100

// Indices into um_data_t::u_data.
constexpr uint8_t PRESENCE_UM_STATE = 0;  // uint8_t, one of the values below
constexpr uint8_t PRESENCE_UM_SIZE  = 1;

constexpr uint8_t PRESENCE_NOBODY    = 0;
constexpr uint8_t PRESENCE_SOMEONE   = 1;  // detected now or within the hold: the corners are on
constexpr uint8_t PRESENCE_NO_SENSOR = 2;  // or not known yet, in the first second after a start

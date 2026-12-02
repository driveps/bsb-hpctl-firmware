// Home Assistant entities this board announces over MQTT discovery.
//
// THIS IS THE FILE TO EDIT when someone wants a new control or sensor.
// Add one line, rebuild, flash (or release); the entity appears in HA by itself.
//
// In the JSON, "@<param>" stands for the parameter's BSB-LAN topic base,
// e.g. "@710/status" -> "BSB-LAN/0/11/710/status" and "@710/set" -> ".../710/set".
// The firmware reads every parameter named with "@" once a minute and publishes it,
// so state topics stay fresh even for parameters outside the 40-entry log list.
// unique_id, default_entity_id, availability and the device block are added automatically.
//
// Values arrive as "19.0" for numbers and "1 - Automatic" for enums; templates
// use value.split(' - ')[0] to get the enum code.
//
// Writes only take effect when BSB-LAN write access is 1 or 2. With 0 the
// controller ignores them and HA snaps back to the real value on the next read.

#define HP_SENSOR(id, param, name, unit, dev_class) \
  {"sensor", id, "{\"name\":\"" name "\",\"state_topic\":\"@" #param "/status\",\"unit_of_measurement\":\"" unit "\",\"device_class\":\"" dev_class "\",\"state_class\":\"measurement\"}"}

#define HP_ENUM_SENSOR(id, param, name, icon) \
  {"sensor", id, "{\"name\":\"" name "\",\"state_topic\":\"@" #param "/status\",\"value_template\":\"{{ value.split(' - ', 1)[1] if ' - ' in value else value }}\",\"icon\":\"" icon "\"}"}

#define HP_VALUE(id, param, name, unit, icon) \
  {"sensor", id, "{\"name\":\"" name "\",\"state_topic\":\"@" #param "/status\",\"unit_of_measurement\":\"" unit "\",\"state_class\":\"measurement\",\"icon\":\"" icon "\"}"}

#define HP_COUNTER(id, param, name, icon) \
  {"sensor", id, "{\"name\":\"" name "\",\"state_topic\":\"@" #param "/status\",\"state_class\":\"total_increasing\",\"icon\":\"" icon "\"}"}

#define HP_HOURS(id, param, name) \
  {"sensor", id, "{\"name\":\"" name "\",\"state_topic\":\"@" #param "/status\",\"unit_of_measurement\":\"h\",\"device_class\":\"duration\",\"state_class\":\"total_increasing\"}"}

#define HP_NUMBER(id, param, name, min, max, step, unit) \
  {"number", id, "{\"name\":\"" name "\",\"state_topic\":\"@" #param "/status\",\"command_topic\":\"@" #param "/set\",\"min\":" #min ",\"max\":" #max ",\"step\":" #step ",\"unit_of_measurement\":\"" unit "\"}"}

#define HP_BUTTON(id, param, name, payload, icon) \
  {"button", id, "{\"name\":\"" name "\",\"command_topic\":\"@" #param "/set\",\"payload_press\":\"" payload "\",\"icon\":\"" icon "\"}"}

static const HpEntity HP_ENTITIES[] = {

  // ---- Heating ------------------------------------------------------------
  // 700 operating mode: 0 Protection, 1 Automatic, 2 Reduced, 3 Comfort
  // 710 Comfort setpoint. Off = Protection (frost protection only).
  {"climate", "heating", R"J({"name":"Heating",
    "modes":["heat","off"],
    "mode_state_topic":"@700/status",
    "mode_state_template":"{{ 'off' if value.split(' - ')[0] == '0' else 'heat' }}",
    "mode_command_topic":"@700/set",
    "mode_command_template":"{{ '0' if value == 'off' else '1' }}",
    "preset_modes":["Schedule","Comfort","Eco"],
    "preset_mode_state_topic":"@700/status",
    "preset_mode_value_template":"{{ {'1':'Schedule','2':'Eco','3':'Comfort'}.get(value.split(' - ')[0], 'none') }}",
    "preset_mode_command_topic":"@700/set",
    "preset_mode_command_template":"{{ {'Schedule':'1','Eco':'2','Comfort':'3'}[value] }}",
    "temperature_state_topic":"@710/status",
    "temperature_command_topic":"@710/set",
    "min_temp":16,"max_temp":24,"temp_step":0.5,"precision":0.5,"temperature_unit":"C"})J"},

  HP_NUMBER("eco_temperature", 712, "Eco temperature", 14, 22, 0.5, "°C"),
  HP_NUMBER("summer_winter_limit", 730, "Summer/winter changeover", 8, 30, 0.5, "°C"),


  // ---- Hot water ----------------------------------------------------------
  // 1600 DHW mode: 0 Off, 1 On, 2 Eco. 1610 nominal setpoint (max 1614 = 65 °C).
  {"water_heater", "hot_water", R"J({"name":"Hot water",
    "modes":["off","heat_pump","eco"],
    "mode_state_topic":"@1600/status",
    "mode_state_template":"{{ {'0':'off','1':'heat_pump','2':'eco'}.get(value.split(' - ')[0], 'off') }}",
    "mode_command_topic":"@1600/set",
    "mode_command_template":"{{ {'off':'0','heat_pump':'1','eco':'2'}[value] }}",
    "temperature_state_topic":"@1610/status",
    "temperature_command_topic":"@1610/set",
    "current_temperature_topic":"@8830/status",
    "min_temp":35,"max_temp":60,"precision":0.5,"temperature_unit":"C"})J"},

  // 5072 DHW push: one charge to 1610 now, outside the time program.
  HP_BUTTON("bath_boost", 5072, "Bath boost", "1", "mdi:bathtub"),

  // ---- Status -------------------------------------------------------------
  HP_SENSOR("outdoor_temperature", 8700, "Outdoor temperature", "°C", "temperature"),
  HP_SENSOR("flow_temperature", 8412, "Flow temperature", "°C", "temperature"),
  HP_SENSOR("return_temperature", 8410, "Return temperature", "°C", "temperature"),
  HP_VALUE("compressor_modulation", 8413, "Compressor modulation", "%", "mdi:speedometer"),
  HP_ENUM_SENSOR("heat_pump_status", 8006, "Heat pump status", "mdi:heat-pump"),
  HP_ENUM_SENSOR("heating_status", 8000, "Heating status", "mdi:radiator"),
  HP_ENUM_SENSOR("hot_water_status", 8003, "Hot water status", "mdi:water-boiler"),
  HP_COUNTER("compressor_starts", 8451, "Compressor starts", "mdi:counter"),
  HP_HOURS("compressor_hours", 8450, "Compressor hours"),
};

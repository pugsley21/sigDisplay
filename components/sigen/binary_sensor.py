import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import DEVICE_CLASS_CONNECTIVITY, DEVICE_CLASS_PLUG, ENTITY_CATEGORY_DIAGNOSTIC

from . import CONF_SIGEN_ID, SigenHub

DEPENDENCIES = ["sigen"]

CONF_CONNECTED = "connected"
CONF_EV_CHARGER_FOUND = "ev_charger_found"
CONF_EV_PLUGGED_IN = "ev_plugged_in"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_SIGEN_ID): cv.use_id(SigenHub),
        cv.Optional(CONF_CONNECTED): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_CONNECTIVITY,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        cv.Optional(CONF_EV_CHARGER_FOUND): binary_sensor.binary_sensor_schema(
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        cv.Optional(CONF_EV_PLUGGED_IN): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_PLUG,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_SIGEN_ID])
    if CONF_CONNECTED in config:
        bs = await binary_sensor.new_binary_sensor(config[CONF_CONNECTED])
        cg.add(hub.set_connected_sensor(bs))
    if CONF_EV_CHARGER_FOUND in config:
        bs = await binary_sensor.new_binary_sensor(config[CONF_EV_CHARGER_FOUND])
        cg.add(hub.set_ev_charger_found_sensor(bs))
    if CONF_EV_PLUGGED_IN in config:
        bs = await binary_sensor.new_binary_sensor(config[CONF_EV_PLUGGED_IN])
        cg.add(hub.set_ev_plugged_in_sensor(bs))

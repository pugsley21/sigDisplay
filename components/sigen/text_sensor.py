import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text_sensor
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC

from . import CONF_SIGEN_ID, SigenHub

DEPENDENCIES = ["sigen"]

CONF_EV_STATUS = "ev_status"
CONF_EV_CHARGER_TYPE = "ev_charger_type"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_SIGEN_ID): cv.use_id(SigenHub),
        # No charger, Unplugged, Plugged in, Charging, Discharging, Fault, Unavailable
        cv.Optional(CONF_EV_STATUS): text_sensor.text_sensor_schema(),
        # None, AC, DC or AC + DC
        cv.Optional(CONF_EV_CHARGER_TYPE): text_sensor.text_sensor_schema(
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_SIGEN_ID])
    if CONF_EV_STATUS in config:
        ts = await text_sensor.new_text_sensor(config[CONF_EV_STATUS])
        cg.add(hub.set_ev_status_sensor(ts))
    if CONF_EV_CHARGER_TYPE in config:
        ts = await text_sensor.new_text_sensor(config[CONF_EV_CHARGER_TYPE])
        cg.add(hub.set_ev_charger_type_sensor(ts))

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

CODEOWNERS = []
DEPENDENCIES = ["wifi"]
MULTI_CONF = False

# Config keys defined locally so this does not depend on esphome.const versions
CONF_HOST = "host"
CONF_PORT = "port"
CONF_TIMEOUT = "timeout"
CONF_UPDATE_INTERVAL = "update_interval"
CONF_SIGEN_ID = "sigen_id"
CONF_UNIT_ID = "unit_id"
CONF_REGISTER_TYPE = "register_type"
CONF_EV_CHARGER = "ev_charger"
CONF_AC_CHARGER_DEVICE_ID = "ac_charger_device_id"
CONF_DC_CHARGER_DEVICE_ID = "dc_charger_device_id"

sigen_ns = cg.esphome_ns.namespace("sigen")
SigenHub = sigen_ns.class_("SigenHub", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(SigenHub),
        # Leave host out to auto-discover the Sigenergy system on the local subnet
        cv.Optional(CONF_HOST): cv.string_strict,
        cv.Optional(CONF_PORT, default=502): cv.port,
        cv.Optional(CONF_UNIT_ID, default=247): cv.int_range(min=1, max=247),
        cv.Optional(CONF_UPDATE_INTERVAL, default="2s"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_TIMEOUT, default="2s"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_REGISTER_TYPE, default="input"): cv.one_of(
            "input", "holding", lower=True
        ),
        # Look for Sigenergy EV chargers (AC EVAC and DC charger module) on the same gateway
        cv.Optional(CONF_EV_CHARGER, default=True): cv.boolean,
        # Optional: skip the search and use these Modbus device IDs
        cv.Optional(CONF_AC_CHARGER_DEVICE_ID): cv.int_range(min=1, max=246),
        cv.Optional(CONF_DC_CHARGER_DEVICE_ID): cv.int_range(min=1, max=246),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    if CONF_HOST in config:
        cg.add(var.set_host(config[CONF_HOST]))
    cg.add(var.set_port(config[CONF_PORT]))
    cg.add(var.set_unit_id(config[CONF_UNIT_ID]))
    cg.add(var.set_poll_interval(int(config[CONF_UPDATE_INTERVAL].total_milliseconds)))
    cg.add(var.set_io_timeout(int(config[CONF_TIMEOUT].total_milliseconds)))
    cg.add(var.set_function_code(4 if config[CONF_REGISTER_TYPE] == "input" else 3))
    cg.add(var.set_ev_discovery(config[CONF_EV_CHARGER]))
    if CONF_AC_CHARGER_DEVICE_ID in config:
        cg.add(var.set_ac_charger_unit(config[CONF_AC_CHARGER_DEVICE_ID]))
    if CONF_DC_CHARGER_DEVICE_ID in config:
        cg.add(var.set_dc_charger_unit(config[CONF_DC_CHARGER_DEVICE_ID]))

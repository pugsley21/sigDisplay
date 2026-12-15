import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import (
    DEVICE_CLASS_BATTERY,
    DEVICE_CLASS_ENERGY,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_TEMPERATURE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_KILOWATT_HOURS,
    UNIT_CELSIUS,
    UNIT_PERCENT,
    UNIT_WATT,
)

from . import CONF_SIGEN_ID, SigenHub

DEPENDENCIES = ["sigen"]

# Register value types - must match RegType in sigen.h
U16 = 0
S16 = 1
U32 = 2
S32 = 3
U64 = 4


def _power():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
    )


def _energy():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_KILOWATT_HOURS,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_ENERGY,
        state_class=STATE_CLASS_TOTAL_INCREASING,
    )


def _kwh_measure():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_KILOWATT_HOURS,
        accuracy_decimals=2,
        state_class=STATE_CLASS_MEASUREMENT,
    )


def _soc():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_PERCENT,
        accuracy_decimals=1,
        device_class=DEVICE_CLASS_BATTERY,
        state_class=STATE_CLASS_MEASUREMENT,
    )


def _temp():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_CELSIUS,
        accuracy_decimals=1,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
    )


def _pct():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_PERCENT,
        accuracy_decimals=1,
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    )


def _code():
    return sensor.sensor_schema(
        accuracy_decimals=0,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    )


# key: (register address, value type, scale, schema)
# Plant registers, unit ID 247. Power registers are kW x1000, so raw value = W.
REGISTERS = {
    "ems_work_mode": (30003, U16, 1.0, _code()),
    "grid_power": (30005, S32, 1.0, _power()),
    "on_off_grid": (30009, U16, 1.0, _code()),
    "battery_soc": (30014, U16, 0.1, _soc()),
    "alarm_1": (30027, U16, 1.0, _code()),
    "alarm_2": (30028, U16, 1.0, _code()),
    "alarm_3": (30029, U16, 1.0, _code()),
    "alarm_4": (30030, U16, 1.0, _code()),
    "plant_active_power": (30031, S32, 1.0, _power()),
    "pv_power": (30035, S32, 1.0, _power()),
    "ess_power": (30037, S32, 1.0, _power()),
    "running_state": (30051, U16, 1.0, _code()),
    "alarm_5": (30072, U16, 1.0, _code()),
    "battery_capacity": (30083, U32, 0.01, _kwh_measure()),
    "charge_cutoff_soc": (30085, U16, 0.1, _pct()),
    "discharge_cutoff_soc": (30086, U16, 0.1, _pct()),
    "battery_soh": (30087, U16, 0.1, _pct()),
    "lifetime_pv": (30088, U64, 0.01, _energy()),
    "consumed_today": (30092, U32, 0.01, _energy()),
    "lifetime_consumed": (30094, U64, 0.01, _energy()),
    "third_party_pv_power": (30194, S32, 1.0, _power()),
    "lifetime_battery_charge": (30200, U64, 0.01, _energy()),
    "lifetime_battery_discharge": (30204, U64, 0.01, _energy()),
    "lifetime_grid_import": (30216, U64, 0.01, _energy()),
    "lifetime_grid_export": (30220, U64, 0.01, _energy()),
    "general_load_power": (30282, S32, 1.0, _power()),
    "load_power": (30284, S32, 1.0, _power()),
}

# Derived values, worked out by the hub: key -> (setter, schema)
DERIVED = {
    "total_pv_power": ("set_total_pv_power_sensor", _power()),
    "battery_power": ("set_battery_power_sensor", _power()),
    # Total load minus any AC EV charger
    "home_power": ("set_home_power_sensor", _power()),
    # EV charger (AC and/or DC), positive = into the car
    "ev_power": ("set_ev_power_sensor", _power()),
    "ev_vehicle_soc": ("set_ev_vehicle_soc_sensor", _soc()),
    "ev_session_energy": ("set_ev_session_energy_sensor", _kwh_measure()),
    "ev_total_energy": ("set_ev_total_energy_sensor", _energy()),
    # Battery average cell temperature (plant register, or the inverter's on older firmware)
    "battery_temperature": ("set_battery_temperature_sensor", _temp()),
    # Inverter (PCS) internal temperature, from the first inverter found
    "inverter_temperature": ("set_inverter_temperature_sensor", _temp()),
}

_schema = {cv.GenerateID(CONF_SIGEN_ID): cv.use_id(SigenHub)}
for _key, (_addr, _type, _scale, _sch) in REGISTERS.items():
    _schema[cv.Optional(_key)] = _sch
for _key, (_setter, _sch) in DERIVED.items():
    _schema[cv.Optional(_key)] = _sch

CONFIG_SCHEMA = cv.Schema(_schema)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_SIGEN_ID])
    for key, (addr, typ, scale, _sch) in REGISTERS.items():
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(hub.add_register_sensor(addr, typ, scale, sens))
    for key, (setter, _sch) in DERIVED.items():
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(getattr(hub, setter)(sens))

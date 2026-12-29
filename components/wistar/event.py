import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import event
from esphome.const import CONF_KEY, DEVICE_CLASS_BUTTON

from . import wistar_ns

# Der Empfangs-Decoder steckt in wistar_cover.cpp.
DEPENDENCIES = ["cover", "wistar"]

WistarRemoteEvent = wistar_ns.class_("WistarRemoteEvent", event.Event, cg.Component)

CONF_REMOTE_ADDRESS = "remote_address"
CONF_HOLD_TIME = "hold_time"

# Taste -> Kommando-Byte (siehe wistar.h)
KEYS = {"up": 0x80, "stop": 0x40, "down": 0x20}

# Standard-Ereignisse von Home Assistant (nutzbar mit den "button"-Auslösern).
EVENT_TYPES = ["single_press", "long_press_start", "long_press_end"]

CONFIG_SCHEMA = (
    event.event_schema(
        WistarRemoteEvent, device_class=DEVICE_CLASS_BUTTON, icon="mdi:remote"
    )
    .extend(
        {
            # Eine oder mehrere Fernbedienungen (Wert aus dem Log, wie beim Cover).
            cv.Required(CONF_REMOTE_ADDRESS): cv.All(
                cv.ensure_list(cv.hex_uint32_t), cv.Length(min=1)
            ),
            cv.Required(CONF_KEY): cv.one_of(*KEYS, lower=True),
            cv.Optional(
                CONF_HOLD_TIME, default="400ms"
            ): cv.positive_time_period_milliseconds,
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await event.new_event(config, event_types=EVENT_TYPES)
    await cg.register_component(var, config)
    for ra in config[CONF_REMOTE_ADDRESS]:
        cg.add(var.add_remote_address(ra))
    cg.add(var.set_key(KEYS[config[CONF_KEY]]))
    cg.add(var.set_hold_time(config[CONF_HOLD_TIME].total_milliseconds))

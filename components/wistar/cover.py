import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import cover, remote_transmitter
from esphome.const import CONF_ID, CONF_ADDRESS

from . import wistar_ns

DEPENDENCIES = ["remote_transmitter"]

WistarCover = wistar_ns.class_("WistarCover", cover.Cover, cg.Component)
WistarPairAction = wistar_ns.class_("WistarPairAction", automation.Action)

CONF_TRANSMITTER_ID = "transmitter_id"
CONF_INITIAL_COUNTER = "initial_counter"
CONF_OPEN_DURATION = "open_duration"
CONF_CLOSE_DURATION = "close_duration"
CONF_REMOTE_ADDRESS = "remote_address"
CONF_FAVORITE_POSITION = "favorite_position"
CONF_FAVORITE_HOLD_TIME = "favorite_hold_time"


def _validate_address(value):
    value = cv.hex_uint32_t(value)
    if value == 0 or value > 0xFFFFFF or (value & 0xFF) != 0xFF:
        raise cv.Invalid(
            "address muss 24-bit sein und auf 0xFF enden: 0xXXXXFF, XXXX = 4 eigene Hex-Ziffern"
        )
    return value


def _validate_durations(config):
    # Positionsschätzung nur, wenn BEIDE Laufzeiten gesetzt sind.
    has_open = CONF_OPEN_DURATION in config
    has_close = CONF_CLOSE_DURATION in config
    if has_open != has_close:
        raise cv.Invalid(
            "open_duration und close_duration bitte beide angeben "
            "(oder beide weglassen für reines Auf/Zu ohne Position)"
        )
    if CONF_FAVORITE_POSITION in config and not has_open:
        raise cv.Invalid(
            "favorite_position braucht open_duration und close_duration"
        )
    return config


CONFIG_SCHEMA = cv.All(
    cover.cover_schema(WistarCover)
    .extend(
        {
            cv.GenerateID(CONF_TRANSMITTER_ID): cv.use_id(
                remote_transmitter.RemoteTransmitterComponent
            ),
            cv.Required(CONF_ADDRESS): _validate_address,
            # Identität der PHYSISCHEN Fernbedienung zum Mithören (Empfang).
            # Wert aus dem Log (wistar.rx ... rxaddr=0x......) uebernehmen.
            # Beliebiger 24-bit-Wert, KEINE 0xFF-Endung noetig.
            # Einzelwert oder Liste, z. B. [0xYYYYYY, 0xZZZZZZ] fuer mehrere FBs.
            cv.Optional(CONF_REMOTE_ADDRESS): cv.ensure_list(cv.hex_uint32_t),
            cv.Optional(CONF_INITIAL_COUNTER, default=0x80): cv.hex_uint8_t,
            cv.Optional(CONF_OPEN_DURATION): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_CLOSE_DURATION): cv.positive_time_period_milliseconds,
            # Im Motor gespeicherte Position (langes STOPP auf der Fernbedienung).
            # Ohne Angabe zählt langes STOPP wie kurzes STOPP.
            cv.Optional(CONF_FAVORITE_POSITION): cv.percentage,
            # Ab dieser Haltedauer gilt STOPP als lang.
            cv.Optional(
                CONF_FAVORITE_HOLD_TIME, default="400ms"
            ): cv.positive_time_period_milliseconds,
        }
    )
    .extend(cv.COMPONENT_SCHEMA),
    _validate_durations,
)


async def to_code(config):
    var = await cover.new_cover(config)
    await cg.register_component(var, config)
    tx = await cg.get_variable(config[CONF_TRANSMITTER_ID])
    cg.add(var.set_transmitter(tx))
    cg.add(var.set_address(config[CONF_ADDRESS]))
    if CONF_REMOTE_ADDRESS in config:
        for ra in config[CONF_REMOTE_ADDRESS]:
            cg.add(var.add_remote_address(ra))
    cg.add(var.set_initial_counter(config[CONF_INITIAL_COUNTER]))
    if CONF_OPEN_DURATION in config:
        cg.add(var.set_open_duration(config[CONF_OPEN_DURATION].total_milliseconds))
        cg.add(var.set_close_duration(config[CONF_CLOSE_DURATION].total_milliseconds))
    if CONF_FAVORITE_POSITION in config:
        cg.add(var.set_favorite_position(config[CONF_FAVORITE_POSITION]))
        cg.add(
            var.set_favorite_hold_time(
                config[CONF_FAVORITE_HOLD_TIME].total_milliseconds
            )
        )


WISTAR_PAIR_SCHEMA = automation.maybe_simple_id(
    {cv.Required(CONF_ID): cv.use_id(WistarCover)}
)


@automation.register_action("wistar.pair", WistarPairAction, WISTAR_PAIR_SCHEMA)
async def wistar_pair_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    return cg.new_Pvariable(action_id, template_arg, paren)

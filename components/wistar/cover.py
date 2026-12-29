import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import cover, number, remote_transmitter, text_sensor
from esphome.const import (
    CONF_ADDRESS,
    CONF_ID,
    ENTITY_CATEGORY_CONFIG,
    ENTITY_CATEGORY_DIAGNOSTIC,
    UNIT_PERCENT,
)

from . import wistar_ns

DEPENDENCIES = ["remote_transmitter"]
AUTO_LOAD = ["number", "text_sensor"]

WistarCover = wistar_ns.class_("WistarCover", cover.Cover, cg.Component)
WistarFavoriteNumber = wistar_ns.class_("WistarFavoriteNumber", number.Number)
WistarPairAction = wistar_ns.class_("WistarPairAction", automation.Action)
WistarFavoriteAction = wistar_ns.class_("WistarFavoriteAction", automation.Action)
WistarCalibrateAction = wistar_ns.class_("WistarCalibrateAction", automation.Action)
WistarLearnRemoteAction = wistar_ns.class_("WistarLearnRemoteAction", automation.Action)
WistarForgetRemotesAction = wistar_ns.class_(
    "WistarForgetRemotesAction", automation.Action
)

CONF_TRANSMITTER_ID = "transmitter_id"
CONF_INITIAL_COUNTER = "initial_counter"
CONF_OPEN_DURATION = "open_duration"
CONF_CLOSE_DURATION = "close_duration"
CONF_REMOTE_ADDRESS = "remote_address"
CONF_FAVORITE_POSITION = "favorite_position"
CONF_FAVORITE_HOLD_TIME = "favorite_hold_time"
CONF_CALIBRATION_STATUS = "calibration_status"
CONF_FAVORITE_NUMBER = "favorite_number"
CONF_REMOTE_STATUS = "remote_status"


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
    if CONF_FAVORITE_NUMBER in config and CONF_FAVORITE_POSITION not in config:
        raise cv.Invalid("favorite_number braucht favorite_position als Startwert")
    if CONF_CALIBRATION_STATUS in config and not has_open:
        raise cv.Invalid(
            "calibration_status braucht open_duration und close_duration"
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
            # Textsensor, der durch das Einmessen (wistar.calibrate) führt.
            cv.Optional(CONF_CALIBRATION_STATUS): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                icon="mdi:timer-cog-outline",
            ),
            # Regler in Home Assistant für favorite_position dieses Rollladens.
            cv.Optional(CONF_FAVORITE_NUMBER): number.number_schema(
                WistarFavoriteNumber,
                entity_category=ENTITY_CATEGORY_CONFIG,
                icon="mdi:star-cog-outline",
                unit_of_measurement=UNIT_PERCENT,
            ),
            # Textsensor für das Anlernen von Fernbedienungen (wistar.learn_remote).
            cv.Optional(CONF_REMOTE_STATUS): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                icon="mdi:remote",
            ),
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
    if CONF_CALIBRATION_STATUS in config:
        sens = await text_sensor.new_text_sensor(config[CONF_CALIBRATION_STATUS])
        cg.add(var.set_calibration_status(sens))
    if CONF_FAVORITE_NUMBER in config:
        num = await number.new_number(
            config[CONF_FAVORITE_NUMBER], min_value=0, max_value=100, step=1
        )
        cg.add(num.set_cover(var))
        cg.add(var.set_favorite_number(num))
    if CONF_REMOTE_STATUS in config:
        sens = await text_sensor.new_text_sensor(config[CONF_REMOTE_STATUS])
        cg.add(var.set_remote_status(sens))


WISTAR_ACTION_SCHEMA = automation.maybe_simple_id(
    {cv.Required(CONF_ID): cv.use_id(WistarCover)}
)


# Lieblingsposition: sendet ein langes STOPP.
@automation.register_action(
    "wistar.favorite", WistarFavoriteAction, WISTAR_ACTION_SCHEMA, synchronous=True
)
# Laufzeiten einmessen: jeder Aufruf schaltet einen Schritt weiter.
@automation.register_action(
    "wistar.calibrate", WistarCalibrateAction, WISTAR_ACTION_SCHEMA, synchronous=True
)
# Fernbedienung zum Mithören anlernen bzw. alle angelernten vergessen.
@automation.register_action(
    "wistar.learn_remote",
    WistarLearnRemoteAction,
    WISTAR_ACTION_SCHEMA,
    synchronous=True,
)
@automation.register_action(
    "wistar.forget_remotes",
    WistarForgetRemotesAction,
    WISTAR_ACTION_SCHEMA,
    synchronous=True,
)
@automation.register_action(
    "wistar.pair", WistarPairAction, WISTAR_ACTION_SCHEMA, synchronous=True
)
async def wistar_action_to_code(config, action_id, template_arg, args):
    paren = await cg.get_variable(config[CONF_ID])
    return cg.new_Pvariable(action_id, template_arg, paren)

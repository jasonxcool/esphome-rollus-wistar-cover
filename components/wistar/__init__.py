import esphome.codegen as cg
import esphome.config_validation as cv

CODEOWNERS = ["@bricodx"]

wistar_ns = cg.esphome_ns.namespace("wistar")

# Triviale Top-Level-Komponente. Nötig, damit die Platform "cover: - platform:
# wistar" ihre Abhängigkeit auf "wistar" erfüllt. Hält selbst keine Konfiguration.
CONFIG_SCHEMA = cv.Schema({})


async def to_code(config):
    # Bindet wistar_cover.h in die generierte main.cpp ein, damit der
    # remote_receiver-Lambda die Empfaengerfunktion wistar_feed_rx() sieht.
    cg.add_global(
        cg.RawStatement('#include "esphome/components/wistar/wistar_cover.h"')
    )

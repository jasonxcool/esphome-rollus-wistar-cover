import esphome.codegen as cg
import esphome.config_validation as cv

CODEOWNERS = ["@bricodx"]

wistar_ns = cg.esphome_ns.namespace("wistar")

# Triviale Top-Level-Komponente. Nötig, damit die Platform "cover: - platform:
# wistar" ihre Abhängigkeit auf "wistar" erfüllt. Hält selbst keine Konfiguration.
CONFIG_SCHEMA = cv.Schema({})


async def to_code(config):
    pass

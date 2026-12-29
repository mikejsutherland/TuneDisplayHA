import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

http_album_art_ns = cg.esphome_ns.namespace("http_album_art")
HttpAlbumArt = http_album_art_ns.class_("HttpAlbumArt", cg.Component)

CONF_TARGET_WIDTH = "target_width"
CONF_TARGET_HEIGHT = "target_height"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(HttpAlbumArt),
        cv.Optional(CONF_TARGET_WIDTH, default=64): cv.int_range(min=1, max=256),
        cv.Optional(CONF_TARGET_HEIGHT, default=64): cv.int_range(min=1, max=256),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_target_size(config[CONF_TARGET_WIDTH], config[CONF_TARGET_HEIGHT]))

    # Pull in the same JPEG decode library ESPHome's own online_image
    # component depends on internally. Pin a version explicitly rather than
    # trusting "latest" — bitbank2/JPEGDEC has renamed enum values and
    # struct fields across releases before.
    cg.add_library("bitbank2/JPEGDEC", "1.8.2")

    # As of ESPHome 2026.2.0, unused built-in ESP-IDF components (including
    # esp_http_client, which we use for the raw HTTP fetch) are excluded by
    # default to cut compile time. Explicitly re-enable it so this component
    # doesn't depend on the user remembering a YAML override. Wrapped in
    # try/except so this still builds on older ESPHome versions where every
    # IDF component was included by default and this helper doesn't exist.
    try:
        from esphome.components.esp32 import include_builtin_idf_component

        include_builtin_idf_component("esp_http_client")
    except ImportError:
        pass  # ESPHome < 2026.2.0 — esp_http_client already available

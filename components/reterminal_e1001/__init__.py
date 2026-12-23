from urllib.parse import urlsplit

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.pins as pins
from esphome.components import spi
from esphome.const import CONF_BUSY_PIN, CONF_DC_PIN, CONF_ID, CONF_NAME, CONF_RESET_PIN, CONF_URL

CODEOWNERS = ["@WFLM"]
DEPENDENCIES = ["spi"]
AUTO_LOAD = ["spi"]

CONF_PAGES = "pages"
CONF_CYCLE_PAGES = "cycle_pages"
CONF_HEADER = "header"
CONF_HEADER_TIME_FORMAT = "header_time_format"
CONF_IMAGE_GRAY_LIMIT = "image_gray_limit"
CONF_PARTIAL_GRAY_UPDATES = "partial_gray_updates"
CONF_ROTATION_DEG = "rotation_deg"
CONF_FULL_REFRESH_EVERY = "full_refresh_every"
CONF_FULL_REFRESH_INTERVAL = "full_refresh_interval"

reterminal_e1001_ns = cg.esphome_ns.namespace("reterminal_e1001")
E1001Display = reterminal_e1001_ns.class_("E1001Display", cg.PollingComponent, spi.SPIDevice)
HeaderPosition = reterminal_e1001_ns.enum("HeaderPosition", is_class=True)
HEADER_POSITIONS = {
    "bottom": HeaderPosition.BOTTOM,
    "top": HeaderPosition.TOP,
    "none": HeaderPosition.NONE,
}


def plain_http_url(value):
    """The device fetches pages over plain HTTP/1.x only."""
    value = cv.string_strict(value)
    if not value.startswith("http://"):
        raise cv.Invalid("Only plain http:// URLs are supported")
    try:
        parts = urlsplit(value)
        # `port` is None both without a port and after a bare colon ("http://host:/1").
        valid = bool(parts.hostname) and parts.port != 0 and not parts.netloc.endswith(":")
    except ValueError:  # a port that is not a number up to 65535
        valid = False
    if not valid:
        raise cv.Invalid("The page URL needs a host and a valid port, e.g. http://192.0.2.10:5000/1")
    return value


PAGE_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_URL): plain_http_url,
        cv.Optional(CONF_NAME): cv.string_strict,
    }
)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(E1001Display),
            cv.Required(CONF_PAGES): cv.All(cv.ensure_list(PAGE_SCHEMA), cv.Length(min=1)),
            cv.Optional(CONF_CYCLE_PAGES, default=True): cv.boolean,
            cv.Optional(CONF_HEADER, default="bottom"): cv.enum(HEADER_POSITIONS, lower=True),
            cv.Optional(CONF_HEADER_TIME_FORMAT, default="%H:%M"): cv.string_strict,
            cv.Optional(CONF_IMAGE_GRAY_LIMIT, default=75): cv.int_range(min=1, max=100),
            cv.Optional(CONF_PARTIAL_GRAY_UPDATES, default=3): cv.int_range(min=0, max=10),
            cv.Optional(CONF_ROTATION_DEG, default=0): cv.one_of(0, 180, int=True),
            cv.Optional(CONF_FULL_REFRESH_EVERY, default=10): cv.int_range(min=1, max=1000),
            cv.Optional(
                CONF_FULL_REFRESH_INTERVAL, default="1h"
            ): cv.positive_time_period_milliseconds,
            cv.Required(CONF_DC_PIN): pins.gpio_output_pin_schema,
            cv.Required(CONF_RESET_PIN): pins.gpio_output_pin_schema,
            cv.Required(CONF_BUSY_PIN): pins.gpio_input_pin_schema,
        }
    )
    .extend(cv.polling_component_schema("never"))
    .extend(spi.spi_device_schema())
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await spi.register_spi_device(var, config)
    cg.add_library("kikuchan98/pngle", "1.1.0")

    for index, page in enumerate(config[CONF_PAGES]):
        cg.add(var.add_page(page.get(CONF_NAME, f"Page {index + 1}"), page[CONF_URL]))
    cg.add(var.set_cycle_pages(config[CONF_CYCLE_PAGES]))
    cg.add(var.set_header_position(config[CONF_HEADER]))
    cg.add(var.set_header_time_format(config[CONF_HEADER_TIME_FORMAT]))
    cg.add(var.set_image_gray_limit(config[CONF_IMAGE_GRAY_LIMIT]))
    cg.add(var.set_partial_gray_updates(config[CONF_PARTIAL_GRAY_UPDATES]))
    cg.add(var.set_rotation_deg(config[CONF_ROTATION_DEG]))
    cg.add(var.set_full_refresh_every(config[CONF_FULL_REFRESH_EVERY]))
    cg.add(var.set_full_refresh_interval_ms(config[CONF_FULL_REFRESH_INTERVAL].total_milliseconds))

    dc_pin = await cg.gpio_pin_expression(config[CONF_DC_PIN])
    cg.add(var.set_dc_pin(dc_pin))

    reset_pin = await cg.gpio_pin_expression(config[CONF_RESET_PIN])
    cg.add(var.set_reset_pin(reset_pin))

    busy_pin = await cg.gpio_pin_expression(config[CONF_BUSY_PIN])
    cg.add(var.set_busy_pin(busy_pin))

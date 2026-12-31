"""Stateless Pygame display client driven exclusively by OBST snapshots."""

from overbug_client.display.app import DisplayConfig, main, parse_args, run_display
from overbug_client.display.renderer import DisplayRenderer

__all__ = ["DisplayConfig", "DisplayRenderer", "main", "parse_args", "run_display"]

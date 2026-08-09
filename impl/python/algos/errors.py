"""Shared exception type for schema violations (contract exit code 3)."""

from __future__ import annotations


class InputSchemaError(ValueError):
    """Raised when a case's `input` object does not match spec/SCHEMAS.md."""
